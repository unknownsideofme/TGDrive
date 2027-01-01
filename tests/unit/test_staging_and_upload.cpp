#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "telegram_drive/application/virtual_fs_service.hpp"
#include "telegram_drive/metadata/database.hpp"
#include "telegram_drive/metadata/directory_repository.hpp"
#include "telegram_drive/metadata/file_repository.hpp"
#include "telegram_drive/metadata/inode_manager.hpp"
#include "telegram_drive/metadata/schema.hpp"
#include "telegram_drive/storage/staging_store.hpp"
#include "telegram_drive/storage/upload_manager.hpp"

namespace {

namespace fs = std::filesystem;

class TempDir {
public:
    explicit TempDir(const std::string& tag)
        : path_(fs::temp_directory_path() /
                ("tgdrive-" + tag + "-" + std::to_string(getpid()) + "-" +
                 std::to_string(reinterpret_cast<std::uintptr_t>(this)))) {
        fs::remove_all(path_);
    }
    ~TempDir() { fs::remove_all(path_); }
    [[nodiscard]] const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

class FakeStorageBackend final : public tgdrive::IStorageBackend {
public:
    std::mutex mutex;
    std::vector<tgdrive::UploadRequest> uploads;
    std::function<tgdrive::StorageResult<tgdrive::UploadResult>(const tgdrive::UploadRequest&)> onUpload;

    tgdrive::StorageResult<tgdrive::UploadResult> upload(
        const tgdrive::UploadRequest& request
    ) override {
        {
            std::lock_guard<std::mutex> lock(mutex);
            uploads.push_back(request);
        }
        if (onUpload) return onUpload(request);
        return tgdrive::StorageResult<tgdrive::UploadResult>::ok(tgdrive::UploadResult{
            .id = tgdrive::RemoteFileId{"-1001", "42"},
            .documentId = "doc-42",
            .sizeBytes = request.sizeBytes,
            .uploadedAtEpochSec = 1700000000,
        });
    }

    tgdrive::StorageResult<tgdrive::DownloadResult> download(
        const tgdrive::DownloadRequest&
    ) override {
        return tgdrive::StorageResult<tgdrive::DownloadResult>::fail(tgdrive::StorageError::NotFound);
    }

    tgdrive::StorageResult<tgdrive::RemoteFileMetadata> getMetadata(
        const tgdrive::RemoteFileId&
    ) override {
        return tgdrive::StorageResult<tgdrive::RemoteFileMetadata>::fail(tgdrive::StorageError::NotFound);
    }

