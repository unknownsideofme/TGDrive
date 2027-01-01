#include "telegram_drive/ipc/ipc_storage_backend.hpp"

#include <atomic>
#include <nlohmann/json.hpp>

namespace tgdrive::ipc {

namespace {

using json = nlohmann::json;

StorageResult<json> callOperation(
    IIpcTransport& transport,
    const std::string& requestId,
    const std::string& operation,
    const json& payload
) {
    const json request{
        {"version", kProtocolVersion},
        {"request_id", requestId},
        {"operation", operation},
        {"payload", payload},
    };

    const auto raw = transport.sendRequest(request.dump());
    if (!raw.hasValue()) {
        return StorageResult<json>::fail(raw.error(), raw.message());
    }

    json response;
    try {
        response = json::parse(raw.value());
    } catch (const json::exception& exc) {
        return StorageResult<json>::fail(StorageError::IpcError, exc.what());
    }

    if (!response.is_object()) {
        return StorageResult<json>::fail(StorageError::IpcError, "IPC response is not an object");
    }
    if (!response.contains("version") || !response["version"].is_number_integer() ||
        response["version"].get<std::int64_t>() != kProtocolVersion) {
        return StorageResult<json>::fail(
            StorageError::UnsupportedVersion,
            "IPC response protocol version mismatch"
        );
    }
    if (!response.contains("request_id") || !response["request_id"].is_string() ||
        response["request_id"].get<std::string>() != requestId) {
        return StorageResult<json>::fail(
            StorageError::IpcError,
            "IPC response request_id mismatch"
        );
    }

    if (!response.contains("status") || !response["status"].is_string()) {
        return StorageResult<json>::fail(StorageError::IpcError, "Malformed IPC response status");
    }
    const std::string status = response["status"].get<std::string>();
    if (status == "error") {
        const json err = (response.contains("error") && response["error"].is_object())
            ? response["error"]
            : json::object();
        const std::string code = (err.contains("code") && err["code"].is_string())
            ? err["code"].get<std::string>()
            : "INTERNAL_ERROR";
        const std::string message = (err.contains("message") && err["message"].is_string())
            ? err["message"].get<std::string>()
            : "Unknown remote error";
        std::optional<std::uint64_t> retryAfter;
        if (err.contains("retry_after_seconds") && err["retry_after_seconds"].is_number_unsigned()) {
            retryAfter = err["retry_after_seconds"].get<std::uint64_t>();
        }
        return StorageResult<json>::fail(IpcStorageBackend::mapErrorCode(code), message, retryAfter);
    }
    if (status != "success" || !response.contains("payload") || !response["payload"].is_object()) {
        return StorageResult<json>::fail(StorageError::IpcError, "Malformed IPC response envelope");
    }

    return StorageResult<json>::ok(response["payload"]);
}

std::optional<std::string> optionalString(const json& obj, const char* key) {
    if (!obj.contains(key) || !obj[key].is_string()) {
        return std::nullopt;
    }
    return obj[key].get<std::string>();
}

std::string stringOr(const json& obj, const char* key, const std::string& fallback) {
    return (obj.contains(key) && obj[key].is_string()) ? obj[key].get<std::string>() : fallback;
}

std::uint64_t uint64OrZero(const json& obj, const char* key) {
    return (obj.contains(key) && obj[key].is_number_unsigned()) ? obj[key].get<std::uint64_t>() : 0U;
}

}  // namespace

IpcStorageBackend::IpcStorageBackend(IIpcTransport& transport, RequestIdFn nextRequestId)
    : transport_(transport), nextRequestId_(std::move(nextRequestId)) {}

std::string IpcStorageBackend::defaultRequestId() {
    static std::atomic<std::uint64_t> counter{0};
    return "req-" + std::to_string(++counter);
}

StorageError IpcStorageBackend::mapErrorCode(const std::string& code) noexcept {
    if (code == "NOT_FOUND") return StorageError::NotFound;
    if (code == "AUTH_REQUIRED") return StorageError::AuthRequired;
    if (code == "RATE_LIMITED") return StorageError::RateLimited;
    if (code == "UNSUPPORTED_VERSION") return StorageError::UnsupportedVersion;
    if (code == "INVALID_REQUEST") return StorageError::InvalidRequest;
    if (code == "NETWORK_ERROR") return StorageError::NetworkError;
    return StorageError::InternalError;
}

StorageResult<UploadResult> IpcStorageBackend::upload(const UploadRequest& request) {
    const auto payload = callOperation(
        transport_,
        nextRequestId_(),
        "upload",
        json{
            {"local_path", request.localPath},
            {"filename", request.filename},
            {"size", request.sizeBytes},
        }
    );
    if (!payload.hasValue()) {
        return StorageResult<UploadResult>::fail(payload.error(), payload.message(), payload.retryAfterSeconds());
    }

    const json& obj = payload.value();
    if (!obj.contains("chat_id") || !obj["chat_id"].is_string() ||
        !obj.contains("message_id") || !obj["message_id"].is_string()) {
        return StorageResult<UploadResult>::fail(StorageError::IpcError, "Missing or invalid upload identifiers");
    }

    return StorageResult<UploadResult>::ok(UploadResult{
        .id = RemoteFileId{
            obj["chat_id"].get<std::string>(),
            obj["message_id"].get<std::string>(),
        },
        .documentId = optionalString(obj, "document_id"),
        .sizeBytes = uint64OrZero(obj, "size"),
        .uploadedAtEpochSec = uint64OrZero(obj, "uploaded_at"),
    });
}

StorageResult<DownloadResult> IpcStorageBackend::download(const DownloadRequest& request) {
    const auto payload = callOperation(
        transport_,
        nextRequestId_(),
        "download",
        json{
            {"chat_id", request.id.chatId},
            {"message_id", request.id.messageId},
            {"destination_path", request.destinationPath},
        }
    );
    if (!payload.hasValue()) {
        return StorageResult<DownloadResult>::fail(payload.error(), payload.message(), payload.retryAfterSeconds());
    }

    const json& obj = payload.value();
    return StorageResult<DownloadResult>::ok(DownloadResult{
        .destinationPath = stringOr(obj, "destination_path", request.destinationPath),
        .sizeBytes = uint64OrZero(obj, "size"),
    });
}

StorageResult<RemoteFileMetadata> IpcStorageBackend::getMetadata(const RemoteFileId& id) {
    const auto payload = callOperation(
        transport_,
        nextRequestId_(),
        "get_metadata",
        json{
            {"chat_id", id.chatId},
            {"message_id", id.messageId},
        }
    );
    if (!payload.hasValue()) {
        return StorageResult<RemoteFileMetadata>::fail(payload.error(), payload.message(), payload.retryAfterSeconds());
    }

    const json& obj = payload.value();
    return StorageResult<RemoteFileMetadata>::ok(RemoteFileMetadata{
        .id = RemoteFileId{
            stringOr(obj, "chat_id", id.chatId),
            stringOr(obj, "message_id", id.messageId),
        },
        .documentId = optionalString(obj, "document_id"),
        .sizeBytes = uint64OrZero(obj, "size"),
        .uploadedAtEpochSec = uint64OrZero(obj, "uploaded_at"),
    });
}

StorageResult<bool> IpcStorageBackend::exists(const RemoteFileId& id) {
    const auto payload = callOperation(
        transport_,
        nextRequestId_(),
        "exists",
        json{
            {"chat_id", id.chatId},
            {"message_id", id.messageId},
        }
    );
    if (!payload.hasValue()) {
        return StorageResult<bool>::fail(payload.error(), payload.message(), payload.retryAfterSeconds());
    }

    const json& obj = payload.value();
    if (!obj.contains("exists") || !obj["exists"].is_boolean()) {
        return StorageResult<bool>::fail(StorageError::IpcError, "Missing exists boolean");
    }
    return StorageResult<bool>::ok(obj["exists"].get<bool>());
}

}  // namespace tgdrive::ipc
