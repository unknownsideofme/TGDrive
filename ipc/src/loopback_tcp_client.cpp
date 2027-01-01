#include "telegram_drive/ipc/loopback_tcp_client.hpp"

#include <cstring>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
static constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
static void closeSocket(SocketHandle s) { ::closesocket(s); }
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using SocketHandle = int;
static constexpr SocketHandle kInvalidSocket = -1;
static void closeSocket(SocketHandle s) { ::close(s); }
#endif

namespace tgdrive::ipc {

namespace {

class ScopedSocket {
public:
    explicit ScopedSocket(SocketHandle s) noexcept : s_(s) {}
    ~ScopedSocket() {
        if (s_ != kInvalidSocket) closeSocket(s_);
    }
    ScopedSocket(const ScopedSocket&) = delete;
    ScopedSocket& operator=(const ScopedSocket&) = delete;
    [[nodiscard]] SocketHandle get() const noexcept { return s_; }
    [[nodiscard]] bool valid() const noexcept { return s_ != kInvalidSocket; }

private:
    SocketHandle s_;
};

bool writeAll(SocketHandle s, const void* data, std::size_t length) {
    const auto* ptr = static_cast<const char*>(data);
    std::size_t written = 0;
    while (written < length) {
        const auto n = ::send(s, ptr + written, static_cast<int>(length - written), 0);
        if (n < 0) {
#ifndef _WIN32
            if (errno == EINTR) continue;
#endif
            return false;
        }
        if (n == 0) return false;
        written += static_cast<std::size_t>(n);
    }
    return true;
}

bool readAll(SocketHandle s, void* data, std::size_t length) {
    auto* ptr = static_cast<char*>(data);
    std::size_t total = 0;
    while (total < length) {
        const auto n = ::recv(s, ptr + total, static_cast<int>(length - total), 0);
        if (n < 0) {
#ifndef _WIN32
            if (errno == EINTR) continue;
#endif
            return false;
        }
        if (n == 0) return false;
        total += static_cast<std::size_t>(n);
    }
    return true;
}

void applyTimeout(SocketHandle s, int optName, std::chrono::milliseconds timeout) {
#ifdef _WIN32
    const DWORD ms = static_cast<DWORD>(timeout.count());
    ::setsockopt(s, SOL_SOCKET, optName, reinterpret_cast<const char*>(&ms), sizeof(ms));
#else
    struct timeval tv {};
    tv.tv_sec = static_cast<time_t>(timeout.count() / 1000);
    tv.tv_usec = static_cast<suseconds_t>((timeout.count() % 1000) * 1000);
    ::setsockopt(s, SOL_SOCKET, optName, &tv, sizeof(tv));
#endif
}

}  // namespace

LoopbackTcpClient::LoopbackTcpClient(
    std::uint16_t port,
    std::string authToken,
    std::chrono::milliseconds timeout
)
    : port_(port), authToken_(std::move(authToken)), timeout_(timeout) {}

StorageResult<std::string> LoopbackTcpClient::sendRequest(const std::string& jsonPayload) {
    if (port_ == 0 || authToken_.empty()) {
        return StorageResult<std::string>::fail(
            StorageError::InvalidRequest,
            "Loopback IPC port and auth token must be non-empty"
        );
    }

    std::string wirePayload = jsonPayload;
    try {
        auto parsed = nlohmann::json::parse(jsonPayload);
        if (!parsed.is_object()) {
            return StorageResult<std::string>::fail(StorageError::InvalidRequest, "IPC payload must be a JSON object");
        }
        parsed["auth_token"] = authToken_;
        wirePayload = parsed.dump();
    } catch (const nlohmann::json::exception& exc) {
        return StorageResult<std::string>::fail(StorageError::InvalidRequest, exc.what());
    }

    if (wirePayload.empty() || wirePayload.size() > kMaxFrameBytes) {
        return StorageResult<std::string>::fail(StorageError::InvalidRequest, "IPC request frame size out of range");
    }

    ScopedSocket sock(::socket(AF_INET, SOCK_STREAM, 0));
    if (!sock.valid()) {
        return StorageResult<std::string>::fail(StorageError::IpcError, "Failed to create loopback socket");
    }

    applyTimeout(sock.get(), SO_SNDTIMEO, timeout_);
    applyTimeout(sock.get(), SO_RCVTIMEO, timeout_);
#ifdef SO_NOSIGPIPE
    const int one = 1;
    ::setsockopt(sock.get(), SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif

    struct sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port_);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (::connect(sock.get(), reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        return StorageResult<std::string>::fail(StorageError::IpcError, "Loopback connect failed");
    }

    const std::uint32_t netLen = htonl(static_cast<std::uint32_t>(wirePayload.size()));
    if (!writeAll(sock.get(), &netLen, sizeof(netLen)) ||
        !writeAll(sock.get(), wirePayload.data(), wirePayload.size())) {
        return StorageResult<std::string>::fail(StorageError::IpcError, "Failed writing IPC request frame");
    }

    std::uint32_t respNetLen = 0;
    if (!readAll(sock.get(), &respNetLen, sizeof(respNetLen))) {
        return StorageResult<std::string>::fail(StorageError::IpcError, "Failed reading IPC response header");
    }
    const std::uint32_t respLen = ntohl(respNetLen);
    if (respLen == 0 || respLen > kMaxFrameBytes) {
        return StorageResult<std::string>::fail(StorageError::IpcError, "Invalid IPC response frame length");
    }

    std::string response(respLen, '\0');
    if (!readAll(sock.get(), response.data(), respLen)) {
        return StorageResult<std::string>::fail(StorageError::IpcError, "Failed reading IPC response payload");
    }

    return StorageResult<std::string>::ok(std::move(response));
}

}  // namespace tgdrive::ipc
