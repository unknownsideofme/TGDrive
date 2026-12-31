#pragma once

#include "telegram_drive/domain/storage.hpp"

namespace tgdrive {

class IStorageBackend {
public:
    virtual ~IStorageBackend() = default;

    [[nodiscard]] virtual StorageResult<UploadResult> upload(
        const UploadRequest& request
    ) = 0;

    [[nodiscard]] virtual StorageResult<DownloadResult> download(
        const DownloadRequest& request
    ) = 0;

    [[nodiscard]] virtual StorageResult<RemoteFileMetadata> getMetadata(
        const RemoteFileId& id
    ) = 0;

    [[nodiscard]] virtual StorageResult<bool> exists(
        const RemoteFileId& id
    ) = 0;
};

}  // namespace tgdrive
