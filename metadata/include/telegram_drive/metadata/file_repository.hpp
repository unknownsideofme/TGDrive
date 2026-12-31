#pragma once

#include "telegram_drive/interfaces/i_repositories.hpp"
#include "telegram_drive/metadata/database.hpp"

namespace tgdrive::metadata {

class SqliteFileRepository final : public IFileRepository {
public:
    explicit SqliteFileRepository(Database& db);

    [[nodiscard]] std::optional<FileRecord> findById(std::string_view id) const override;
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

    void updateLocalContent(
        std::string_view id,
        std::uint64_t sizeBytes,
        std::optional<std::string_view> sha256,
        std::string_view remoteStatus,
        std::uint64_t modifiedAtEpochSec
    ) override;

    void markUploaded(
        std::string_view id,
        std::string_view telegramChatId,
        std::string_view telegramMessageId,
        std::string_view sha256,
        std::uint64_t sizeBytes,
        std::uint64_t modifiedAtEpochSec
    ) override;

    void updateRemoteStatus(
        std::string_view id,
        std::string_view remoteStatus,
        std::uint64_t modifiedAtEpochSec
    ) override;
    void updatePermissions(std::string_view id, std::uint32_t permissions, std::uint64_t modifiedAtEpochSec) override;
    void updateModifiedTime(std::string_view id, std::uint64_t modifiedAtEpochSec) override;

private:
    Database& db_;
};

}  // namespace tgdrive::metadata
