#include "telegram_drive/storage/download_manager.hpp"

#include <cstring>
#include "telegram_drive/platform.hpp"

#include "telegram_drive/storage/sha256.hpp"

namespace tgdrive::storage {

namespace {

constexpr const char* kTempPrefix = ".tgdrive-dl-";

bool constantTimeEqual(const std::string& a, const std::string& b) noexcept {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

class TempFileGuard {
public:
    explicit TempFileGuard(std::string path) : path_(std::move(path)) {}
    ~TempFileGuard() {
        if (!path_.empty()) {
            std::error_code ec;
            std::filesystem::remove(path_, ec);
        }
    }
    TempFileGuard(const TempFileGuard&) = delete;
    TempFileGuard& operator=(const TempFileGuard&) = delete;

    void release() noexcept { path_.clear(); }
    [[nodiscard]] const std::string& path() const noexcept { return path_; }

private:
    std::string path_;
};

}  // namespace

DownloadManager::DownloadManager(
    IStorageBackend& backend,
    IStagingStore& staging,
    std::filesystem::path tempDir
)
    : backend_(backend), staging_(staging), tempDir_(std::move(tempDir)) {
    std::filesystem::create_directories(tempDir_);
    platform::restrictiveChmod(tempDir_.string(), 0700);
}

FsError DownloadManager::mapStorageError(StorageError error) noexcept {
    switch (error) {
        case StorageError::NotFound:
            return FsError::NotFound;
        case StorageError::AuthRequired:
            return FsError::PermissionDenied;
        case StorageError::InvalidRequest:
            return FsError::InvalidPath;
        case StorageError::RateLimited:
            return FsError::Busy;
        case StorageError::NetworkError:
        case StorageError::IpcError:
        case StorageError::UnsupportedVersion:
        case StorageError::InternalError:
            return FsError::IoError;
    }
    return FsError::IoError;
}

std::size_t DownloadManager::cleanupIncompleteDownloads() {
    std::size_t removed = 0;
    std::error_code ec;
    if (!std::filesystem::is_directory(tempDir_, ec)) {
        return 0;
    }
    for (const auto& entry : std::filesystem::directory_iterator(tempDir_, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind(kTempPrefix, 0) == 0) {
            std::error_code rmEc;
            if (std::filesystem::remove(entry.path(), rmEc) && !rmEc) {
                ++removed;
            }
        }
    }
    return removed;
}

Status DownloadManager::ensureAvailable(const DownloadTask& task) {
    if (staging_.exists(task.fileId)) {
        return okStatus();
    }

    bool isLeader = false;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        if (staging_.exists(task.fileId)) {
            return okStatus();
        }

        auto it = inFlight_.find(task.fileId);
        if (it == inFlight_.end()) {
            inFlight_.emplace(task.fileId, InFlightState{});
            isLeader = true;
        } else {
            InFlightState& state = it->second;
            ++state.waiters;
            cv_.wait(lock, [&] { return state.done; });
            const Status result = state.result;
            --state.waiters;
            if (state.waiters == 0) {
                inFlight_.erase(task.fileId);
            }
            return result;
        }
    }

    const Status outcome = isLeader ? performDownload(task) : Status::fail(FsError::IoError);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = inFlight_.find(task.fileId);
        if (it != inFlight_.end()) {
            it->second.result = outcome;
            it->second.done = true;
            if (it->second.waiters == 0) {
                inFlight_.erase(it);
            }
        }
    }
    cv_.notify_all();
    return outcome;
}

Status DownloadManager::performDownload(const DownloadTask& task) {
    const auto tempPath = platform::createUniqueTempFile(tempDir_, ".tgdrive-dl-");
    if (!tempPath.has_value()) {
        return Status::fail(FsError::IoError);
    }
    TempFileGuard tempGuard(*tempPath);

    const auto dlResult = backend_.download(DownloadRequest{
        .id = RemoteFileId{task.chatId, task.messageId},
        .destinationPath = tempGuard.path(),
    });
    if (!dlResult.hasValue()) {
        return Status::fail(mapStorageError(dlResult.error()));
    }

    std::error_code ec;
    const auto fstatus = std::filesystem::symlink_status(tempGuard.path(), ec);
    if (ec || !std::filesystem::is_regular_file(fstatus)) {
        return Status::fail(FsError::IoError);
    }
    const auto actualSize = static_cast<std::uint64_t>(std::filesystem::file_size(tempGuard.path(), ec));
    if (ec) {
        return Status::fail(FsError::IoError);
    }
    if (task.expectedSizeBytes > 0 && actualSize != task.expectedSizeBytes) {
        return Status::fail(FsError::IoError);
    }

    if (task.expectedSha256.has_value() && !task.expectedSha256->empty()) {
        const auto actualSha = computeFileSha256(tempGuard.path());
        if (!actualSha.hasValue() || !constantTimeEqual(actualSha.value(), *task.expectedSha256)) {
            return Status::fail(FsError::IoError);
        }
    }

    const auto installed = staging_.installFile(task.fileId, tempGuard.path(), false);
    if (installed.hasValue()) {
        tempGuard.release();
    }
    return installed;
}

}  // namespace tgdrive::storage
