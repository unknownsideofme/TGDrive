#include <gtest/gtest.h>
#include <atomic>

#include <filesystem>
#include <string>
#include <unistd.h>
#include <vector>

#include "telegram_drive/application/recovery_service.hpp"
#include "telegram_drive/application/virtual_fs_service.hpp"
#include "telegram_drive/metadata/cache_repository.hpp"
#include "telegram_drive/metadata/database.hpp"
#include "telegram_drive/metadata/directory_repository.hpp"
#include "telegram_drive/metadata/file_repository.hpp"
#include "telegram_drive/metadata/inode_manager.hpp"
#include "telegram_drive/metadata/operation_repository.hpp"
#include "telegram_drive/metadata/schema.hpp"
#include "telegram_drive/storage/staging_store.hpp"
#include "telegram_drive/storage/upload_manager.hpp"

namespace {

namespace fs = std::filesystem;

class TempDir {
public:
    explicit TempDir(const std::string& tag)
        : path_(fs::temp_directory_path() /
                ("tgdrive-rec-" + tag + "-" + std::to_string(getpid()) + "-" +
                 std::to_string(reinterpret_cast<std::uintptr_t>(this)))) {
        fs::remove_all(path_);
        fs::create_directories(path_);
    }
    ~TempDir() { fs::remove_all(path_); }
    [[nodiscard]] const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

class RecordingScheduler final : public tgdrive::IUploadScheduler {
public:
    std::vector<tgdrive::UploadTask> tasks;

    bool enqueue(tgdrive::UploadTask task) override {
        tasks.push_back(std::move(task));
        return true;
    }
};

TEST(OperationsSchemaTest, migratesFromV2ToV3AndPersistsOperations) {
    tgdrive::metadata::Database db(":memory:");
    db.exec(R"sql(
        CREATE TABLE schema_version (version INTEGER PRIMARY KEY, applied_at INTEGER NOT NULL);
        INSERT INTO schema_version VALUES (1, 100);
        INSERT INTO schema_version VALUES (2, 150);
        CREATE TABLE inode_sequence (id INTEGER PRIMARY KEY CHECK (id = 1), next_inode INTEGER NOT NULL);
        INSERT INTO inode_sequence VALUES (1, 2);
        CREATE TABLE directories (
            id TEXT PRIMARY KEY, inode INTEGER UNIQUE NOT NULL, parent_id TEXT,
            name TEXT NOT NULL, created_at INTEGER NOT NULL, modified_at INTEGER NOT NULL, deleted_at INTEGER
        );
        INSERT INTO directories VALUES ('root', 1, NULL, '/', 100, 100, NULL);
        CREATE TABLE files (
            id TEXT PRIMARY KEY, inode INTEGER UNIQUE NOT NULL, parent_id TEXT NOT NULL,
            name TEXT NOT NULL, size INTEGER NOT NULL DEFAULT 0, mime_type TEXT, sha256 TEXT,
            telegram_chat_id TEXT, telegram_message_id TEXT, remote_status TEXT NOT NULL DEFAULT 'LOCAL_ONLY',
            created_at INTEGER NOT NULL, modified_at INTEGER NOT NULL, deleted_at INTEGER
        );
        CREATE TABLE cache_entries (
            file_id TEXT PRIMARY KEY, local_path TEXT NOT NULL, size INTEGER NOT NULL,
            last_accessed INTEGER NOT NULL, checksum TEXT, cache_status TEXT NOT NULL
        );
    )sql");

    tgdrive::metadata::migrateSchema(db, 200);
    EXPECT_EQ(tgdrive::metadata::currentSchemaVersion(db), tgdrive::metadata::kLatestSchemaVersion);

    tgdrive::metadata::SqliteOperationRepository ops(db);
    ops.insert(tgdrive::OperationRecord{
        .id = "op-1",
        .operationType = tgdrive::kOpTypeUpload,
        .fileId = "f-1",
        .status = tgdrive::kOpStatusPending,
        .retryCount = 0,
        .errorMessage = std::nullopt,
        .createdAtEpochSec = 200,
        .updatedAtEpochSec = 200,
    });
    ASSERT_EQ(ops.listIncomplete().size(), 1U);
    ops.markFileOperationsStatus("f-1", tgdrive::kOpStatusCompleted, std::nullopt, 210);
    EXPECT_TRUE(ops.listIncomplete().empty());
}

TEST(RecoveryServiceTest, reconcilesAllCrashStatesAndPrunesStaleCacheEntries) {
    TempDir dir("states");
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 100);
    tgdrive::metadata::SqliteFileRepository files(db);
    tgdrive::metadata::SqliteInodeManager inodes(db);
    tgdrive::metadata::SqliteCacheRepository cacheRepo(db);
    tgdrive::metadata::SqliteOperationRepository ops(db);
    tgdrive::storage::LocalStagingStore staging(dir.path());
    RecordingScheduler scheduler;

