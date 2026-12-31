#include "telegram_drive/ipc/unix_socket_client.hpp"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace tgdrive::ipc {

namespace {

class ScopedFd {
public:
    explicit ScopedFd(int fd) noexcept : fd_(fd) {}
    ~ScopedFd() {
        if (fd_ >= 0) {
            ::close(fd_);
        }
    }

    ScopedFd(const ScopedFd&) = delete;
    ScopedFd& operator=(const ScopedFd&) = delete;

    [[nodiscard]] int get() const noexcept { return fd_; }
    [[nodiscard]] bool valid() const noexcept { return fd_ >= 0; }

private:
    int fd_;
};

bool writeAll(int fd, const void* data, std::size_t length) {
    const auto* ptr = static_cast<const std::uint8_t*>(data);
    std::size_t written = 0;
    while (written < length) {
        const ssize_t n = ::send(fd, ptr + written, length - written, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        written += static_cast<std::size_t>(n);
    }
    return true;
}

bool readAll(int fd, void* data, std::size_t length) {
    auto* ptr = static_cast<std::uint8_t*>(data);
    std::size_t total = 0;
    while (total < length) {
        const ssize_t n = ::recv(fd, ptr + total, length - total, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        total += static_cast<std::size_t>(n);
    }
    return true;
}

void applyTimeout(int fd, int optName, std::chrono::milliseconds timeout) {
    struct timeval tv {};
    tv.tv_sec = static_cast<time_t>(timeout.count() / 1000);
    tv.tv_usec = static_cast<suseconds_t>((timeout.count() % 1000) * 1000);
    ::setsockopt(fd, SOL_SOCKET, optName, &tv, sizeof(tv));
}

}  // namespace

UnixSocketClient::UnixSocketClient(std::string socketPath, std::chrono::milliseconds timeout)
    : socketPath_(std::move(socketPath)), timeout_(timeout) {}

StorageResult<std::string> UnixSocketClient::sendRequest(const std::string& jsonPayload) {
    if (jsonPayload.empty() || jsonPayload.size() > kMaxFrameBytes) {
        return StorageResult<std::string>::fail(
            StorageError::InvalidRequest,
            "IPC request frame size out of range"
        );
    }

    struct sockaddr_un addr {};
    if (socketPath_.empty() || socketPath_.size() >= sizeof(addr.sun_path)) {
        return StorageResult<std::string>::fail(
            StorageError::InvalidRequest,
            "Unix socket path is empty or exceeds AF_UNIX limit"
        );
    }

    ScopedFd fd(::socket(AF_UNIX, SOCK_STREAM, 0));
    if (!fd.valid()) {
        return StorageResult<std::string>::fail(
            StorageError::IpcError,
            std::strerror(errno)
        );
    }

    applyTimeout(fd.get(), SO_SNDTIMEO, timeout_);
    applyTimeout(fd.get(), SO_RCVTIMEO, timeout_);
#ifdef SO_NOSIGPIPE
    const int one = 1;
    ::setsockopt(fd.get(), SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif

    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, socketPath_.c_str(), socketPath_.size() + 1);

    if (::connect(fd.get(), reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        return StorageResult<std::string>::fail(
            StorageError::IpcError,
            std::string("connect failed: ") + std::strerror(errno)
        );
    }

    const std::uint32_t netLen = htonl(static_cast<std::uint32_t>(jsonPayload.size()));
    if (!writeAll(fd.get(), &netLen, sizeof(netLen)) ||
        !writeAll(fd.get(), jsonPayload.data(), jsonPayload.size())) {
        return StorageResult<std::string>::fail(
            StorageError::IpcError,
            "Failed writing IPC request frame"
        );
    }

    std::uint32_t respNetLen = 0;
    if (!readAll(fd.get(), &respNetLen, sizeof(respNetLen))) {
        return StorageResult<std::string>::fail(
            StorageError::IpcError,
            "Failed reading IPC response header"
        );
    }

    const std::uint32_t respLen = ntohl(respNetLen);
    if (respLen == 0 || respLen > kMaxFrameBytes) {
        return StorageResult<std::string>::fail(
            StorageError::IpcError,
            "Invalid IPC response frame length"
        );
    }

    std::string response(respLen, '\0');
    if (!readAll(fd.get(), response.data(), respLen)) {
        return StorageResult<std::string>::fail(
            StorageError::IpcError,
            "Failed reading IPC response payload"
        );
    }

    return StorageResult<std::string>::ok(std::move(response));
}

}  // namespace tgdrive::ipc
