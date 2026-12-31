#pragma once

#include <cstdint>
#include <functional>

#include "telegram_drive/interfaces/i_cache.hpp"
#include "telegram_drive/interfaces/i_operations.hpp"
#include "telegram_drive/interfaces/i_repositories.hpp"
#include "telegram_drive/interfaces/i_storage_services.hpp"

namespace tgdrive {

class RecoveryService {
public:
    using ClockFn = std::function<std::uint64_t()>;

    RecoveryService(
        IFileRepository& files,
        IOperationRepository& operations,
        ICacheRepository& cacheRepo,
        IStagingStore& staging,
        IUploadScheduler& uploader,
        ClockFn clock = {}
    );

    [[nodiscard]] RecoveryReport recoverAndCheck();

private:
    static std::uint64_t defaultClock();

    IFileRepository& files_;
    IOperationRepository& operations_;
    ICacheRepository& cacheRepo_;
    IStagingStore& staging_;
    IUploadScheduler& uploader_;
    ClockFn clock_;
};

}  // namespace tgdrive