    auto seedFileRow = [&](const std::string& id, const std::string& name, const std::string& status) {
        files.insert(tgdrive::FileRecord{
            .id = id,
            .inode = inodes.allocate(),
            .parentId = tgdrive::metadata::kRootDirectoryId,
            .name = name,
            .sizeBytes = 0,
            .remoteStatus = status,
            .createdAtEpochSec = 100,
            .modifiedAtEpochSec = 100,
        });
    };

    // Case 1: valid staged file left PENDING -> must be re-enqueued
    seedFileRow("f_resume", "resume.txt", tgdrive::kRemoteStatusQueued);
    const std::string body = "recover-me";
    ASSERT_TRUE(staging.writeAt(
        "f_resume",
        0,
        reinterpret_cast<const std::uint8_t*>(body.data()),
        body.size()
    ).hasValue());
    ops.insert(tgdrive::OperationRecord{"op_resume", tgdrive::kOpTypeUpload, "f_resume", tgdrive::kOpStatusPending, 0, std::nullopt, 100, 100});

    // Case 2: already UPLOADED before crash -> mark COMPLETED without re-uploading
    seedFileRow("f_done", "done.txt", tgdrive::kRemoteStatusQueued);
    files.markUploaded("f_done", "-1001", "55", "abc", 10, 105);
    ops.insert(tgdrive::OperationRecord{"op_done", tgdrive::kOpTypeUpload, "f_done", tgdrive::kOpStatusInProgress, 0, std::nullopt, 100, 101});

    // Case 3: soft-deleted file -> mark FAILED, skip upload
    seedFileRow("f_del", "del.txt", tgdrive::kRemoteStatusQueued);
    files.softDelete("f_del", 102);
    ops.insert(tgdrive::OperationRecord{"op_del", tgdrive::kOpTypeUpload, "f_del", tgdrive::kOpStatusPending, 0, std::nullopt, 100, 102});

    // Case 4: missing local staged file -> mark op & file FAILED
    seedFileRow("f_miss", "miss.txt", tgdrive::kRemoteStatusQueued);
    ops.insert(tgdrive::OperationRecord{"op_miss", tgdrive::kOpTypeUpload, "f_miss", tgdrive::kOpStatusPending, 0, std::nullopt, 100, 103});

    // Stale cache entry pointing to non-existent staging file
    cacheRepo.upsert(tgdrive::CacheEntry{"f_ghost", "/tmp/gone", 100, 50, std::nullopt, tgdrive::kCacheStatusCached});

    tgdrive::RecoveryService recovery(files, ops, cacheRepo, staging, scheduler, [] { return 200ULL; });
    const auto report = recovery.recoverAndCheck();

    EXPECT_EQ(report.reEnqueued, 1U);
    EXPECT_EQ(report.reconciledAlreadyUploaded, 1U);
    EXPECT_EQ(report.skippedDeleted, 1U);
    EXPECT_EQ(report.failedMissingLocal, 1U);
    EXPECT_EQ(report.prunedStaleCacheEntries, 1U);

    ASSERT_EQ(scheduler.tasks.size(), 1U);
    EXPECT_EQ(scheduler.tasks[0].fileId, "f_resume");
    EXPECT_EQ(scheduler.tasks[0].filename, "resume.txt");
    EXPECT_EQ(scheduler.tasks[0].sizeBytes, body.size());
    EXPECT_EQ(scheduler.tasks[0].sha256.size(), 64U);

    EXPECT_EQ(ops.findLatestForFile("f_done")->status, tgdrive::kOpStatusCompleted);
    EXPECT_EQ(ops.findLatestForFile("f_del")->status, tgdrive::kOpStatusFailed);
    EXPECT_EQ(ops.findLatestForFile("f_miss")->status, tgdrive::kOpStatusFailed);
    EXPECT_EQ(files.findById("f_miss")->remoteStatus, tgdrive::kRemoteStatusFailed);
    EXPECT_FALSE(cacheRepo.findById("f_ghost").has_value());
}

TEST(VirtualFsOpsTest, flushConfirmAndFailUpdatePersistentOperations) {
    TempDir dir("vfs-ops");
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 100);
    tgdrive::metadata::SqliteDirectoryRepository dirs(db);
    tgdrive::metadata::SqliteFileRepository files(db);
    tgdrive::metadata::SqliteInodeManager inodes(db);
    tgdrive::metadata::SqliteOperationRepository ops(db);
    tgdrive::storage::LocalStagingStore staging(dir.path());
    RecordingScheduler scheduler;

    tgdrive::VirtualFsService service(
        dirs,
        files,
        inodes,
        [&](const std::function<void()>& fn) { db.inTransaction(fn); },
        [] { return 300ULL; },
        nullptr,
        &staging,
        &scheduler,
        nullptr,
        nullptr,
        &ops
    );

