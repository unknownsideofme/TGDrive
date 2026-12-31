#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>

#include "telegram_drive/interfaces/i_cache.hpp"
#include "telegram_drive/interfaces/i_storage_services.hpp"

namespace tgdrive::storage {

struct CacheConfig {
    std::uint64_t maxCacheBytes = 512ULL * 1024ULL * 1024ULL;
    std::uint64_t minFreeDiskBytes = 0;
};

class CacheManager final : public ICacheManager {
public:
    using CanEvictFn = std::function<bool(std::string_view fileId)>;
    using ClockFn = std::function<std::uint64_t()>;

    CacheManager(
        ICacheRepository& repo,
        IStagingStore& staging,
        CacheConfig config = {},
        CanEvictFn canEvict = {},
        ClockFn clock = {}
    );

    void pin(std::string_view fileId) override;
    void unpin(std::string_view fileId) override;

    void recordHit(std::string_view fileId) override;
    void recordMiss() override;
    void recordEntry(
        std::string_view fileId,
        std::uint64_t sizeBytes,
        std::optional<std::string_view> checksum,
        std::string_view status
    ) override;
    void removeEntry(std::string_view fileId) override;

    [[nodiscard]] std::uint64_t evictIfNeeded(std::uint64_t incomingBytes) override;
    [[nodiscard]] bool verifyEntry(std::string_view fileId) override;
    [[nodiscard]] CacheStats stats() const override;

private:
    static std::uint64_t defaultClock();

    ICacheRepository& repo_;
    IStagingStore& staging_;
    CacheConfig config_;
    CanEvictFn canEvict_;
    ClockFn clock_;

    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::size_t> pinCounts_;
    std::uint64_t hits_ = 0;
    std::uint64_t misses_ = 0;
    std::uint64_t evictions_ = 0;
};

}  // namespace tgdrive::storage
