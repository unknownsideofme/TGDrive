#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

#include "telegram_drive/metadata/cache_repository.hpp"
#include "telegram_drive/metadata/database.hpp"
#include "telegram_drive/metadata/directory_repository.hpp"
#include "telegram_drive/metadata/file_repository.hpp"
#include "telegram_drive/metadata/schema.hpp"
#include "telegram_drive/storage/cache_manager.hpp"
#include "telegram_drive/storage/staging_store.hpp"

namespace {

namespace fs = std::filesystem;

class TempDir {
public:
    explicit TempDir(const std::string& tag)
        : path_(fs::temp_directory_path() /
                ("tgdrive-cache-" + tag + "-" + std::to_string(getpid()) + "-" +
                 std::to_string(reinterpret_cast<std::uintptr_t>(this)))) {
        fs::remove_all(path_);
        fs::create_directories(path_);
    }
    ~TempDir() { fs::remove_all(path_); }
    [[nodiscard]] const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

void seedFile(tgdrive::storage::LocalStagingStore& staging, const std::string& id, const std::string& data) {
    ASSERT_TRUE(staging.writeAt(
        id,
        0,
        reinterpret_cast<const std::uint8_t*>(data.data()),
        data.size()
    ).hasValue());
}

TEST(CacheSchemaTest, migratesFromV1ToV2PreservingExistingRows) {
    tgdrive::metadata::Database db(":memory:");
    db.exec(R"sql(
        CREATE TABLE schema_version (version INTEGER PRIMARY KEY, applied_at INTEGER NOT NULL);
        INSERT INTO schema_version VALUES (1, 100);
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
    )sql");

    tgdrive::metadata::migrateSchema(db, 200);
    EXPECT_EQ(tgdrive::metadata::currentSchemaVersion(db), tgdrive::metadata::kLatestSchemaVersion);

    tgdrive::metadata::SqliteDirectoryRepository dirs(db);
    EXPECT_TRUE(dirs.findById("root").has_value());

    tgdrive::metadata::SqliteCacheRepository cacheRepo(db);
    cacheRepo.upsert(tgdrive::CacheEntry{
        .fileId = "f1",
        .localPath = "/tmp/f1",
        .sizeBytes = 10,
        .lastAccessedEpochSec = 200,
        .checksum = std::nullopt,
        .status = tgdrive::kCacheStatusCached,
    });
    ASSERT_TRUE(cacheRepo.findById("f1").has_value());
    EXPECT_EQ(cacheRepo.totalCachedBytes(), 10U);
}

TEST(CacheManagerTest, evictsLruAndSkipsPinnedOrUnuploadedEntries) {
    TempDir dir("lru");
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 100);
    tgdrive::metadata::SqliteCacheRepository repo(db);
    tgdrive::storage::LocalStagingStore staging(dir.path());

    std::uint64_t now = 10;
    tgdrive::storage::CacheManager cache(
        repo,
        staging,
        tgdrive::storage::CacheConfig{.maxCacheBytes = 20},
        [](std::string_view id) { return id != "unuploaded"; },
        [&] { return now; }
    );

    seedFile(staging, "unuploaded", "1234567890");
    cache.recordEntry("unuploaded", 10, std::nullopt, tgdrive::kCacheStatusCached);
    now = 20;
    seedFile(staging, "f1", "aaaaaaaaaa");
    cache.recordEntry("f1", 10, std::nullopt, tgdrive::kCacheStatusCached);
    now = 30;
    seedFile(staging, "f2", "bbbbbbbbbb");
    cache.recordEntry("f2", 10, std::nullopt, tgdrive::kCacheStatusCached);

    // Touch f1 so f2 becomes LRU
    now = 40;
    cache.recordHit("f1");

    // Pin both f1 and f2 -> neither pinned entries nor "unuploaded" can be evicted
    {
        tgdrive::CachePinGuard pin1(&cache, "f1");
        tgdrive::CachePinGuard pin2(&cache, "f2");
        EXPECT_EQ(cache.evictIfNeeded(0), 0U);
        EXPECT_TRUE(staging.exists("f1"));
        EXPECT_TRUE(staging.exists("f2"));
        EXPECT_TRUE(staging.exists("unuploaded"));
    }

    // Now unpinned -> evicts f2 (LRU, t=30), keeps f1 (MRU, t=40) and "unuploaded"
    EXPECT_EQ(cache.evictIfNeeded(0), 10U);
    EXPECT_FALSE(staging.exists("f2"));
    EXPECT_TRUE(staging.exists("unuploaded"));
    EXPECT_TRUE(staging.exists("f1"));

    cache.recordMiss();
    const auto st = cache.stats();
    EXPECT_EQ(st.hits, 1U);
    EXPECT_EQ(st.misses, 1U);
    EXPECT_EQ(st.evictions, 1U);
    EXPECT_EQ(st.usedBytes, 20U);
}

TEST(CacheManagerTest, verifyEntryInvalidatesCorruptOrTruncatedFile) {
    TempDir dir("verify");
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 100);
    tgdrive::metadata::SqliteCacheRepository repo(db);
    tgdrive::storage::LocalStagingStore staging(dir.path());
    tgdrive::storage::CacheManager cache(repo, staging);

    seedFile(staging, "f1", "hello");
    const std::string goodHash = staging.computeSha256("f1").value();
    cache.recordEntry("f1", 5, goodHash, tgdrive::kCacheStatusCached);
    EXPECT_TRUE(cache.verifyEntry("f1"));

    // Corrupt file on disk without changing metadata
    std::ofstream(staging.pathFor("f1"), std::ios::binary) << "HELLO";
    EXPECT_FALSE(cache.verifyEntry("f1"));
    EXPECT_FALSE(staging.exists("f1"));
    EXPECT_FALSE(repo.findById("f1").has_value());
}

}  // namespace