    tgdrive::StorageResult<bool> exists(const tgdrive::RemoteFileId&) override {
        return tgdrive::StorageResult<bool>::ok(false);
    }
};

std::string toString(const tgdrive::ByteBuffer& bytes) {
    return std::string(bytes.begin(), bytes.end());
}

TEST(StagingStoreTest, supportsOffsetWritesTruncateSha256AndRestrictivePermissions) {
    TempDir dir("staging");
    tgdrive::storage::LocalStagingStore store(dir.path());

    struct stat dirSt {};
    ASSERT_EQ(::stat(dir.path().c_str(), &dirSt), 0);
    EXPECT_EQ(dirSt.st_mode & 0777, 0700);

    const std::string part1 = "hello world";
    const auto w1 = store.writeAt(
        "file_1",
        0,
        reinterpret_cast<const std::uint8_t*>(part1.data()),
        part1.size()
    );
    ASSERT_TRUE(w1.hasValue());
    EXPECT_EQ(w1.value(), part1.size());

    // Out-of-order overwrite of "world" -> "TGDr!"
    const std::string patch = "TGDr!";
    const auto w2 = store.writeAt(
        "file_1",
        6,
        reinterpret_cast<const std::uint8_t*>(patch.data()),
        patch.size()
    );
    ASSERT_TRUE(w2.hasValue());

    struct stat fileSt {};
    ASSERT_EQ(::stat(store.pathFor("file_1").c_str(), &fileSt), 0);
    EXPECT_EQ(fileSt.st_mode & 0777, 0600);

    const auto full = store.readAt("file_1", 0, 100);
    ASSERT_TRUE(full.hasValue());
    EXPECT_EQ(toString(full.value()), "hello TGDr!");

    ASSERT_TRUE(store.truncate("file_1", 5).hasValue());
    EXPECT_EQ(store.fileSize("file_1").value(), 5U);

    // Known SHA-256 of "hello"
    const auto hash = store.computeSha256("file_1");
    ASSERT_TRUE(hash.hasValue());
    EXPECT_EQ(hash.value(), "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824");

    // Reject path traversal IDs
    EXPECT_FALSE(store.writeAt("../escape", 0, reinterpret_cast<const std::uint8_t*>("x"), 1).hasValue());
    store.remove("file_1");
    EXPECT_FALSE(store.exists("file_1"));
}

TEST(UploadManagerTest, retriesTransientErrorsAndSkipsRetriesOnPermanentErrors) {
    FakeStorageBackend backend;
    std::atomic<int> attempts{0};
    std::atomic<int> uploaded{0};
    std::atomic<int> failed{0};
    std::vector<std::chrono::milliseconds> sleeps;

    backend.onUpload = [&](const tgdrive::UploadRequest& req) {
        const int n = ++attempts;
        if (req.filename == "transient.txt" && n < 3) {
            return tgdrive::StorageResult<tgdrive::UploadResult>::fail(
                tgdrive::StorageError::NetworkError,
                "offline"
            );
        }
        if (req.filename == "perm.txt") {
            return tgdrive::StorageResult<tgdrive::UploadResult>::fail(
                tgdrive::StorageError::AuthRequired,
                "session expired"
            );
        }
        return tgdrive::StorageResult<tgdrive::UploadResult>::ok(tgdrive::UploadResult{
            .id = tgdrive::RemoteFileId{"-1001", "7"},
            .documentId = "doc-7",
            .sizeBytes = req.sizeBytes,
            .uploadedAtEpochSec = 1700000001,
        });
    };

    tgdrive::storage::UploadManager manager(
        backend,
        [&](const tgdrive::UploadTask&, const tgdrive::UploadResult&) { ++uploaded; },
        [&](const tgdrive::UploadTask&, tgdrive::StorageError, const std::string&) { ++failed; },
        tgdrive::storage::UploadManagerConfig{
            .workerCount = 1,
            .maxQueueSize = 2,
            .maxRetries = 3,
            .baseBackoff = std::chrono::milliseconds(10),
            .maxBackoff = std::chrono::milliseconds(50),
        },
        {},
        [&](std::chrono::milliseconds d) { sleeps.push_back(d); }
    );

    EXPECT_TRUE(manager.enqueue(tgdrive::UploadTask{"f1", "/tmp/a", "transient.txt", 3, "abc"}));
    EXPECT_TRUE(manager.enqueue(tgdrive::UploadTask{"f2", "/tmp/b", "perm.txt", 3, "def"}));
    manager.waitForIdle();

    EXPECT_EQ(uploaded.load(), 1);
    EXPECT_EQ(failed.load(), 1);
    EXPECT_EQ(sleeps.size(), 2U);  // Only transient error retried twice
}

TEST(UploadManagerTest, skipsSoftDeletedTasks) {
    FakeStorageBackend backend;
    std::atomic<int> uploaded{0};

    tgdrive::storage::UploadManager manager(
        backend,
        [&](const tgdrive::UploadTask&, const tgdrive::UploadResult&) { ++uploaded; },
        [](const tgdrive::UploadTask&, tgdrive::StorageError, const std::string&) {},
        tgdrive::storage::UploadManagerConfig{.workerCount = 1},
        [](const tgdrive::UploadTask& t) { return t.fileId == "deleted"; }
    );

    EXPECT_TRUE(manager.enqueue(tgdrive::UploadTask{"deleted", "/tmp/x", "gone.txt", 1, "aaa"}));
    manager.waitForIdle();
    EXPECT_EQ(uploaded.load(), 0);
    EXPECT_TRUE(backend.uploads.empty());
}

TEST(VirtualFsWriteFlowTest, writesReadsLocallyDeduplicatesFlushAndCommitsUploadMetadata) {
    TempDir dir("vfs-write");
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 1700000000);
    tgdrive::metadata::SqliteDirectoryRepository dirs(db);
    tgdrive::metadata::SqliteFileRepository files(db);
    tgdrive::metadata::SqliteInodeManager inodes(db);
    tgdrive::storage::LocalStagingStore staging(dir.path());
    FakeStorageBackend backend;

