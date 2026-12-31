#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

#include "telegram_drive/domain/storage.hpp"

namespace tgdrive::ipc {

inline constexpr std::size_t kMaxFrameBytes = 1024U * 1024U;

class IIpcTransport {
public:
    virtual ~IIpcTransport() = default;

    [[nodiscard]] virtual StorageResult<std::string> sendRequest(
        const std::string& jsonPayload
    ) = 0;
};

class UnixSocketClient final : public IIpcTransport {
public:
    explicit UnixSocketClient(
        std::string socketPath,
        std::chrono::milliseconds timeout = std::chrono::seconds(30)
    );

    [[nodiscard]] StorageResult<std::string> sendRequest(
        const std::string& jsonPayload
    ) override;

private:
    std::string socketPath_;
    std::chrono::milliseconds timeout_;
};

}  // namespace tgdrive::ipc
