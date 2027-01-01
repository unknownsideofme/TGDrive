#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

namespace tgdrive {

enum class StorageError {
    NotFound,
    AuthRequired,
    RateLimited,
    UnsupportedVersion,
    InvalidRequest,
    NetworkError,
    IpcError,
    InternalError,
};

template <typename T>
class StorageResult {
public:
    static StorageResult ok(T value) { return StorageResult(std::move(value)); }
    static StorageResult fail(
        StorageError error,
        std::string message = {},
        std::optional<std::uint64_t> retryAfterSeconds = std::nullopt
    ) {
        return StorageResult(error, std::move(message), retryAfterSeconds);
    }

    [[nodiscard]] bool hasValue() const noexcept {
        return std::holds_alternative<T>(state_);
    }

    [[nodiscard]] const T& value() const { return std::get<T>(state_); }
    [[nodiscard]] StorageError error() const { return std::get<Failure>(state_).code; }
    [[nodiscard]] const std::string& message() const {
        return std::get<Failure>(state_).message;
    }
    [[nodiscard]] std::optional<std::uint64_t> retryAfterSeconds() const {
        return std::get<Failure>(state_).retryAfterSeconds;
    }

private:
    struct Failure {
        StorageError code;
        std::string message;
        std::optional<std::uint64_t> retryAfterSeconds;
    };

    explicit StorageResult(T value) : state_(std::move(value)) {}
    StorageResult(
        StorageError error,
        std::string message,
        std::optional<std::uint64_t> retryAfterSeconds
    )
        : state_(Failure{error, std::move(message), retryAfterSeconds}) {}

    std::variant<T, Failure> state_;
};

struct RemoteFileId {
    std::string chatId;
    std::string messageId;

    auto operator<=>(const RemoteFileId&) const = default;
};

struct UploadRequest {
    std::string localPath;
    std::string filename;
    std::uint64_t sizeBytes = 0;
};

struct UploadResult {
    RemoteFileId id;
    std::optional<std::string> documentId;
    std::uint64_t sizeBytes = 0;
    std::uint64_t uploadedAtEpochSec = 0;
};

struct DownloadRequest {
    RemoteFileId id;
    std::string destinationPath;
};

struct DownloadResult {
    std::string destinationPath;
    std::uint64_t sizeBytes = 0;
};

struct RemoteFileMetadata {
    RemoteFileId id;
    std::optional<std::string> documentId;
    std::uint64_t sizeBytes = 0;
    std::uint64_t uploadedAtEpochSec = 0;
};

}  // namespace tgdrive
