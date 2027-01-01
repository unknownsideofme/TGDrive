#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "telegram_drive/domain/node.hpp"

namespace tgdrive {

struct UploadTask {
    std::string fileId;
    std::string localPath;
    std::string filename;
    std::uint64_t sizeBytes = 0;
    std::string sha256;
};

struct DownloadTask {
    std::string fileId;
    std::string chatId;
    std::string messageId;
    std::uint64_t expectedSizeBytes = 0;
    std::optional<std::string> expectedSha256 = std::nullopt;
};

class IStagingStore {
public:
    virtual ~IStagingStore() = default;

    [[nodiscard]] virtual bool exists(std::string_view fileId) const = 0;
    [[nodiscard]] virtual std::string pathFor(std::string_view fileId) const = 0;

    [[nodiscard]] virtual Result<std::size_t> writeAt(
        std::string_view fileId,
        std::uint64_t offset,
        const std::uint8_t* data,
        std::size_t length
    ) = 0;

    [[nodiscard]] virtual Result<ByteBuffer> readAt(
        std::string_view fileId,
        std::uint64_t offset,
        std::size_t length
    ) const = 0;

    [[nodiscard]] virtual Status truncate(
        std::string_view fileId,
        std::uint64_t newSize
    ) = 0;

    [[nodiscard]] virtual Result<std::uint64_t> fileSize(std::string_view fileId) const = 0;
    [[nodiscard]] virtual Result<std::string> computeSha256(std::string_view fileId) const = 0;
    [[nodiscard]] virtual Status installFile(
        std::string_view fileId,
        const std::string& sourceTempPath,
        bool overwriteExisting = false
    ) = 0;
    virtual void remove(std::string_view fileId) = 0;
};

class IUploadScheduler {
public:
    virtual ~IUploadScheduler() = default;

    [[nodiscard]] virtual bool enqueue(UploadTask task) = 0;
    [[nodiscard]] virtual bool isActive(std::string_view /*fileId*/) const { return false; }
};

class IFileDownloader {
public:
    virtual ~IFileDownloader() = default;

    [[nodiscard]] virtual Status ensureAvailable(const DownloadTask& task) = 0;
};

}  // namespace tgdrive
