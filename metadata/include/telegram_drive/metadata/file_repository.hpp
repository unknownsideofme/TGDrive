#pragma once

#include "telegram_drive/interfaces/i_repositories.hpp"
#include "telegram_drive/metadata/database.hpp"

namespace tgdrive::metadata {

class SqliteFileRepository final : public IFileRepository {
public:
    explicit SqliteFileRepository(Database& db);

    [[nodiscard]] std::optional<FileRecord> findChild(
        std::string_view parentId,
        std::string_view name
    ) const override;
    [[nodiscard]] std::vector<FileRecord> listChildren(
        std::string_view parentId
    ) const override;

    void insert(const FileRecord& record) override;
    void move(
        std::string_view id,
        std::string_view newParentId,
        std::string_view newName,
        std::uint64_t modifiedAtEpochSec
    ) override;
    void softDelete(std::string_view id, std::uint64_t deletedAtEpochSec) override;

private:
    Database& db_;
};

}  // namespace tgdrive::metadata
