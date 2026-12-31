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

}  // namespace
