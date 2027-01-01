#include "telegram_drive/storage/upload_manager.hpp"

#include <algorithm>
#include <random>

namespace tgdrive::storage {

UploadManager::UploadManager(
    IStorageBackend& backend,
    OnUploadedFn onUploaded,
    OnFailedFn onFailed,
    UploadManagerConfig config,
    ShouldSkipFn shouldSkip,
    SleepFn sleepFn
)
    : backend_(backend),
      onUploaded_(std::move(onUploaded)),
      onFailed_(std::move(onFailed)),
      config_(config),
      shouldSkip_(std::move(shouldSkip)),
      sleepFn_(sleepFn ? std::move(sleepFn) : [this](std::chrono::milliseconds d) {
          std::unique_lock<std::mutex> lock(mutex_);
          cv_.wait_for(lock, d, [this] { return stopping_; });
      }) {
    const std::size_t count = std::max<std::size_t>(1, config_.workerCount);
    workers_.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        workers_.emplace_back([this] { workerLoop(); });
    }
}

UploadManager::~UploadManager() {
    stop();
}

bool UploadManager::isTransientError(StorageError error) noexcept {
    switch (error) {
        case StorageError::NetworkError:
        case StorageError::RateLimited:
        case StorageError::IpcError:
            return true;
        case StorageError::NotFound:
        case StorageError::AuthRequired:
        case StorageError::UnsupportedVersion:
        case StorageError::InvalidRequest:
        case StorageError::InternalError:
            return false;
    }
    return false;
}

bool UploadManager::enqueue(UploadTask task) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_ || activeIds_.contains(task.fileId) || queue_.size() >= config_.maxQueueSize) {
            return false;
        }
        activeIds_.insert(task.fileId);
        queue_.push(std::move(task));
    }
    cv_.notify_one();
    return true;
}

bool UploadManager::isActive(std::string_view fileId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return activeIds_.contains(std::string(fileId));
}

void UploadManager::waitForIdle() {
    std::unique_lock<std::mutex> lock(mutex_);
    idleCv_.wait(lock, [this] { return queue_.empty() && inFlight_ == 0; });
}

void UploadManager::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        stopping_ = true;
    }
    cv_.notify_all();
    for (std::thread& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    workers_.clear();
}

std::chrono::milliseconds UploadManager::computeBackoff(std::size_t attempt) const {
    const auto shift = std::min<std::size_t>(attempt, 10);
    const auto rawMs = config_.baseBackoff.count() * (1LL << shift);
    const auto cappedMs = std::min<std::int64_t>(rawMs, config_.maxBackoff.count());
    const auto jitterMax = std::max<std::int64_t>(1, cappedMs / 4);

    thread_local std::mt19937_64 rng(std::random_device{}());
    std::uniform_int_distribution<std::int64_t> dist(0, jitterMax);
    return std::chrono::milliseconds(std::min<std::int64_t>(cappedMs + dist(rng), config_.maxBackoff.count()));
}

void UploadManager::workerLoop() {
    while (true) {
        UploadTask task;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_ && queue_.empty()) {
                return;
            }
            task = std::move(queue_.front());
            queue_.pop();
            ++inFlight_;
        }

        processTask(task);

        {
            std::lock_guard<std::mutex> lock(mutex_);
            activeIds_.erase(task.fileId);
            --inFlight_;
            if (queue_.empty() && inFlight_ == 0) {
                idleCv_.notify_all();
            }
        }
    }
}

void UploadManager::processTask(const UploadTask& task) {
    if (shouldSkip_ && shouldSkip_(task)) {
        return;
    }

    const UploadRequest request{
        .localPath = task.localPath,
        .filename = task.filename,
        .sizeBytes = task.sizeBytes,
    };

    StorageError lastError = StorageError::InternalError;
    std::string lastMessage;

    for (std::size_t attempt = 0; attempt <= config_.maxRetries; ++attempt) {
        const auto result = backend_.upload(request);
        if (result.hasValue()) {
            if (onUploaded_) {
                onUploaded_(task, result.value());
            }
            return;
        }

        lastError = result.error();
        lastMessage = result.message();
        if (!isTransientError(lastError) || attempt == config_.maxRetries) {
            break;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopping_) break;
        }
        auto delay = computeBackoff(attempt);
        if (lastError == StorageError::RateLimited && result.retryAfterSeconds().has_value()) {
            constexpr std::uint64_t kMaxRetryAfterSec = 3600;
            const auto sec = std::min<std::uint64_t>(*result.retryAfterSeconds(), kMaxRetryAfterSec);
            delay = std::max(delay, std::chrono::milliseconds(sec * 1000ULL));
        }
        sleepFn_(delay);
    }

    if (onFailed_) {
        onFailed_(task, lastError, lastMessage);
    }
}

}  // namespace tgdrive::storage
