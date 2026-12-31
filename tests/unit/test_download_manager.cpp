#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include "telegram_drive/application/virtual_fs_service.hpp"
#include "telegram_drive/metadata/database.hpp"
#include "telegram_drive/metadata/directory_repository.hpp"
#include "telegram_drive/metadata/file_repository.hpp"
#include "telegram_drive/metadata/inode_manager.hpp"
#include "telegram_drive/metadata/schema.hpp"
#include "telegram_drive/storage/download_manager.hpp"
#include "telegram_drive/storage/sha256.hpp"
#include "telegram_drive/storage/staging_store.hpp"

namespace {

namespace fs = std::filesystem;

class TempDir {
public:
    explicit TempDir(const std::string& tag)
        : path_(fs::temp_directory_path() /
                ("tgdrive-dl-" + tag + "-" + std::to_string(getpid()) + "-" +
                 std::to_string(reinterpret_cast<std::uintptr_t>(this)))) {
        fs::remove_all(path_);
        fs::create_directories(path_);
    }
    ~TempDir() { fs::remove_all(path_); }
    [[nodiscard]] const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

class FakeDownloadBackend final : public tgdrive::IStorageBackend {
public:
    std::atomic<int> downloadCalls{0};
    std::string content = "hello lazy cloud download";
    std::chrono::milliseconds delay{0};
    std::optional<tgdrive::StorageError> failWith;

    tgdrive::StorageResult<tgdrive::UploadResult> upload(const tgdrive::UploadRequest&) override {
        return tgdrive::StorageResult<tgdrive::UploadResult>::fail(tgdrive::StorageError::InternalError);
    }

    tgdrive::StorageResult<tgdrive::DownloadResult> download(
        const tgdrive::DownloadRequest& req
    ) override {
        ++downloadCalls;
        if (delay.count() > 0) {
            std::this_thread::sleep_for(delay);
        }
        if (failWith.has_value()) {
            return tgdrive::StorageResult<tgdrive::DownloadResult>::fail(*failWith, "failed");
        }
        std::ofstream out(req.destinationPath, std::ios::binary);
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.close();
        return tgdrive::StorageResult<tgdrive::DownloadResult>::ok(tgdrive::DownloadResult{
            .destinationPath = req.destinationPath,
            .sizeBytes = content.size(),
        });
    }

    tgdrive::StorageResult<tgdrive::RemoteFileMetadata> getMetadata(
        const tgdrive::RemoteFileId&
    ) override {
        return tgdrive::StorageResult<tgdrive::RemoteFileMetadata>::fail(tgdrive::StorageError::NotFound);
    }

    tgdrive::StorageResult<bool> exists(const tgdrive::RemoteFileId&) override {
        return tgdrive::StorageResult<bool>::ok(true);
    }
};

std::string sha256Of(const TempDir& dir, const std::string& content) {
    const fs::path tmp = dir.path() / "hash_input.bin";
    std::ofstream out(tmp, std::ios::binary);
    out << content;
    out.close();
    const auto h = tgdrive::storage::computeFileSha256(tmp.string());
    fs::remove(tmp);
    return h.value();
}

TEST(DownloadManagerTest, deduplicatesConcurrentDownloadsAndSupportsPartialRead) {
    TempDir dir("dedup");
    tgdrive::storage::LocalStagingStore staging(dir.path() / "staging");
    FakeDownloadBackend backend;
    backend.delay = std::chrono::milliseconds(60);
    const std::string expectedSha = sha256Of(dir, backend.content);

    tgdrive::storage::DownloadManager downloader(backend, staging, dir.path() / "tmp");
    const tgdrive::DownloadTask task{
        .fileId = "file_1",
        .chatId = "-1001",
        .messageId = "10",
        .expectedSizeBytes = backend.content.size(),
        .expectedSha256 = expectedSha,
    };

    std::vector<tgdrive::Status> results;
    std::mutex rMutex;
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&] {
            const auto st = downloader.ensureAvailable(task);
            std::lock_guard<std::mutex> lock(rMutex);
            results.push_back(st);
        });
    }
    for (auto& t : threads) t.join();

    ASSERT_EQ(results.size(), 4U);
    for (const auto& st : results) {
        EXPECT_TRUE(st.hasValue());
    }
    EXPECT_EQ(backend.downloadCalls.load(), 1);

    const auto slice = staging.readAt("file_1", 6, 4);
    ASSERT_TRUE(slice.hasValue());
    EXPECT_EQ(std::string(slice.value().begin(), slice.value().end()), "lazy");
}

