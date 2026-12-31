#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <arpa/inet.h>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <filesystem>
#include <string>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <vector>

#include "telegram_drive/application/recovery_service.hpp"
#include "telegram_drive/application/virtual_fs_service.hpp"
#include "telegram_drive/fuse_adapter.hpp"
#include "telegram_drive/ipc/unix_socket_client.hpp"
#include "telegram_drive/metadata/cache_repository.hpp"
#include "telegram_drive/metadata/database.hpp"
#include "telegram_drive/metadata/directory_repository.hpp"
#include "telegram_drive/metadata/file_repository.hpp"
#include "telegram_drive/metadata/inode_manager.hpp"
#include "telegram_drive/metadata/operation_repository.hpp"
#include "telegram_drive/metadata/schema.hpp"
#include "telegram_drive/storage/cache_manager.hpp"
#include "telegram_drive/storage/staging_store.hpp"
#include "telegram_drive/storage/upload_manager.hpp"

namespace {

namespace fs = std::filesystem;

class TempDir {
public:
    explicit TempDir(const std::string& tag)
        : path_(fs::temp_directory_path() /
                ("tgdrive-edge-" + tag + "-" + std::to_string(getpid()) + "-" +
                 std::to_string(reinterpret_cast<std::uintptr_t>(this)))) {
        fs::remove_all(path_);
        fs::create_directories(path_);
    }
    ~TempDir() { fs::remove_all(path_); }
    [[nodiscard]] const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

class BlockingBackend final : public tgdrive::IStorageBackend {
public:
    std::atomic<bool> release{false};
    std::atomic<int> calls{0};

