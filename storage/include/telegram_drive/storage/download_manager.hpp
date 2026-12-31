#pragma once

#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <string>
#include <unordered_map>

#include "telegram_drive/interfaces/i_storage_backend.hpp"
#include "telegram_drive/interfaces/i_storage_services.hpp"

namespace tgdrive::storage {

class DownloadManager final : public IFileDownloader {
public:
    DownloadManager(
        IStorageBackend& backend,
        IStagingStore& staging,
        std::filesystem::path tempDir
    );

    [[nodiscard]] Status ensureAvailable(const DownloadTask& task) override;
    std::size_t cleanupIncompleteDownloads();

private:
    struct InFlightState {
        bool done = false;
        Status result = Status::fail(FsError::IoError);
        std::size_t waiters = 0;
    };

    [[nodiscard]] Status performDownload(const DownloadTask& task);
    [[nodiscard]] static FsError mapStorageError(StorageError error) noexcept;

    IStorageBackend& backend_;
    IStagingStore& staging_;
    std::filesystem::path tempDir_;

    std::mutex mutex_;
    std::condition_variable cv_;
    std::unordered_map<std::string, InFlightState> inFlight_;
};

}  // namespace tgdrive::storage
