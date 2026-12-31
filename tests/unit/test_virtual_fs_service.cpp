#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <unistd.h>

#include "telegram_drive/application/virtual_fs_service.hpp"
#include "telegram_drive/metadata/database.hpp"
#include "telegram_drive/metadata/directory_repository.hpp"
#include "telegram_drive/metadata/file_repository.hpp"
#include "telegram_drive/metadata/inode_manager.hpp"
#include "telegram_drive/metadata/schema.hpp"

namespace {

namespace fs = std::filesystem;

struct TestEnv {
    explicit TestEnv(const std::string& dbPath = ":memory:")
        : db(dbPath),
          dirs(db),
          files(db),
          inodes(db),
          service(
              dirs,
              files,
              inodes,
              [this](const std::function<void()>& fn) { db.inTransaction(fn); },
              [this] { return now; }
          ) {
        tgdrive::metadata::migrateSchema(db, now);
    }

    std::uint64_t now = 1700000000;
    tgdrive::metadata::Database db;
    tgdrive::metadata::SqliteDirectoryRepository dirs;
    tgdrive::metadata::SqliteFileRepository files;
    tgdrive::metadata::SqliteInodeManager inodes;
    tgdrive::VirtualFsService service;
};

TEST(VirtualFsServiceTest, createsDirectoriesAndFilesAndListsThem) {
    TestEnv env;
    ASSERT_TRUE(env.service.createDirectory("/Docs").hasValue());
    ASSERT_TRUE(env.service.createFile("/Docs/notes.txt").hasValue());

    const auto rootEntries = env.service.readDirectory("/");
    ASSERT_TRUE(rootEntries.hasValue());
    ASSERT_EQ(rootEntries.value().size(), 1U);
    EXPECT_EQ(rootEntries.value()[0].name, "Docs");

    const auto docEntries = env.service.readDirectory("/Docs");
    ASSERT_TRUE(docEntries.hasValue());
    ASSERT_EQ(docEntries.value().size(), 1U);
    EXPECT_EQ(docEntries.value()[0].name, "notes.txt");

    const auto fileContent = env.service.readFile("/Docs/notes.txt", 0, 64);
    ASSERT_TRUE(fileContent.hasValue());
    EXPECT_TRUE(fileContent.value().empty());
}

TEST(VirtualFsServiceTest, rejectsDuplicateNamesAndMissingParents) {
    TestEnv env;
    ASSERT_TRUE(env.service.createDirectory("/Docs").hasValue());
    EXPECT_EQ(env.service.createDirectory("/Docs").error(), tgdrive::FsError::AlreadyExists);
    EXPECT_EQ(env.service.createFile("/Docs").error(), tgdrive::FsError::AlreadyExists);
    EXPECT_EQ(env.service.createFile("/NoParent/a.txt").error(), tgdrive::FsError::NotFound);
    EXPECT_EQ(env.service.createDirectory("/NoParent/Sub").error(), tgdrive::FsError::NotFound);
}

TEST(VirtualFsServiceTest, renameAndMovePreserveInodeIdentity) {
    TestEnv env;
    ASSERT_TRUE(env.service.createDirectory("/A").hasValue());
    ASSERT_TRUE(env.service.createDirectory("/B").hasValue());
    ASSERT_TRUE(env.service.createFile("/A/file.txt").hasValue());

    const auto origInode = env.service.getAttributes("/A/file.txt").value().inode;

    ASSERT_TRUE(env.service.rename("/A/file.txt", "/B/moved.txt").hasValue());
    EXPECT_EQ(env.service.getAttributes("/A/file.txt").error(), tgdrive::FsError::NotFound);

    const auto movedAttrs = env.service.getAttributes("/B/moved.txt");
    ASSERT_TRUE(movedAttrs.hasValue());
    EXPECT_EQ(movedAttrs.value().inode, origInode);
}

TEST(VirtualFsServiceTest, rejectsMovingDirectoryIntoItselfOrTypeMismatch) {
    TestEnv env;
    ASSERT_TRUE(env.service.createDirectory("/Parent").hasValue());
    ASSERT_TRUE(env.service.createDirectory("/Parent/Child").hasValue());
    ASSERT_TRUE(env.service.createFile("/file.txt").hasValue());

    EXPECT_EQ(
        env.service.rename("/Parent", "/Parent/Child/Inside").error(),
        tgdrive::FsError::InvalidPath
    );
    EXPECT_EQ(env.service.rename("/file.txt", "/Parent").error(), tgdrive::FsError::IsADirectory);
    EXPECT_EQ(env.service.rename("/Parent", "/file.txt").error(), tgdrive::FsError::NotADirectory);
}

TEST(VirtualFsServiceTest, removeFileAndDirectoryEnforceEmptyAndTypeRules) {
    TestEnv env;
    ASSERT_TRUE(env.service.createDirectory("/Docs").hasValue());
    ASSERT_TRUE(env.service.createFile("/Docs/a.txt").hasValue());

    EXPECT_EQ(env.service.removeDirectory("/Docs").error(), tgdrive::FsError::DirectoryNotEmpty);
    EXPECT_EQ(env.service.removeFile("/Docs").error(), tgdrive::FsError::IsADirectory);
    EXPECT_EQ(env.service.removeDirectory("/Docs/a.txt").error(), tgdrive::FsError::NotADirectory);
    EXPECT_EQ(env.service.removeDirectory("/").error(), tgdrive::FsError::PermissionDenied);

    ASSERT_TRUE(env.service.removeFile("/Docs/a.txt").hasValue());
    ASSERT_TRUE(env.service.removeDirectory("/Docs").hasValue());
    EXPECT_EQ(env.service.getAttributes("/Docs").error(), tgdrive::FsError::NotFound);
}

TEST(VirtualFsServiceTest, persistsHierarchyAndInodesAcrossRestart) {
    const fs::path dbPath =
        fs::temp_directory_path() / ("tgdrive-vfs-persist-" + std::to_string(getpid()) + ".db");
    fs::remove(dbPath);

    tgdrive::InodeId savedInode{};
    {
        TestEnv env(dbPath.string());
        ASSERT_TRUE(env.service.createDirectory("/Projects").hasValue());
        ASSERT_TRUE(env.service.createFile("/Projects/todo.txt").hasValue());
        savedInode = env.service.getAttributes("/Projects/todo.txt").value().inode;
    }

    {
        TestEnv reopened(dbPath.string());
        const auto attrs = reopened.service.getAttributes("/Projects/todo.txt");
        ASSERT_TRUE(attrs.hasValue());
        EXPECT_EQ(attrs.value().inode, savedInode);
    }

    fs::remove(dbPath);
}


TEST(VirtualFsServiceTest, renameTerminatesSafelyWhenDirectoryGraphHasCycle) {
    class CyclicDirRepo final : public tgdrive::IDirectoryRepository {
    public:
        std::optional<tgdrive::DirectoryRecord> findById(std::string_view id) const override {
            if (id == "root") {
                return tgdrive::DirectoryRecord{"root", tgdrive::InodeId{1}, std::nullopt, "/", 0, 0};
            }
            if (id == "x") {
                return tgdrive::DirectoryRecord{"x", tgdrive::InodeId{2}, std::string("root"), "x", 0, 0};
            }
            if (id == "b") {
                return tgdrive::DirectoryRecord{"b", tgdrive::InodeId{3}, std::string("c"), "b", 0, 0};
            }
            if (id == "c") {
                return tgdrive::DirectoryRecord{"c", tgdrive::InodeId{4}, std::string("b"), "c", 0, 0};
            }
            return std::nullopt;
        }
        std::optional<tgdrive::DirectoryRecord> findChild(
            std::string_view parentId,
            std::string_view name
        ) const override {
            if (parentId == "root" && name == "x") return findById("x");
            if (parentId == "root" && name == "b") return findById("b");
            return std::nullopt;
        }
        std::vector<tgdrive::DirectoryRecord> listChildren(std::string_view) const override {
            return {};
        }
        void insert(const tgdrive::DirectoryRecord&) override {}
        void move(std::string_view, std::string_view, std::string_view, std::uint64_t) override {}
        void softDelete(std::string_view, std::uint64_t) override {}
        void updatePermissions(std::string_view, std::uint32_t, std::uint64_t) override {}
        void updateModifiedTime(std::string_view, std::uint64_t) override {}
    };

    CyclicDirRepo dirs;
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 100);
    tgdrive::metadata::SqliteFileRepository files(db);
    tgdrive::metadata::SqliteInodeManager inodes(db);
    tgdrive::VirtualFsService service(dirs, files, inodes);

    const auto status = service.rename("/x", "/b/moved");
    ASSERT_TRUE(status.hasValue());
}

}  // namespace
