#pragma once

#include "telegram_drive/interfaces/i_repositories.hpp"
#include "telegram_drive/metadata/database.hpp"

namespace tgdrive::metadata {

class SqliteDirectoryRepository final : public IDirectoryRepository {
public:
    explicit SqliteDirectoryRepository(Database& db);

    [[nodiscard]] std::optional<DirectoryRecord> findById(std::string_view id) const override;
    [[nodiscard]] std::optional<DirectoryRecord> findChild(
        std::string_view parentId,
        std::string_view name
    ) const override;
    [[nodiscard]] std::vector<DirectoryRecord> listChildren(
        std::string_view parentId
    ) const override;

    void insert(const DirectoryRecord& record) override;
    void move(
        std::string_view id,
        std::string_view newParentId,
        std::string_view newName,
        std::uint64_t modifiedAtEpochSec
    ) override;
    void softDelete(std::string_view id, std::uint64_t deletedAtEpochSec) override;
    void updatePermissions(std::string_view id, std::uint32_t permissions, std::uint64_t modifiedAtEpochSec) override;
    void updateModifiedTime(std::string_view id, std::uint64_t modifiedAtEpochSec) override;

private:
    Database& db_;
};

}  // namespace tgdrive::metadata
