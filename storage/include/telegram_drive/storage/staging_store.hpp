#pragma once

#include <filesystem>
#include <mutex>
#include <string>

#include "telegram_drive/interfaces/i_storage_services.hpp"

namespace tgdrive::storage {

class LocalStagingStore final : public IStagingStore {
public:
    explicit LocalStagingStore(std::filesystem::path stagingDir);

    [[nodiscard]] const std::filesystem::path& directory() const noexcept { return stagingDir_; }

    [[nodiscard]] bool exists(std::string_view fileId) const override;
    [[nodiscard]] std::string pathFor(std::string_view fileId) const override;

    [[nodiscard]] Result<std::size_t> writeAt(
        std::string_view fileId,
        std::uint64_t offset,
        const std::uint8_t* data,
        std::size_t length
    ) override;

    [[nodiscard]] Result<ByteBuffer> readAt(
        std::string_view fileId,
        std::uint64_t offset,
        std::size_t length
    ) const override;

    [[nodiscard]] Status truncate(
        std::string_view fileId,
        std::uint64_t newSize
    ) override;

    [[nodiscard]] Result<std::uint64_t> fileSize(std::string_view fileId) const override;
    [[nodiscard]] Result<std::string> computeSha256(std::string_view fileId) const override;
    [[nodiscard]] Status installFile(
        std::string_view fileId,
        const std::string& sourceTempPath,
        bool overwriteExisting = false
    ) override;
    void remove(std::string_view fileId) override;
    std::size_t cleanupStaleTempFiles();

private:
    [[nodiscard]] static bool isValidFileId(std::string_view fileId) noexcept;
    [[nodiscard]] std::filesystem::path resolvePath(std::string_view fileId) const;

    std::filesystem::path stagingDir_;
    mutable std::mutex mutex_;
};

}  // namespace tgdrive::storage
