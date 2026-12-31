#include <gtest/gtest.h>

#include <filesystem>
#include <sys/stat.h>
#include <string>

#include "telegram_drive/metadata/database.hpp"
#include "telegram_drive/metadata/directory_repository.hpp"
#include "telegram_drive/metadata/file_repository.hpp"
#include "telegram_drive/metadata/inode_manager.hpp"
#include "telegram_drive/metadata/schema.hpp"

namespace {

namespace fs = std::filesystem;

class TempDb {
public:
    TempDb()
        : path_(fs::temp_directory_path() /
                ("tgdrive-test-" + std::to_string(reinterpret_cast<std::uintptr_t>(this)) + ".db")) {
        fs::remove(path_);
    }
    ~TempDb() {
        fs::remove(path_);
        fs::remove(path_.string() + "-wal");
        fs::remove(path_.string() + "-shm");
    }

    [[nodiscard]] std::string path() const { return path_.string(); }

private:
    fs::path path_;
};

TEST(MetadataSchemaTest, migratesIdempotentlyAndSeedsRootInodeOne) {
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 1700000000);
    EXPECT_EQ(tgdrive::metadata::currentSchemaVersion(db), tgdrive::metadata::kLatestSchemaVersion);

    tgdrive::metadata::migrateSchema(db, 1700000001);
    EXPECT_EQ(tgdrive::metadata::currentSchemaVersion(db), tgdrive::metadata::kLatestSchemaVersion);

    tgdrive::metadata::SqliteDirectoryRepository dirs(db);
    const auto root = dirs.findById(tgdrive::metadata::kRootDirectoryId);
    ASSERT_TRUE(root.has_value());
    EXPECT_EQ(root->inode.value, 1U);
    EXPECT_FALSE(root->parentId.has_value());
    EXPECT_EQ(root->name, "/");
}

TEST(MetadataSchemaTest, enforcesForeignKeys) {
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 100);
    tgdrive::metadata::SqliteFileRepository files(db);

    EXPECT_THROW(
        files.insert(tgdrive::FileRecord{
            .id = "f1",
            .inode = tgdrive::InodeId{2},
            .parentId = "non-existent-parent",
            .name = "orphan.txt",
            .sizeBytes = 0,
            .remoteStatus = "LOCAL_ONLY",
            .createdAtEpochSec = 100,
            .modifiedAtEpochSec = 100,
        }),
        std::runtime_error
    );
}

TEST(InodeManagerTest, persistsMonotonicInodesAcrossReopen) {
    TempDb temp;
    tgdrive::InodeId first{};
    tgdrive::InodeId second{};

    {
        tgdrive::metadata::Database db(temp.path());
        tgdrive::metadata::migrateSchema(db, 100);
        tgdrive::metadata::SqliteInodeManager inodes(db);
        first = inodes.allocate();
        second = inodes.allocate();
    }

    struct stat st {};
    ASSERT_EQ(::stat(temp.path().c_str(), &st), 0);
    EXPECT_EQ(st.st_mode & 0777, 0600);
    EXPECT_EQ(first.value, 2U);
    EXPECT_EQ(second.value, 3U);

    tgdrive::metadata::Database reopened(temp.path());
    tgdrive::metadata::migrateSchema(reopened, 101);
    tgdrive::metadata::SqliteInodeManager inodes(reopened);
    EXPECT_EQ(inodes.allocate().value, 4U);
}

TEST(RepositoriesTest, softDeleteAllowsRecreatingSameNameWithNewIdAndInode) {
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 100);
    tgdrive::metadata::SqliteInodeManager inodes(db);
    tgdrive::metadata::SqliteFileRepository files(db);

    files.insert(tgdrive::FileRecord{
        .id = "f1",
        .inode = inodes.allocate(),
        .parentId = tgdrive::metadata::kRootDirectoryId,
        .name = "notes.txt",
        .sizeBytes = 0,
        .remoteStatus = "LOCAL_ONLY",
        .createdAtEpochSec = 100,
        .modifiedAtEpochSec = 100,
    });
    files.softDelete("f1", 105);
    EXPECT_FALSE(files.findChild(tgdrive::metadata::kRootDirectoryId, "notes.txt").has_value());

    const auto nextInode = inodes.allocate();
    files.insert(tgdrive::FileRecord{
        .id = "f2",
        .inode = nextInode,
        .parentId = tgdrive::metadata::kRootDirectoryId,
        .name = "notes.txt",
        .sizeBytes = 0,
        .remoteStatus = "LOCAL_ONLY",
        .createdAtEpochSec = 110,
        .modifiedAtEpochSec = 110,
    });

    const auto recreated = files.findChild(tgdrive::metadata::kRootDirectoryId, "notes.txt");
    ASSERT_TRUE(recreated.has_value());
    EXPECT_EQ(recreated->id, "f2");
    EXPECT_EQ(recreated->inode, nextInode);
}

