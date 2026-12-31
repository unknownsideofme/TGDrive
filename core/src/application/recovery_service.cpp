#include "telegram_drive/application/recovery_service.hpp"

#include <chrono>
#include <unordered_set>

namespace tgdrive {

RecoveryService::RecoveryService(
    IFileRepository& files,
    IOperationRepository& operations,
    ICacheRepository& cacheRepo,
    IStagingStore& staging,
    IUploadScheduler& uploader,
    ClockFn clock
)
    : files_(files),
      operations_(operations),
      cacheRepo_(cacheRepo),
      staging_(staging),
      uploader_(uploader),
      clock_(clock ? std::move(clock) : defaultClock) {}

std::uint64_t RecoveryService::defaultClock() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(now).count()
    );
}

RecoveryReport RecoveryService::recoverAndCheck() {
    RecoveryReport report{};
    const std::uint64_t now = clock_();

    // 1. Prune stale cache_entries whose staging files no longer exist on disk.
    for (const CacheEntry& entry : cacheRepo_.listByLru()) {
        if (!staging_.exists(entry.fileId)) {
            cacheRepo_.remove(entry.fileId);
            ++report.prunedStaleCacheEntries;
            continue;
        }
        const auto file = files_.findById(entry.fileId);
        if (file.has_value() && file->remoteStatus == kRemoteStatusUploaded) {
            if (!file->telegramChatId.has_value() || !file->telegramMessageId.has_value()) {
                ++report.brokenUploadedRefs;
            }
        }
    }

    // 2. Reconcile incomplete upload operations left behind by a crash/restart.
    std::unordered_set<std::string> seenFiles;
    for (const OperationRecord& op : operations_.listIncomplete()) {
        if (op.operationType != kOpTypeUpload) {
            continue;
        }

        const auto file = files_.findById(op.fileId);
        if (!file.has_value()) {
            operations_.updateStatus(
                op.id,
                kOpStatusFailed,
                op.retryCount,
                std::string_view("File deleted before recovery"),
                now
            );
            ++report.skippedDeleted;
            continue;
        }

        if (file->remoteStatus == kRemoteStatusUploaded &&
            file->telegramChatId.has_value() &&
            file->telegramMessageId.has_value()) {
            operations_.updateStatus(op.id, kOpStatusCompleted, op.retryCount, std::nullopt, now);
            ++report.reconciledAlreadyUploaded;
            continue;
        }

        if (!staging_.exists(op.fileId)) {
            operations_.updateStatus(
                op.id,
                kOpStatusFailed,
                op.retryCount,
                std::string_view("Missing local staged file"),
                now
            );
            files_.updateRemoteStatus(op.fileId, kRemoteStatusFailed, now);
            ++report.failedMissingLocal;
            continue;
        }

        // Deduplicate if multiple stale operation rows exist for the same fileId.
        if (!seenFiles.insert(op.fileId).second) {
            operations_.updateStatus(
                op.id,
                kOpStatusCompleted,
                op.retryCount,
                std::string_view("Superseded by newer recovery task"),
                now
            );
            continue;
        }

        const auto size = staging_.fileSize(op.fileId);
        const auto sha = staging_.computeSha256(op.fileId);
        if (!size.hasValue() || !sha.hasValue()) {
            operations_.updateStatus(
                op.id,
                kOpStatusFailed,
                op.retryCount,
                std::string_view("Failed reading staged file during recovery"),
                now
            );
            files_.updateRemoteStatus(op.fileId, kRemoteStatusFailed, now);
            ++report.failedMissingLocal;
            continue;
        }

        const UploadTask task{
            .fileId = op.fileId,
            .localPath = staging_.pathFor(op.fileId),
            .filename = file->name,
            .sizeBytes = size.value(),
            .sha256 = sha.value(),
        };
        if (uploader_.enqueue(task)) {
            operations_.updateStatus(op.id, kOpStatusPending, op.retryCount + 1, std::nullopt, now);
            files_.updateLocalContent(op.fileId, size.value(), sha.value(), kRemoteStatusQueued, now);
            ++report.reEnqueued;
        }
    }

    return report;
}

}  // namespace tgdrive
