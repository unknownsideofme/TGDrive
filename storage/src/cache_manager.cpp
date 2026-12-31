#include "telegram_drive/storage/cache_manager.hpp"

#include <chrono>
#include <filesystem>

namespace tgdrive::storage {

namespace {

bool constantTimeEqual(const std::string& a, const std::string& b) noexcept {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

}  // namespace

CacheManager::CacheManager(
    ICacheRepository& repo,
    IStagingStore& staging,
    CacheConfig config,
    CanEvictFn canEvict,
    ClockFn clock
)
    : repo_(repo),
      staging_(staging),
      config_(config),
      canEvict_(std::move(canEvict)),
      clock_(clock ? std::move(clock) : defaultClock) {}

std::uint64_t CacheManager::defaultClock() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(now).count()
    );
}

void CacheManager::pin(std::string_view fileId) {
    std::lock_guard<std::mutex> lock(mutex_);
    ++pinCounts_[std::string(fileId)];
}

void CacheManager::unpin(std::string_view fileId) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = pinCounts_.find(std::string(fileId));
    if (it == pinCounts_.end()) return;
    if (it->second <= 1) {
        pinCounts_.erase(it);
    } else {
        --it->second;
    }
}

void CacheManager::recordHit(std::string_view fileId) {
    const std::uint64_t now = clock_();
    std::lock_guard<std::mutex> lock(mutex_);
    ++hits_;
    if (repo_.findById(fileId).has_value()) {
        repo_.touchAccess(fileId, now);
    }
}

void CacheManager::recordMiss() {
    std::lock_guard<std::mutex> lock(mutex_);
    ++misses_;
}

void CacheManager::recordEntry(
    std::string_view fileId,
    std::uint64_t sizeBytes,
    std::optional<std::string_view> checksum,
    std::string_view status
) {
    const std::uint64_t now = clock_();
    std::lock_guard<std::mutex> lock(mutex_);
    repo_.upsert(CacheEntry{
        .fileId = std::string(fileId),
        .localPath = staging_.pathFor(fileId),
        .sizeBytes = sizeBytes,
        .lastAccessedEpochSec = now,
        .checksum = checksum.has_value() ? std::optional<std::string>(std::string(*checksum)) : std::nullopt,
        .status = std::string(status),
    });
}

void CacheManager::removeEntry(std::string_view fileId) {
    std::lock_guard<std::mutex> lock(mutex_);
    repo_.remove(fileId);
}

std::uint64_t CacheManager::evictIfNeeded(std::uint64_t incomingBytes) {
    auto needsMoreSpace = [&](std::uint64_t used) -> bool {
        if (incomingBytes > config_.maxCacheBytes) return used > 0;
        if (used > config_.maxCacheBytes - incomingBytes) return true;
        if (config_.minFreeDiskBytes > 0) {
            std::error_code ec;
            const auto parentPath = std::filesystem::path(staging_.pathFor("probe")).parent_path();
            const auto dirSp = std::filesystem::space(parentPath, ec);
            if (!ec && dirSp.available < config_.minFreeDiskBytes) return used > 0;
        }
        return false;
    };

    std::vector<CacheEntry> candidates;
    std::uint64_t currentBytes = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        currentBytes = repo_.totalCachedBytes();
        if (!needsMoreSpace(currentBytes)) {
            return 0;
        }
        candidates = repo_.listByLru();
    }

    std::uint64_t freed = 0;
    for (const CacheEntry& entry : candidates) {
        const std::uint64_t remaining = (currentBytes > freed) ? (currentBytes - freed) : 0;
        if (!needsMoreSpace(remaining)) {
            break;
        }
        if (entry.status != kCacheStatusCached) {
            continue;
        }

        // Check eligibility without holding mutex_ to prevent lock inversion.
        if (canEvict_ && !canEvict_(entry.fileId)) {
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (pinCounts_.contains(entry.fileId)) {
                continue;
            }
            repo_.updateStatus(entry.fileId, kCacheStatusEvictionPending);
            staging_.remove(entry.fileId);
            repo_.remove(entry.fileId);
            ++evictions_;
            freed += entry.sizeBytes;
        }
    }
    return freed;
}

bool CacheManager::verifyEntry(std::string_view fileId) {
    std::optional<CacheEntry> entry;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        entry = repo_.findById(fileId);
    }
    if (!entry.has_value()) {
        return false;
    }

    const auto actualSize = staging_.fileSize(fileId);
    if (!actualSize.hasValue() || actualSize.value() != entry->sizeBytes) {
        removeEntry(fileId);
        staging_.remove(fileId);
        return false;
    }

    if (entry->checksum.has_value() && !entry->checksum->empty()) {
        const auto actualHash = staging_.computeSha256(fileId);
        if (!actualHash.hasValue() || !constantTimeEqual(actualHash.value(), *entry->checksum)) {
            removeEntry(fileId);
            staging_.remove(fileId);
            return false;
        }
    }
    return true;
}

CacheStats CacheManager::stats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return CacheStats{
        .hits = hits_,
        .misses = misses_,
        .evictions = evictions_,
        .usedBytes = repo_.totalCachedBytes(),
    };
}

}  // namespace tgdrive::storage
