#include <gtest/gtest.h>

#include <nlohmann/json.hpp>
#include <string>

#include "telegram_drive/ipc/ipc_storage_backend.hpp"

namespace {

using json = nlohmann::json;

class FakeTransport final : public tgdrive::ipc::IIpcTransport {
public:
    std::string lastRequest;
    tgdrive::StorageResult<std::string> nextResponse =
        tgdrive::StorageResult<std::string>::fail(tgdrive::StorageError::IpcError);

    tgdrive::StorageResult<std::string> sendRequest(const std::string& payload) override {
        lastRequest = payload;
        return nextResponse;
    }
};

TEST(IpcStorageBackendTest, mapsErrorCodes) {
    using tgdrive::StorageError;
    using tgdrive::ipc::IpcStorageBackend;

    EXPECT_EQ(IpcStorageBackend::mapErrorCode("NOT_FOUND"), StorageError::NotFound);
    EXPECT_EQ(IpcStorageBackend::mapErrorCode("AUTH_REQUIRED"), StorageError::AuthRequired);
    EXPECT_EQ(IpcStorageBackend::mapErrorCode("RATE_LIMITED"), StorageError::RateLimited);
    EXPECT_EQ(
        IpcStorageBackend::mapErrorCode("UNSUPPORTED_VERSION"),
        StorageError::UnsupportedVersion
    );
    EXPECT_EQ(IpcStorageBackend::mapErrorCode("INVALID_REQUEST"), StorageError::InvalidRequest);
    EXPECT_EQ(IpcStorageBackend::mapErrorCode("NETWORK_ERROR"), StorageError::NetworkError);
    EXPECT_EQ(IpcStorageBackend::mapErrorCode("UNKNOWN"), StorageError::InternalError);
}

TEST(IpcStorageBackendTest, uploadSendsVersionedPayloadAndParsesResponse) {
    FakeTransport transport;
    transport.nextResponse = tgdrive::StorageResult<std::string>::ok(json{
        {"version", 1},
        {"request_id", "req-1"},
        {"status", "success"},
        {"payload", {
            {"chat_id", "-100123"},
            {"message_id", "42"},
            {"document_id", "999"},
            {"size", 1024},
            {"uploaded_at", 1700000000},
        }},
    }.dump());

    tgdrive::ipc::IpcStorageBackend backend(transport, [] { return "req-1"; });
    const auto res = backend.upload(tgdrive::UploadRequest{
        .localPath = "/tmp/file.pdf",
        .filename = "file.pdf",
        .sizeBytes = 1024,
    });

    ASSERT_TRUE(res.hasValue());
    EXPECT_EQ(res.value().id.chatId, "-100123");
    EXPECT_EQ(res.value().id.messageId, "42");
    EXPECT_EQ(res.value().documentId, "999");
    EXPECT_EQ(res.value().sizeBytes, 1024U);

    const json sent = json::parse(transport.lastRequest);
    EXPECT_EQ(sent["version"], 1);
    EXPECT_EQ(sent["request_id"], "req-1");
    EXPECT_EQ(sent["operation"], "upload");
    EXPECT_EQ(sent["payload"]["local_path"], "/tmp/file.pdf");
    EXPECT_EQ(sent["payload"]["filename"], "file.pdf");
}

TEST(IpcStorageBackendTest, rejectsMismatchedRequestIdAndUnsupportedVersion) {
    FakeTransport transport;
    tgdrive::ipc::IpcStorageBackend backend(transport, [] { return "req-expected"; });

    transport.nextResponse = tgdrive::StorageResult<std::string>::ok(json{
        {"version", 1},
        {"request_id", "req-other"},
        {"status", "success"},
        {"payload", {{"exists", true}}},
    }.dump());
    const auto mismatch = backend.exists(tgdrive::RemoteFileId{"1", "2"});
    ASSERT_FALSE(mismatch.hasValue());
    EXPECT_EQ(mismatch.error(), tgdrive::StorageError::IpcError);

    transport.nextResponse = tgdrive::StorageResult<std::string>::ok(json{
        {"version", 2},
        {"request_id", "req-expected"},
        {"status", "success"},
        {"payload", {{"exists", true}}},
    }.dump());
    const auto badVer = backend.exists(tgdrive::RemoteFileId{"1", "2"});
    ASSERT_FALSE(badVer.hasValue());
    EXPECT_EQ(badVer.error(), tgdrive::StorageError::UnsupportedVersion);
}

TEST(IpcStorageBackendTest, translatesRemoteErrorEnvelopeAndHandlesDownloadMetadata) {
    FakeTransport transport;
    tgdrive::ipc::IpcStorageBackend backend(transport, [] { return "req-9"; });

    transport.nextResponse = tgdrive::StorageResult<std::string>::ok(json{
        {"version", 1},
        {"request_id", "req-9"},
        {"status", "error"},
        {"error", {{"code", "NOT_FOUND"}, {"message", "deleted"}}},
    }.dump());
    const auto missing = backend.getMetadata(tgdrive::RemoteFileId{"1", "99"});
    ASSERT_FALSE(missing.hasValue());
    EXPECT_EQ(missing.error(), tgdrive::StorageError::NotFound);
    EXPECT_EQ(missing.message(), "deleted");

    transport.nextResponse = tgdrive::StorageResult<std::string>::ok(json{
        {"version", 1},
        {"request_id", "req-9"},
        {"status", "success"},
        {"payload", {{"destination_path", "/tmp/out.bin"}, {"size", 77}}},
    }.dump());
    const auto dl = backend.download(tgdrive::DownloadRequest{
        .id = tgdrive::RemoteFileId{"1", "2"},
        .destinationPath = "/tmp/out.bin",
    });
    ASSERT_TRUE(dl.hasValue());
    EXPECT_EQ(dl.value().sizeBytes, 77U);
}

TEST(IpcStorageBackendTest, rejectsWrongJsonFieldTypesWithoutThrowing) {
    FakeTransport transport;
    tgdrive::ipc::IpcStorageBackend backend(transport, [] { return "req-t"; });

    transport.nextResponse = tgdrive::StorageResult<std::string>::ok(json{
        {"version", 1},
        {"request_id", "req-t"},
        {"status", "success"},
        {"payload", {{"chat_id", 123}, {"message_id", 456}}},
    }.dump());
    const auto up = backend.upload(tgdrive::UploadRequest{"/tmp/a", "a", 1});
    ASSERT_FALSE(up.hasValue());
    EXPECT_EQ(up.error(), tgdrive::StorageError::IpcError);

    transport.nextResponse = tgdrive::StorageResult<std::string>::ok(json{
        {"version", true},
        {"request_id", "req-t"},
        {"status", "success"},
        {"payload", {{"exists", true}}},
    }.dump());
    const auto ex = backend.exists(tgdrive::RemoteFileId{"1", "2"});
    ASSERT_FALSE(ex.hasValue());
    EXPECT_EQ(ex.error(), tgdrive::StorageError::UnsupportedVersion);
}


TEST(IpcStorageBackendTest, parsesRetryAfterSecondsOnRateLimitedError) {
    class RateLimitTransport final : public tgdrive::ipc::IIpcTransport {
    public:
        tgdrive::StorageResult<std::string> sendRequest(const std::string&) override {
            return tgdrive::StorageResult<std::string>::ok(
                R"({"version":1,"request_id":"r1","status":"error","error":{"code":"RATE_LIMITED","message":"wait","retry_after_seconds":12}})"
            );
        }
    } transport;

    tgdrive::ipc::IpcStorageBackend backend(transport, [] { return "r1"; });
    const auto res = backend.upload(tgdrive::UploadRequest{"/tmp/a", "a", 1});
    ASSERT_FALSE(res.hasValue());
    EXPECT_EQ(res.error(), tgdrive::StorageError::RateLimited);
    ASSERT_TRUE(res.retryAfterSeconds().has_value());
    EXPECT_EQ(*res.retryAfterSeconds(), 12U);
}

}  // namespace
