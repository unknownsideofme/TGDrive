#pragma once

#include <chrono>
#include <cstdint>
#include <string>

#include "telegram_drive/ipc/unix_socket_client.hpp"

namespace tgdrive::ipc {

// Portable 127.0.0.1 length-prefixed JSON transport authenticated with a per-launch token.
class LoopbackTcpClient final : public IIpcTransport {
public:
    LoopbackTcpClient(
        std::uint16_t port,
        std::string authToken,
        std::chrono::milliseconds timeout = std::chrono::seconds(120)
    );

    [[nodiscard]] StorageResult<std::string> sendRequest(const std::string& jsonPayload) override;

private:
    std::uint16_t port_;
    std::string authToken_;
    std::chrono::milliseconds timeout_;
};

}  // namespace tgdrive::ipc