    tgdrive::VirtualFsService* servicePtr = nullptr;
    tgdrive::storage::UploadManager uploader(
        backend,
        [&](const tgdrive::UploadTask& task, const tgdrive::UploadResult& res) {
            servicePtr->recordUploadConfirmed(
                task.fileId,
                res.id.chatId,
                res.id.messageId,
                task.sha256,
                res.sizeBytes
            );
        },
        [&](const tgdrive::UploadTask& task, tgdrive::StorageError, const std::string&) {
            servicePtr->recordUploadFailed(task.fileId);
        },
        tgdrive::storage::UploadManagerConfig{.workerCount = 1},
        [&](const tgdrive::UploadTask& task) { return servicePtr->isFileDeleted(task.fileId); }
    );

    tgdrive::VirtualFsService service(
        dirs,
        files,
        inodes,
        [&](const std::function<void()>& fn) { db.inTransaction(fn); },
        [] { return 1700000010ULL; },
        nullptr,
        &staging,
        &uploader
    );
    servicePtr = &service;

    ASSERT_TRUE(service.createFile("/report.txt").hasValue());
    const std::string body = "hello async telegram";
    const auto w = service.writeFile(
        "/report.txt",
        0,
        reinterpret_cast<const std::uint8_t*>(body.data()),
        body.size()
    );
    ASSERT_TRUE(w.hasValue());
    EXPECT_EQ(w.value(), body.size());

    // Local read works immediately before upload finishes
    const auto readBack = service.readFile("/report.txt", 0, 100);
    ASSERT_TRUE(readBack.hasValue());
    EXPECT_EQ(toString(readBack.value()), body);

    // Flush twice: second flush must NOT enqueue a duplicate upload
    ASSERT_TRUE(service.flushFile("/report.txt").hasValue());
    ASSERT_TRUE(service.flushFile("/report.txt").hasValue());
    uploader.waitForIdle();

    ASSERT_EQ(backend.uploads.size(), 1U);
    EXPECT_EQ(backend.uploads[0].filename, "report.txt");

    const auto record = files.findChild(tgdrive::metadata::kRootDirectoryId, "report.txt");
    ASSERT_TRUE(record.has_value());
    EXPECT_EQ(record->remoteStatus, tgdrive::kRemoteStatusUploaded);
    EXPECT_EQ(record->sizeBytes, body.size());
    EXPECT_EQ(record->telegramChatId, "-1001");
    EXPECT_EQ(record->telegramMessageId, "42");
    ASSERT_TRUE(record->sha256.has_value());
    EXPECT_EQ(record->sha256->size(), 64U);
}


TEST(UploadManagerTest, honorsRateLimitRetryAfterSeconds) {
    struct FloodBackend final : public tgdrive::IStorageBackend {
        int calls = 0;
        tgdrive::StorageResult<tgdrive::UploadResult> upload(const tgdrive::UploadRequest& req) override {
            if (++calls == 1) {
                return tgdrive::StorageResult<tgdrive::UploadResult>::fail(
                    tgdrive::StorageError::RateLimited, "flood wait", 15
                );
            }
            return tgdrive::StorageResult<tgdrive::UploadResult>::ok(tgdrive::UploadResult{
                .id = tgdrive::RemoteFileId{"-1", "2"},
                .documentId = "d2",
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
    } backend;

    std::vector<std::chrono::milliseconds> sleeps;
    std::mutex sleepMu;
    int uploaded = 0;
    tgdrive::storage::UploadManager mgr(
        backend,
        [&](const tgdrive::UploadTask&, const tgdrive::UploadResult&) { ++uploaded; },
        [](const tgdrive::UploadTask&, tgdrive::StorageError, const std::string&) {},
        tgdrive::storage::UploadManagerConfig{.workerCount = 1, .maxRetries = 2},
        {},
        [&](std::chrono::milliseconds d) {
            std::lock_guard<std::mutex> lock(sleepMu);
            sleeps.push_back(d);
        }
    );

    ASSERT_TRUE(mgr.enqueue(tgdrive::UploadTask{"f1", "/tmp/1", "1", 1, "sha"}));
    mgr.waitForIdle();
    EXPECT_EQ(uploaded, 1);
    ASSERT_EQ(sleeps.size(), 1U);
    EXPECT_GE(sleeps[0].count(), 15000);
}

}  // namespace
