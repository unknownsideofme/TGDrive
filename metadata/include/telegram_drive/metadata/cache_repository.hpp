#pragma once

#include "telegram_drive/interfaces/i_cache.hpp"
#include "telegram_drive/metadata/database.hpp"

namespace tgdrive::metadata {

class SqliteCacheRepository final : public ICacheRepository {
public:
    explicit SqliteCacheRepository(Database& db);

    [[nodiscard]] std::optional<CacheEntry> findById(std::string_view fileId) const override;
    [[nodiscard]] std::vector<CacheEntry> listByLru() const override;
    [[nodiscard]] std::uint64_t totalCachedBytes() const override;

    void upsert(const CacheEntry& entry) override;
    void touchAccess(std::string_view fileId, std::uint64_t lastAccessedEpochSec) override;
    void updateStatus(std::string_view fileId, std::string_view status) override;
    void remove(std::string_view fileId) override;

private:
    Database& db_;
};

}  // namespace tgdrive::metadata
