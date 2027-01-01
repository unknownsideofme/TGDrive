#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <queue>
#include <unordered_set>
#include <thread>
#include <vector>

#include "telegram_drive/domain/storage.hpp"
#include "telegram_drive/interfaces/i_storage_backend.hpp"
#include "telegram_drive/interfaces/i_storage_services.hpp"

namespace tgdrive::storage {

struct UploadManagerConfig {
    std::size_t workerCount = 2;
    std::size_t maxQueueSize = 64;
    std::size_t maxRetries = 3;
    std::chrono::milliseconds baseBackoff = std::chrono::milliseconds(100);
    std::chrono::milliseconds maxBackoff = std::chrono::seconds(5);
};

class UploadManager final : public IUploadScheduler {
public:
    using OnUploadedFn = std::function<void(const UploadTask&, const UploadResult&)>;
    using OnFailedFn = std::function<void(const UploadTask&, StorageError, const std::string&)>;
    using ShouldSkipFn = std::function<bool(const UploadTask&)>;
    using SleepFn = std::function<void(std::chrono::milliseconds)>;

    UploadManager(
        IStorageBackend& backend,
        OnUploadedFn onUploaded,
        OnFailedFn onFailed,
        UploadManagerConfig config = {},
        ShouldSkipFn shouldSkip = {},
        SleepFn sleepFn = {}
    );
    ~UploadManager() override;

    UploadManager(const UploadManager&) = delete;
    UploadManager& operator=(const UploadManager&) = delete;

    [[nodiscard]] bool enqueue(UploadTask task) override;
    [[nodiscard]] bool isActive(std::string_view fileId) const override;
    void waitForIdle();
    void stop();

    [[nodiscard]] static bool isTransientError(StorageError error) noexcept;

private:
    void workerLoop();
    void processTask(const UploadTask& task);
    [[nodiscard]] std::chrono::milliseconds computeBackoff(std::size_t attempt) const;

    IStorageBackend& backend_;
    OnUploadedFn onUploaded_;
    OnFailedFn onFailed_;
    UploadManagerConfig config_;
    ShouldSkipFn shouldSkip_;
    SleepFn sleepFn_;

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::condition_variable idleCv_;
    std::queue<UploadTask> queue_;
    std::unordered_set<std::string> activeIds_;
    std::size_t inFlight_ = 0;
    bool stopping_ = false;
    std::vector<std::thread> workers_;
};

}  // namespace tgdrive::storage