    tgdrive::StorageResult<tgdrive::UploadResult> upload(const tgdrive::UploadRequest& req) override {
        ++calls;
        while (!release.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return tgdrive::StorageResult<tgdrive::UploadResult>::ok(tgdrive::UploadResult{
            .id = tgdrive::RemoteFileId{"-1", "1"},
            .documentId = "d1",
            .sizeBytes = req.sizeBytes,
            .uploadedAtEpochSec = 100,
        });
    }
    tgdrive::StorageResult<tgdrive::DownloadResult> download(const tgdrive::DownloadRequest&) override {
        return tgdrive::StorageResult<tgdrive::DownloadResult>::fail(tgdrive::StorageError::NotFound);
    }
    tgdrive::StorageResult<tgdrive::RemoteFileMetadata> getMetadata(const tgdrive::RemoteFileId&) override {
        return tgdrive::StorageResult<tgdrive::RemoteFileMetadata>::fail(tgdrive::StorageError::NotFound);
    }
    tgdrive::StorageResult<bool> exists(const tgdrive::RemoteFileId&) override {
        return tgdrive::StorageResult<bool>::ok(false);
    }
};

class MissingDownloader final : public tgdrive::IFileDownloader {
public:
    tgdrive::Status ensureAvailable(const tgdrive::DownloadTask&) override {
        return tgdrive::Status::fail(tgdrive::FsError::NotFound);
    }
};

TEST(UnixSocketClientEdgeTest, rejectsInvalidPathsOversizedFrameAndDeadSocket) {
    tgdrive::ipc::UnixSocketClient empty("");
    EXPECT_EQ(empty.sendRequest("{}").error(), tgdrive::StorageError::InvalidRequest);

    tgdrive::ipc::UnixSocketClient tooLong("/tmp/" + std::string(120, 'a') + ".sock");
    EXPECT_EQ(tooLong.sendRequest("{}").error(), tgdrive::StorageError::InvalidRequest);

    tgdrive::ipc::UnixSocketClient dead("/tmp/tgdrive-no-such-socket.sock", std::chrono::milliseconds(100));
    EXPECT_EQ(dead.sendRequest("{}").error(), tgdrive::StorageError::IpcError);
    EXPECT_EQ(
        dead.sendRequest(std::string(tgdrive::ipc::kMaxFrameBytes + 1, 'x')).error(),
        tgdrive::StorageError::InvalidRequest
    );
}

TEST(UploadManagerEdgeTest, enforcesMaxQueueSizeBackpressure) {
    BlockingBackend backend;
    tgdrive::storage::UploadManager mgr(
        backend,
        [](const tgdrive::UploadTask&, const tgdrive::UploadResult&) {},
        [](const tgdrive::UploadTask&, tgdrive::StorageError, const std::string&) {},
        tgdrive::storage::UploadManagerConfig{.workerCount = 1, .maxQueueSize = 1}
    );

    ASSERT_TRUE(mgr.enqueue(tgdrive::UploadTask{"f1", "/tmp/1", "1", 1, "a"}));
    while (backend.calls.load() == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ASSERT_TRUE(mgr.enqueue(tgdrive::UploadTask{"f2", "/tmp/2", "2", 1, "b"}));
    EXPECT_FALSE(mgr.enqueue(tgdrive::UploadTask{"f3", "/tmp/3", "3", 1, "c"}));

    backend.release.store(true);
    mgr.waitForIdle();
}

TEST(FinderAndEdgeCasesTest, persistsChmodUtimensMasksSetuidAndHandlesXattrs) {
    TempDir dir("m8");
    const fs::path dbPath = dir.path() / "meta.db";
    {
        tgdrive::metadata::Database db(dbPath.string());
        tgdrive::metadata::migrateSchema(db, 100);
        tgdrive::metadata::SqliteDirectoryRepository dirs(db);
        tgdrive::metadata::SqliteFileRepository files(db);
        tgdrive::metadata::SqliteInodeManager inodes(db);
        tgdrive::metadata::SqliteCacheRepository cacheRepo(db);
        tgdrive::metadata::SqliteOperationRepository ops(db);
        tgdrive::storage::LocalStagingStore staging(dir.path() / "staging");
        MissingDownloader missingDl;
        tgdrive::VirtualFsService* svcPtr = nullptr;
        tgdrive::storage::CacheManager cache(
            cacheRepo,
            staging,
            {},
            [&](std::string_view id) { return svcPtr != nullptr && svcPtr->isFileEvictable(id); }
        );
        tgdrive::VirtualFsService svc(
            dirs,
            files,
            inodes,
            [&](const std::function<void()>& fn) { db.inTransaction(fn); },
            [] { return 1000ULL; },
            nullptr,
            &staging,
            nullptr,
            &missingDl,
            &cache,
            &ops
        );
        svcPtr = &svc;

        tgdrive::FuseAdapter adapter(svc, &svc, &svc);
        struct fuse_file_info fi {};
        ASSERT_EQ(adapter.create("/note.txt", 0644, &fi), 0);
        EXPECT_EQ(adapter.write("/note.txt", "abcdef", 6, 0, &fi), 6);
        ASSERT_EQ(adapter.truncate("/note.txt", 3, &fi), 0);
        EXPECT_EQ(svc.getAttributes("/note.txt").value().sizeBytes, 3U);

        // Un-uploaded dirty file must NOT be evictable
        const auto fileId = files.findChild("root", "note.txt")->id;
        EXPECT_FALSE(svc.isFileEvictable(fileId));

        // setuid/setgid bits must be stripped by chmod -> 0755
        ASSERT_EQ(adapter.chmod("/note.txt", 06755, nullptr), 0);
        EXPECT_EQ(svc.getAttributes("/note.txt").value().permissions, 0755U);

        struct timespec tv[2] = {{0, UTIME_OMIT}, {1234567890, 0}};
        ASSERT_EQ(adapter.utimens("/note.txt", tv, nullptr), 0);
        EXPECT_EQ(svc.getAttributes("/note.txt").value().modifiedAtEpochSec, 1234567890U);

        EXPECT_EQ(adapter.access("/note.txt", R_OK), 0);
        EXPECT_EQ(adapter.access("/missing", R_OK), -ENOENT);
        EXPECT_EQ(adapter.getxattr("/note.txt", "com.apple.quarantine", nullptr, 0), -ENOATTR);
        EXPECT_EQ(adapter.listxattr("/note.txt", nullptr, 0), 0);
        EXPECT_EQ(adapter.setxattr("/note.txt", "user.x", "v", 1, 0), -ENOTSUP);
        EXPECT_EQ(adapter.removexattr("/note.txt", "user.x"), -ENOATTR);
        ASSERT_EQ(adapter.flush("/note.txt", &fi), 0);
        ASSERT_EQ(adapter.release("/note.txt", &fi), 0);

        // Remote read failure propagates NotFound
        files.insert(tgdrive::FileRecord{
            .id = "remote_missing",
            .inode = inodes.allocate(),
            .parentId = "root",
            .name = "gone.bin",
            .sizeBytes = 5,
            .remoteStatus = tgdrive::kRemoteStatusUploaded,
            .createdAtEpochSec = 100,
            .modifiedAtEpochSec = 100,
        });
        files.markUploaded("remote_missing", "-1001", "99", "abc", 5, 100);
        const auto gone = svc.readFile("/gone.bin", 0, 10);
        ASSERT_FALSE(gone.hasValue());
        EXPECT_EQ(gone.error(), tgdrive::FsError::NotFound);

        // Duplicate unlink cleans staging & cache
        ASSERT_TRUE(svc.createFile("/tmp.txt").hasValue());
        ASSERT_EQ(adapter.write("/tmp.txt", "hi", 2, 0, &fi), 2);
        const auto tmpId = files.findChild("root", "tmp.txt")->id;
        ASSERT_TRUE(staging.exists(tmpId));
        ASSERT_EQ(adapter.unlink("/tmp.txt"), 0);
        EXPECT_FALSE(staging.exists(tmpId));
        EXPECT_FALSE(cacheRepo.findById(tmpId).has_value());
    }

    // Verify chmod & mtime persisted across DB reopen
    tgdrive::metadata::Database reopened(dbPath.string());
    tgdrive::metadata::migrateSchema(reopened, 2000);
    tgdrive::metadata::SqliteFileRepository files(reopened);
    const auto note = files.findChild("root", "note.txt");
    ASSERT_TRUE(note.has_value());
    EXPECT_EQ(note->permissions, 0755U);
    EXPECT_EQ(note->modifiedAtEpochSec, 1234567890U);
}

TEST(RecoveryEdgeTest, deduplicatesDuplicateOpsAndCountsBrokenUploadedRefs) {
    TempDir dir("rec-edge");
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 100);
    tgdrive::metadata::SqliteFileRepository files(db);
    tgdrive::metadata::SqliteInodeManager inodes(db);
    tgdrive::metadata::SqliteCacheRepository cacheRepo(db);
    tgdrive::metadata::SqliteOperationRepository ops(db);
    tgdrive::storage::LocalStagingStore staging(dir.path());

    struct CountingScheduler final : public tgdrive::IUploadScheduler {
        int count = 0;
        bool enqueue(tgdrive::UploadTask) override {
            ++count;
            return true;
        }
    } scheduler;

    files.insert(tgdrive::FileRecord{
        .id = "dup",
        .inode = inodes.allocate(),
        .parentId = "root",
        .name = "dup.txt",
        .sizeBytes = 3,
        .remoteStatus = tgdrive::kRemoteStatusQueued,
        .createdAtEpochSec = 100,
        .modifiedAtEpochSec = 100,
    });
    ASSERT_TRUE(staging.writeAt("dup", 0, reinterpret_cast<const std::uint8_t*>("abc"), 3).hasValue());
    ops.insert(tgdrive::OperationRecord{"op1", tgdrive::kOpTypeUpload, "dup", tgdrive::kOpStatusPending, 0, std::nullopt, 100, 100});
    ops.insert(tgdrive::OperationRecord{"op2", tgdrive::kOpTypeUpload, "dup", tgdrive::kOpStatusInProgress, 0, std::nullopt, 101, 101});

    // Broken UPLOADED file missing chatId/messageId
    files.insert(tgdrive::FileRecord{
        .id = "broken",
        .inode = inodes.allocate(),
        .parentId = "root",
        .name = "broken.txt",
        .sizeBytes = 3,
        .remoteStatus = tgdrive::kRemoteStatusUploaded,
        .createdAtEpochSec = 100,
        .modifiedAtEpochSec = 100,
    });
    ASSERT_TRUE(staging.writeAt("broken", 0, reinterpret_cast<const std::uint8_t*>("xyz"), 3).hasValue());
    cacheRepo.upsert(tgdrive::CacheEntry{"broken", staging.pathFor("broken"), 3, 100, std::nullopt, tgdrive::kCacheStatusCached});

    tgdrive::RecoveryService recovery(files, ops, cacheRepo, staging, scheduler, [] { return 200ULL; });
    const auto report = recovery.recoverAndCheck();

    EXPECT_EQ(report.reEnqueued, 1U);
    EXPECT_EQ(scheduler.count, 1);
    EXPECT_EQ(report.brokenUploadedRefs, 1U);
    EXPECT_EQ(ops.listIncomplete().size(), 1U);
}


TEST(UnixSocketClientLoopbackTest, roundtripsPartialReadsAndRejectsBadResponses) {
    const std::string sockPath = "/tmp/tgd-ipc-" + std::to_string(getpid()) + ".sock";
    ::unlink(sockPath.c_str());

    auto runServer = [&](auto handler) {
        const int srv = ::socket(AF_UNIX, SOCK_STREAM, 0);
        EXPECT_GE(srv, 0);
        struct sockaddr_un addr {};
        addr.sun_family = AF_UNIX;
        std::memcpy(addr.sun_path, sockPath.c_str(), sockPath.size() + 1);
        EXPECT_EQ(::bind(srv, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)), 0);
        EXPECT_EQ(::listen(srv, 1), 0);
        std::thread t([srv, handler = std::move(handler)] {
            const int cli = ::accept(srv, nullptr, nullptr);
            if (cli >= 0) {
                std::uint32_t reqNetLen = 0;
                if (::recv(cli, &reqNetLen, sizeof(reqNetLen), MSG_WAITALL) == 4) {
                    const std::uint32_t reqLen = ntohl(reqNetLen);
                    std::string req(reqLen, '\0');
                    (void)::recv(cli, req.data(), reqLen, MSG_WAITALL);
                }
                handler(cli);
                ::close(cli);
            }
            ::close(srv);
        });
        return t;
    };

