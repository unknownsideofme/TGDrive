#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "telegram_drive/domain/node.hpp"

namespace tgdrive {

class IReadOnlyFilesystem {
public:
    virtual ~IReadOnlyFilesystem() = default;

    [[nodiscard]] virtual Result<NodeAttributes> getAttributes(
        std::string_view path
    ) const = 0;

    [[nodiscard]] virtual Result<std::vector<DirEntry>> readDirectory(
        std::string_view path
    ) const = 0;

    [[nodiscard]] virtual Result<ByteBuffer> readFile(
        std::string_view path,
        std::uint64_t offset,
        std::size_t length
    ) const = 0;

    [[nodiscard]] virtual Result<std::string> readLink(std::string_view /*path*/) const {
        return Result<std::string>::fail(FsError::InvalidPath);
    }
};

class IMutableMetadataFilesystem {
public:
    virtual ~IMutableMetadataFilesystem() = default;

    [[nodiscard]] virtual Status createDirectory(std::string_view path) = 0;
    [[nodiscard]] virtual Status createFile(std::string_view path) = 0;
    [[nodiscard]] virtual Status rename(
        std::string_view fromPath,
        std::string_view toPath,
        bool replaceExisting = true
    ) = 0;
    [[nodiscard]] virtual Status removeFile(std::string_view path) = 0;
    [[nodiscard]] virtual Status removeDirectory(std::string_view path) = 0;
    [[nodiscard]] virtual Status setPermissions(std::string_view path, std::uint32_t permissions) = 0;
    [[nodiscard]] virtual Status setModifiedTime(std::string_view path, std::uint64_t modifiedAtEpochSec) = 0;

    [[nodiscard]] virtual Status createSymlink(
        std::string_view /*target*/,
        std::string_view /*linkPath*/
    ) {
        return Status::fail(FsError::PermissionDenied);
    }
};

class IWritableFileContent {
public:
    virtual ~IWritableFileContent() = default;

    [[nodiscard]] virtual Result<std::size_t> writeFile(
        std::string_view path,
        std::uint64_t offset,
        const std::uint8_t* data,
        std::size_t length
    ) = 0;

    [[nodiscard]] virtual Status truncateFile(
        std::string_view path,
        std::uint64_t newSize
    ) = 0;

    [[nodiscard]] virtual Status flushFile(std::string_view path) = 0;
};

}  // namespace tgdrive
