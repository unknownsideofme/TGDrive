#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "telegram_drive/domain/node.hpp"

namespace tgdrive {

inline constexpr const char* kCacheStatusDownloading = "DOWNLOADING";
inline constexpr const char* kCacheStatusCached = "CACHED";
inline constexpr const char* kCacheStatusEvictionPending = "EVICTION_PENDING";

struct CacheEntry {
    std::string fileId;
    std::string localPath;
    std::uint64_t sizeBytes = 0;
    std::uint64_t lastAccessedEpochSec = 0;
    std::optional<std::string> checksum = std::nullopt;
    std::string status = kCacheStatusCached;
};

struct CacheStats {
    std::uint64_t hits = 0;
    std::uint64_t misses = 0;
    std::uint64_t evictions = 0;
    std::uint64_t usedBytes = 0;
};

class ICacheRepository {
public:
    virtual ~ICacheRepository() = default;

    [[nodiscard]] virtual std::optional<CacheEntry> findById(std::string_view fileId) const = 0;
    [[nodiscard]] virtual std::vector<CacheEntry> listByLru() const = 0;
    [[nodiscard]] virtual std::uint64_t totalCachedBytes() const = 0;

    virtual void upsert(const CacheEntry& entry) = 0;
    virtual void touchAccess(std::string_view fileId, std::uint64_t lastAccessedEpochSec) = 0;
    virtual void updateStatus(std::string_view fileId, std::string_view status) = 0;
    virtual void remove(std::string_view fileId) = 0;
};

class ICacheManager {
public:
    virtual ~ICacheManager() = default;

    virtual void pin(std::string_view fileId) = 0;
    virtual void unpin(std::string_view fileId) = 0;

    virtual void recordHit(std::string_view fileId) = 0;
    virtual void recordMiss() = 0;
    virtual void recordEntry(
        std::string_view fileId,
        std::uint64_t sizeBytes,
        std::optional<std::string_view> checksum,
        std::string_view status
    ) = 0;
    virtual void removeEntry(std::string_view fileId) = 0;

    [[nodiscard]] virtual std::uint64_t evictIfNeeded(std::uint64_t incomingBytes) = 0;
    [[nodiscard]] virtual bool verifyEntry(std::string_view fileId) = 0;
    [[nodiscard]] virtual CacheStats stats() const = 0;
};

class CachePinGuard {
public:
    CachePinGuard(ICacheManager* cache, std::string_view fileId)
        : cache_(cache), fileId_(fileId) {
        if (cache_ != nullptr) {
            cache_->pin(fileId_);
        }
    }
    ~CachePinGuard() {
        if (cache_ != nullptr) {
            cache_->unpin(fileId_);
        }
    }

    CachePinGuard(const CachePinGuard&) = delete;
    CachePinGuard& operator=(const CachePinGuard&) = delete;

private:
    ICacheManager* cache_;
    std::string fileId_;
};

}  // namespace tgdrive