TEST(RepositoriesTest, transactionRollsBackOnException) {
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 100);
    tgdrive::metadata::SqliteDirectoryRepository dirs(db);
    tgdrive::metadata::SqliteInodeManager inodes(db);

    EXPECT_THROW(
        db.inTransaction([&] {
            dirs.insert(tgdrive::DirectoryRecord{
                .id = "d1",
                .inode = inodes.allocate(),
                .parentId = std::string(tgdrive::metadata::kRootDirectoryId),
                .name = "WillRollback",
                .createdAtEpochSec = 100,
                .modifiedAtEpochSec = 100,
            });
            throw std::runtime_error("boom");
        }),
        std::runtime_error
    );

    EXPECT_FALSE(dirs.findChild(tgdrive::metadata::kRootDirectoryId, "WillRollback").has_value());
}


TEST(MetadataSchemaTest, migratesFromV4ToV5AndPersistsSymlinksAcrossReopen) {
    TempDb temp;
    {
        tgdrive::metadata::Database db(temp.path());
        db.exec(R"sql(
CREATE TABLE schema_version (version INTEGER PRIMARY KEY, applied_at INTEGER NOT NULL);
CREATE TABLE inode_sequence (id INTEGER PRIMARY KEY CHECK (id = 1), next_inode INTEGER NOT NULL);
INSERT INTO inode_sequence (id, next_inode) VALUES (1, 3);
CREATE TABLE directories (
    id TEXT PRIMARY KEY, inode INTEGER UNIQUE NOT NULL, parent_id TEXT REFERENCES directories(id),
    name TEXT NOT NULL, created_at INTEGER NOT NULL, modified_at INTEGER NOT NULL, deleted_at INTEGER,
    permissions INTEGER NOT NULL DEFAULT 493
);
INSERT INTO directories (id, inode, parent_id, name, created_at, modified_at) VALUES ('root', 1, NULL, '/', 100, 100);
CREATE TABLE files (
    id TEXT PRIMARY KEY, inode INTEGER UNIQUE NOT NULL, parent_id TEXT NOT NULL REFERENCES directories(id),
    name TEXT NOT NULL, size INTEGER NOT NULL DEFAULT 0, mime_type TEXT, sha256 TEXT,
    telegram_chat_id TEXT, telegram_message_id TEXT, remote_status TEXT NOT NULL DEFAULT 'LOCAL_ONLY',
    created_at INTEGER NOT NULL, modified_at INTEGER NOT NULL, deleted_at INTEGER,
    permissions INTEGER NOT NULL DEFAULT 420
);
INSERT INTO files (id, inode, parent_id, name, size, remote_status, created_at, modified_at)
VALUES ('f_old', 2, 'root', 'keep.txt', 7, 'LOCAL_ONLY', 100, 100);
CREATE TABLE cache_entries (
    file_id TEXT PRIMARY KEY, local_path TEXT NOT NULL, size INTEGER NOT NULL,
    last_accessed INTEGER NOT NULL, checksum TEXT, cache_status TEXT NOT NULL
);
CREATE TABLE operations (
    id TEXT PRIMARY KEY, operation_type TEXT NOT NULL, file_id TEXT NOT NULL,
    status TEXT NOT NULL, retry_count INTEGER NOT NULL DEFAULT 0, error_message TEXT,
    created_at INTEGER NOT NULL, updated_at INTEGER NOT NULL
);
INSERT INTO schema_version (version, applied_at) VALUES (4, 100);
)sql");

        tgdrive::metadata::migrateSchema(db, 200);
        EXPECT_EQ(tgdrive::metadata::currentSchemaVersion(db), tgdrive::metadata::kLatestSchemaVersion);

        tgdrive::metadata::SqliteFileRepository files(db);
        tgdrive::metadata::SqliteInodeManager inodes(db);
        const auto kept = files.findById("f_old");
        ASSERT_TRUE(kept.has_value());
        EXPECT_EQ(kept->name, "keep.txt");
        EXPECT_FALSE(kept->symlinkTarget.has_value());

        files.insert(tgdrive::FileRecord{
            .id = "lnk1",
            .inode = inodes.allocate(),
            .parentId = "root",
            .name = "tool",
            .sizeBytes = 10,
            .remoteStatus = tgdrive::kRemoteStatusLocalSymlink,
            .createdAtEpochSec = 200,
            .modifiedAtEpochSec = 200,
            .permissions = 0777U,
            .symlinkTarget = "../bin/run",
        });
    }

    tgdrive::metadata::Database reopened(temp.path());
    tgdrive::metadata::migrateSchema(reopened, 201);
    tgdrive::metadata::SqliteFileRepository files(reopened);
    const auto lnk = files.findChild("root", "tool");
    ASSERT_TRUE(lnk.has_value());
    ASSERT_TRUE(lnk->symlinkTarget.has_value());
    EXPECT_EQ(*lnk->symlinkTarget, "../bin/run");
    EXPECT_EQ(lnk->remoteStatus, tgdrive::kRemoteStatusLocalSymlink);
}

}  // namespace