TEST(DownloadManagerTest, rejectsSizeAndChecksumMismatchesAndCleansTempFiles) {
    TempDir dir("integrity");
    const fs::path tmpDir = dir.path() / "tmp";
    tgdrive::storage::LocalStagingStore staging(dir.path() / "staging");
    FakeDownloadBackend backend;
    backend.content = "actual-data";
    tgdrive::storage::DownloadManager downloader(backend, staging, tmpDir);

    const auto badSize = downloader.ensureAvailable(tgdrive::DownloadTask{
        .fileId = "f_size",
        .chatId = "-1001",
        .messageId = "1",
        .expectedSizeBytes = 999,
        .expectedSha256 = std::nullopt,
    });
    ASSERT_FALSE(badSize.hasValue());
    EXPECT_EQ(badSize.error(), tgdrive::FsError::IoError);
    EXPECT_FALSE(staging.exists("f_size"));

    const auto badSha = downloader.ensureAvailable(tgdrive::DownloadTask{
        .fileId = "f_sha",
        .chatId = "-1001",
        .messageId = "2",
        .expectedSizeBytes = backend.content.size(),
        .expectedSha256 = std::string(64, '0'),
    });
    ASSERT_FALSE(badSha.hasValue());
    EXPECT_EQ(badSha.error(), tgdrive::FsError::IoError);
    EXPECT_FALSE(staging.exists("f_sha"));

    // No temp files left behind
    EXPECT_TRUE(fs::is_empty(tmpDir));
}

TEST(DownloadManagerTest, mapsMissingRemoteMessageAndCleansStaleTempFiles) {
    TempDir dir("missing");
    const fs::path tmpDir = dir.path() / "tmp";
    tgdrive::storage::LocalStagingStore staging(dir.path() / "staging");
    FakeDownloadBackend backend;
    backend.failWith = tgdrive::StorageError::NotFound;
    tgdrive::storage::DownloadManager downloader(backend, staging, tmpDir);

    // Plant an orphan temp download from a simulated crash
    fs::create_directories(tmpDir);
    std::ofstream(tmpDir / ".tgdrive-dl-orphan") << "partial";
    EXPECT_EQ(downloader.cleanupIncompleteDownloads(), 1U);
    EXPECT_TRUE(fs::is_empty(tmpDir));

    const auto st = downloader.ensureAvailable(tgdrive::DownloadTask{
        .fileId = "gone",
        .chatId = "-1001",
        .messageId = "404",
    });
    ASSERT_FALSE(st.hasValue());
    EXPECT_EQ(st.error(), tgdrive::FsError::NotFound);
    EXPECT_FALSE(staging.exists("gone"));
}

TEST(VirtualFsLazyReadTest, fetchesMissingUploadedFileOnDemandAndSkipsAppleDoubleUpload) {
    TempDir dir("vfs-lazy");
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 1700000000);
    tgdrive::metadata::SqliteDirectoryRepository dirs(db);
    tgdrive::metadata::SqliteFileRepository files(db);
    tgdrive::metadata::SqliteInodeManager inodes(db);
    tgdrive::storage::LocalStagingStore staging(dir.path() / "staging");
    FakeDownloadBackend backend;
    backend.content = "downloaded-on-demand";
    const std::string expectedSha = sha256Of(dir, backend.content);
    tgdrive::storage::DownloadManager downloader(backend, staging, dir.path() / "tmp");

    class CountingScheduler final : public tgdrive::IUploadScheduler {
    public:
        int count = 0;
        bool enqueue(tgdrive::UploadTask) override {
            ++count;
            return true;
        }
    } uploader;

    tgdrive::VirtualFsService service(
        dirs,
        files,
        inodes,
        [&](const std::function<void()>& fn) { db.inTransaction(fn); },
        [] { return 1700000050ULL; },
        nullptr,
        &staging,
        &uploader,
        &downloader
    );

    // Seed an uploaded record with NO local staging file
    files.insert(tgdrive::FileRecord{
        .id = "cloud_1",
        .inode = inodes.allocate(),
        .parentId = tgdrive::metadata::kRootDirectoryId,
        .name = "remote.txt",
        .sizeBytes = backend.content.size(),
        .remoteStatus = tgdrive::kRemoteStatusUploaded,
        .createdAtEpochSec = 100,
        .modifiedAtEpochSec = 100,
    });
    files.markUploaded("cloud_1", "-1001", "77", expectedSha, backend.content.size(), 100);

    // First read: cache miss -> downloads once
    const auto r1 = service.readFile("/remote.txt", 0, 100);
    ASSERT_TRUE(r1.hasValue());
    EXPECT_EQ(std::string(r1.value().begin(), r1.value().end()), backend.content);
    EXPECT_EQ(backend.downloadCalls.load(), 1);

    // Second read (offset): cache hit -> zero extra downloads
    const auto r2 = service.readFile("/remote.txt", 11, 2);
    ASSERT_TRUE(r2.hasValue());
    EXPECT_EQ(std::string(r2.value().begin(), r2.value().end()), "on");
    EXPECT_EQ(backend.downloadCalls.load(), 1);

    // AppleDouble sidecar must NOT be uploaded to Telegram
    ASSERT_TRUE(service.createFile("/._remote.txt").hasValue());
    const std::string sidecar = "appledouble";
    ASSERT_TRUE(service.writeFile(
        "/._remote.txt",
        0,
        reinterpret_cast<const std::uint8_t*>(sidecar.data()),
        sidecar.size()
    ).hasValue());
    ASSERT_TRUE(service.flushFile("/._remote.txt").hasValue());
    EXPECT_EQ(uploader.count, 0);
}

}  // namespace