    ASSERT_TRUE(service.createFile("/doc.txt").hasValue());
    const std::string data = "persistent-op";
    ASSERT_TRUE(service.writeFile(
        "/doc.txt",
        0,
        reinterpret_cast<const std::uint8_t*>(data.data()),
        data.size()
    ).hasValue());
    ASSERT_TRUE(service.flushFile("/doc.txt").hasValue());

    const auto fileId = files.findChild(tgdrive::metadata::kRootDirectoryId, "doc.txt")->id;
    ASSERT_EQ(ops.listIncomplete().size(), 1U);
    EXPECT_EQ(ops.findLatestForFile(fileId)->status, tgdrive::kOpStatusPending);

    service.recordUploadConfirmed(fileId, "-1001", "9", scheduler.tasks[0].sha256, data.size());
    EXPECT_TRUE(ops.listIncomplete().empty());
    EXPECT_EQ(ops.findLatestForFile(fileId)->status, tgdrive::kOpStatusCompleted);

    // Second write fails -> operation recorded FAILED with error message
    const std::string data2 = "v2-fails";
    ASSERT_TRUE(service.writeFile(
        "/doc.txt",
        0,
        reinterpret_cast<const std::uint8_t*>(data2.data()),
        data2.size()
    ).hasValue());
    ASSERT_TRUE(service.flushFile("/doc.txt").hasValue());
    service.recordUploadFailed(fileId, "auth expired");
    const auto latest = ops.findLatestForFile(fileId);
    ASSERT_TRUE(latest.has_value());
    EXPECT_EQ(latest->status, tgdrive::kOpStatusFailed);
    EXPECT_EQ(latest->errorMessage, "auth expired");
}


TEST(VirtualFsOpsTest, feederDrainsOverflowQueuedFilesBeyondMaxQueueSize) {
    TempDir dir("feeder");
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 100);
    tgdrive::metadata::SqliteDirectoryRepository dirs(db);
    tgdrive::metadata::SqliteFileRepository files(db);
    tgdrive::metadata::SqliteInodeManager inodes(db);
    tgdrive::metadata::SqliteOperationRepository ops(db);
    tgdrive::storage::LocalStagingStore staging(dir.path());

    struct CountingBackend final : public tgdrive::IStorageBackend {
        std::atomic<int> uploads{0};
        tgdrive::StorageResult<tgdrive::UploadResult> upload(const tgdrive::UploadRequest& req) override {
            const int n = ++uploads;
            return tgdrive::StorageResult<tgdrive::UploadResult>::ok(tgdrive::UploadResult{
                .id = tgdrive::RemoteFileId{"-1", std::to_string(n)},
                .documentId = "d" + std::to_string(n),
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

    tgdrive::VirtualFsService* svcPtr = nullptr;
    tgdrive::storage::UploadManager uploader(
        backend,
        [&](const tgdrive::UploadTask& task, const tgdrive::UploadResult& res) {
            svcPtr->recordUploadConfirmed(task.fileId, res.id.chatId, res.id.messageId, task.sha256, res.sizeBytes);
            (void)svcPtr->feedPendingUploads(4);
        },
        [&](const tgdrive::UploadTask& task, tgdrive::StorageError, const std::string& msg) {
            svcPtr->recordUploadFailed(task.fileId, msg);
            (void)svcPtr->feedPendingUploads(4);
        },
        tgdrive::storage::UploadManagerConfig{.workerCount = 1, .maxQueueSize = 1}
    );

    tgdrive::VirtualFsService service(
        dirs, files, inodes,
        [&](const std::function<void()>& fn) { db.inTransaction(fn); },
        [] { return 100ULL; },
        nullptr,
        &staging,
        &uploader,
        nullptr,
        nullptr,
        &ops
    );
    svcPtr = &service;

    // Flush 5 files with maxQueueSize=1 — none may fail with Busy or stay LOCAL_ONLY.
    for (int i = 0; i < 5; ++i) {
        const std::string path = "/f" + std::to_string(i) + ".txt";
        ASSERT_TRUE(service.createFile(path).hasValue());
        ASSERT_TRUE(service.writeFile(path, 0, reinterpret_cast<const std::uint8_t*>("hi"), 2).hasValue());
        ASSERT_TRUE(service.flushFile(path).hasValue());
    }

    // Drain any queued overflow until all 5 are confirmed UPLOADED.
    for (int spin = 0; spin < 20; ++spin) {
        uploader.waitForIdle();
        if (service.feedPendingUploads(10) == 0) {
            break;
        }
    }
    uploader.waitForIdle();

    EXPECT_EQ(backend.uploads.load(), 5);
    for (int i = 0; i < 5; ++i) {
        const auto rec = files.findChild("root", "f" + std::to_string(i) + ".txt");
        ASSERT_TRUE(rec.has_value());
        EXPECT_EQ(rec->remoteStatus, tgdrive::kRemoteStatusUploaded);
    }
    EXPECT_TRUE(ops.listIncomplete().empty());
}

}  // namespace
