#pragma once

#include <functional>
#include <string>

#include "telegram_drive/interfaces/i_storage_backend.hpp"
#include "telegram_drive/ipc/unix_socket_client.hpp"

namespace tgdrive::ipc {

inline constexpr int kProtocolVersion = 1;

class IpcStorageBackend final : public IStorageBackend {
public:
    using RequestIdFn = std::function<std::string()>;

    explicit IpcStorageBackend(
        IIpcTransport& transport,
        RequestIdFn nextRequestId = defaultRequestId
    );

    [[nodiscard]] static StorageError mapErrorCode(const std::string& code) noexcept;

    [[nodiscard]] StorageResult<UploadResult> upload(const UploadRequest& request) override;
    [[nodiscard]] StorageResult<DownloadResult> download(const DownloadRequest& request) override;
    [[nodiscard]] StorageResult<RemoteFileMetadata> getMetadata(const RemoteFileId& id) override;
    [[nodiscard]] StorageResult<bool> exists(const RemoteFileId& id) override;

private:
    static std::string defaultRequestId();

    IIpcTransport& transport_;
    RequestIdFn nextRequestId_;
};

}  // namespace tgdrive::ipc