    tgdrive::ipc::UnixSocketClient client(sockPath, std::chrono::milliseconds(500));

    // Case 1: valid response sent in split chunks
    {
        auto t = runServer([](int cli) {
            const std::string body = R"({"ok":true})";
            const std::uint32_t netLen = htonl(static_cast<std::uint32_t>(body.size()));
            (void)::send(cli, &netLen, 2, 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            (void)::send(cli, reinterpret_cast<const char*>(&netLen) + 2, 2, 0);
            (void)::send(cli, body.data(), 4, 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            (void)::send(cli, body.data() + 4, body.size() - 4, 0);
        });
        const auto res = client.sendRequest(R"({"ping":1})");
        t.join();
        ASSERT_TRUE(res.hasValue());
        EXPECT_EQ(res.value(), R"({"ok":true})");
        ::unlink(sockPath.c_str());
    }

    // Case 2: zero-length response header
    {
        auto t = runServer([](int cli) {
            const std::uint32_t zero = 0;
            (void)::send(cli, &zero, sizeof(zero), 0);
        });
        const auto res = client.sendRequest("{}");
        t.join();
        EXPECT_EQ(res.error(), tgdrive::StorageError::IpcError);
        ::unlink(sockPath.c_str());
    }

    // Case 3: oversized response header
    {
        auto t = runServer([](int cli) {
            const std::uint32_t huge = htonl(static_cast<std::uint32_t>(tgdrive::ipc::kMaxFrameBytes + 1));
            (void)::send(cli, &huge, sizeof(huge), 0);
        });
        const auto res = client.sendRequest("{}");
        t.join();
        EXPECT_EQ(res.error(), tgdrive::StorageError::IpcError);
        ::unlink(sockPath.c_str());
    }

    // Case 4: truncated payload (EOF before declared length)
    {
        auto t = runServer([](int cli) {
            const std::uint32_t len = htonl(20);
            (void)::send(cli, &len, sizeof(len), 0);
            (void)::send(cli, "short", 5, 0);
        });
        const auto res = client.sendRequest("{}");
        t.join();
        EXPECT_EQ(res.error(), tgdrive::StorageError::IpcError);
        ::unlink(sockPath.c_str());
    }
}

}  // namespace
