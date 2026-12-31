#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "telegram_drive/domain/node.hpp"

namespace tgdrive {

class IInodeAllocator {
public:
    virtual ~IInodeAllocator() = default;

    [[nodiscard]] virtual InodeId allocate() = 0;
};

class IDirectoryRepository {
public:
    virtual ~IDirectoryRepository() = default;

    [[nodiscard]] virtual std::optional<DirectoryRecord> findById(std::string_view id) const = 0;
    [[nodiscard]] virtual std::optional<DirectoryRecord> findChild(
        std::string_view parentId,
        std::string_view name
    ) const = 0;
    [[nodiscard]] virtual std::vector<DirectoryRecord> listChildren(
        std::string_view parentId
    ) const = 0;

    virtual void insert(const DirectoryRecord& record) = 0;
    virtual void move(
        std::string_view id,
        std::string_view newParentId,
        std::string_view newName,
        std::uint64_t modifiedAtEpochSec
    ) = 0;
    virtual void softDelete(std::string_view id, std::uint64_t deletedAtEpochSec) = 0;
    virtual void updatePermissions(std::string_view id, std::uint32_t permissions, std::uint64_t modifiedAtEpochSec) = 0;
    virtual void updateModifiedTime(std::string_view id, std::uint64_t modifiedAtEpochSec) = 0;
};

class IFileRepository {
public:
    virtual ~IFileRepository() = default;

    [[nodiscard]] virtual std::optional<FileRecord> findById(std::string_view id) const = 0;
    [[nodiscard]] virtual std::optional<FileRecord> findChild(
        std::string_view parentId,
        std::string_view name
    ) const = 0;
    [[nodiscard]] virtual std::vector<FileRecord> listChildren(
        std::string_view parentId
    ) const = 0;

    virtual void insert(const FileRecord& record) = 0;
    virtual void move(
        std::string_view id,
        std::string_view newParentId,
        std::string_view newName,
        std::uint64_t modifiedAtEpochSec
    ) = 0;
    virtual void softDelete(std::string_view id, std::uint64_t deletedAtEpochSec) = 0;

    virtual void updateLocalContent(
        std::string_view id,
        std::uint64_t sizeBytes,
        std::optional<std::string_view> sha256,
        std::string_view remoteStatus,
        std::uint64_t modifiedAtEpochSec
    ) = 0;

    virtual void markUploaded(
        std::string_view id,
        std::string_view telegramChatId,
        std::string_view telegramMessageId,
        std::string_view sha256,
        std::uint64_t sizeBytes,
        std::uint64_t modifiedAtEpochSec
    ) = 0;

    virtual void updateRemoteStatus(
        std::string_view id,
        std::string_view remoteStatus,
        std::uint64_t modifiedAtEpochSec
    ) = 0;
    virtual void updatePermissions(std::string_view id, std::uint32_t permissions, std::uint64_t modifiedAtEpochSec) = 0;
    virtual void updateModifiedTime(std::string_view id, std::uint64_t modifiedAtEpochSec) = 0;
};

}  // namespace tgdrive
