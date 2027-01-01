#include <gtest/gtest.h>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <vector>

#include "telegram_drive/application/read_only_fs.hpp"
#include "telegram_drive/application/virtual_fs_service.hpp"
#include "telegram_drive/fuse_adapter.hpp"
#include "telegram_drive/metadata/database.hpp"
#include "telegram_drive/metadata/directory_repository.hpp"
#include "telegram_drive/metadata/file_repository.hpp"
#include "telegram_drive/metadata/inode_manager.hpp"
#include "telegram_drive/metadata/schema.hpp"

namespace {

struct CapturedEntry {
    std::string name;
    mode_t mode;
    ino_t inode;
};

int captureFiller(
    void* buf,
    const char* name,
    const struct stat* st,
    off_t /*off*/,
    enum fuse_fill_dir_flags /*flags*/
) {
    auto* entries = static_cast<std::vector<CapturedEntry>*>(buf);
    entries->push_back(CapturedEntry{
        name,
        st != nullptr ? st->st_mode : static_cast<mode_t>(0),
        st != nullptr ? st->st_ino : 0,
    });
    return 0;
}

TEST(FuseAdapterTest, mapsDomainErrorsToNegatedErrno) {
    EXPECT_EQ(tgdrive::FuseAdapter::toErrno(tgdrive::FsError::NotFound), -ENOENT);
    EXPECT_EQ(tgdrive::FuseAdapter::toErrno(tgdrive::FsError::NotADirectory), -ENOTDIR);
    EXPECT_EQ(tgdrive::FuseAdapter::toErrno(tgdrive::FsError::IsADirectory), -EISDIR);
    EXPECT_EQ(tgdrive::FuseAdapter::toErrno(tgdrive::FsError::AlreadyExists), -EEXIST);
    EXPECT_EQ(tgdrive::FuseAdapter::toErrno(tgdrive::FsError::DirectoryNotEmpty), -ENOTEMPTY);
    EXPECT_EQ(tgdrive::FuseAdapter::toErrno(tgdrive::FsError::InvalidPath), -EINVAL);
    EXPECT_EQ(tgdrive::FuseAdapter::toErrno(tgdrive::FsError::PermissionDenied), -EACCES);
    EXPECT_EQ(tgdrive::FuseAdapter::toErrno(tgdrive::FsError::IoError), -EIO);
    EXPECT_EQ(tgdrive::FuseAdapter::toErrno(tgdrive::FsError::Busy), -EAGAIN);
}

TEST(FuseAdapterTest, getattrPopulatesStatForFileAndDirectory) {
    tgdrive::ReadOnlyFs fs;
    fs.addFile("/Docs/a.txt", "abc", 1700000123);
    tgdrive::FuseAdapter adapter(fs);

    struct stat dirSt {};
    ASSERT_EQ(adapter.getattr("/Docs", &dirSt, nullptr), 0);
    EXPECT_TRUE(S_ISDIR(dirSt.st_mode));
    EXPECT_EQ(dirSt.st_nlink, 2U);

    struct stat fileSt {};
    ASSERT_EQ(adapter.getattr("/Docs/a.txt", &fileSt, nullptr), 0);
    EXPECT_TRUE(S_ISREG(fileSt.st_mode));
    EXPECT_EQ(fileSt.st_size, 3);
    EXPECT_EQ(fileSt.st_nlink, 1U);
    EXPECT_EQ(fileSt.st_mtime, 1700000123);

    EXPECT_EQ(adapter.getattr("/missing", &fileSt, nullptr), -ENOENT);
}

TEST(FuseAdapterTest, readdirEmitsDotDotDotAndChildren) {
    tgdrive::ReadOnlyFs fs;
    fs.addFile("/Docs/a.txt", "a");
    fs.addDirectory("/Docs/Sub");
    tgdrive::FuseAdapter adapter(fs);

    std::vector<CapturedEntry> entries;
    const int rc = adapter.readdir("/Docs", &entries, captureFiller, 0, nullptr, FUSE_READDIR_PLUS);
    ASSERT_EQ(rc, 0);
    ASSERT_EQ(entries.size(), 4U);
    EXPECT_EQ(entries[0].name, ".");
    EXPECT_EQ(entries[1].name, "..");
    EXPECT_EQ(entries[2].name, "a.txt");
    EXPECT_TRUE(S_ISREG(entries[2].mode));
    EXPECT_EQ(entries[3].name, "Sub");
    EXPECT_TRUE(S_ISDIR(entries[3].mode));
}

TEST(FuseAdapterTest, openRejectsWriteFlagsAndDirectoriesInReadOnlyMode) {
    tgdrive::ReadOnlyFs fs;
    fs.addFile("/a.txt", "data");
    fs.addDirectory("/dir");
    tgdrive::FuseAdapter adapter(fs);

    struct fuse_file_info rdonly {};
    rdonly.flags = O_RDONLY;
    EXPECT_EQ(adapter.open("/a.txt", &rdonly), 0);

    struct fuse_file_info wronly {};
    wronly.flags = O_WRONLY;
    EXPECT_EQ(adapter.open("/a.txt", &wronly), -EACCES);

    struct fuse_file_info rdwr {};
    rdwr.flags = O_RDWR;
    EXPECT_EQ(adapter.open("/a.txt", &rdwr), -EACCES);

    EXPECT_EQ(adapter.open("/dir", &rdonly), -EISDIR);
    EXPECT_EQ(adapter.open("/missing", &rdonly), -ENOENT);
}

TEST(FuseAdapterTest, readCopiesRequestedSliceAndRejectsNegativeOffset) {
    tgdrive::ReadOnlyFs fs;
    fs.addFile("/a.txt", "telegram-drive");
    tgdrive::FuseAdapter adapter(fs);

    char buffer[16] = {};
    const int bytes = adapter.read("/a.txt", buffer, 5, 9, nullptr);
    ASSERT_EQ(bytes, 5);
    EXPECT_EQ(std::string(buffer, static_cast<std::size_t>(bytes)), "drive");

    EXPECT_EQ(adapter.read("/a.txt", buffer, 4, -1, nullptr), -EINVAL);
    EXPECT_EQ(adapter.read("/missing", buffer, 4, 0, nullptr), -ENOENT);
}

TEST(FuseAdapterTest, makeOperationsSeparatesReadOnlyAndMutableCallbacks) {
    const fuse_operations roOps = tgdrive::FuseAdapter::makeOperations(false);
    EXPECT_NE(roOps.getattr, nullptr);
    EXPECT_NE(roOps.readdir, nullptr);
    EXPECT_NE(roOps.open, nullptr);
    EXPECT_NE(roOps.read, nullptr);
    EXPECT_NE(roOps.statfs, nullptr);
    EXPECT_EQ(roOps.mkdir, nullptr);
    EXPECT_EQ(roOps.create, nullptr);
    EXPECT_EQ(roOps.rename, nullptr);
    EXPECT_EQ(roOps.unlink, nullptr);
    EXPECT_EQ(roOps.rmdir, nullptr);
    EXPECT_EQ(roOps.write, nullptr);

    const fuse_operations rwOps = tgdrive::FuseAdapter::makeOperations(true);
    EXPECT_NE(rwOps.mkdir, nullptr);
    EXPECT_NE(rwOps.create, nullptr);
    EXPECT_NE(rwOps.rename, nullptr);
    EXPECT_NE(rwOps.unlink, nullptr);
    EXPECT_NE(rwOps.rmdir, nullptr);
    EXPECT_NE(rwOps.chmod, nullptr);
    EXPECT_NE(rwOps.chown, nullptr);
    EXPECT_NE(rwOps.utimens, nullptr);
    EXPECT_EQ(rwOps.write, nullptr);

    const fuse_operations writeOps = tgdrive::FuseAdapter::makeOperations(true, true);
    EXPECT_NE(writeOps.write, nullptr);
    EXPECT_NE(writeOps.truncate, nullptr);
    EXPECT_NE(writeOps.flush, nullptr);
    EXPECT_NE(writeOps.release, nullptr);
    EXPECT_NE(writeOps.fsync, nullptr);
    EXPECT_NE(writeOps.readlink, nullptr);
    EXPECT_NE(writeOps.symlink, nullptr);
}

TEST(FuseAdapterTest, mutableCallbacksForwardToMetadataFilesystem) {
    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 1700000000);
    tgdrive::metadata::SqliteDirectoryRepository dirs(db);
    tgdrive::metadata::SqliteFileRepository files(db);
    tgdrive::metadata::SqliteInodeManager inodes(db);
    tgdrive::VirtualFsService service(
        dirs,
        files,
        inodes,
        [&](const std::function<void()>& fn) { db.inTransaction(fn); }
    );
    tgdrive::FuseAdapter adapter(service, &service);

    struct statvfs vfs {};
    ASSERT_EQ(adapter.statfs("/", &vfs), 0);
    EXPECT_EQ(vfs.f_flag & ST_RDONLY, 0UL);
    EXPECT_GT(vfs.f_blocks, 0U);
    EXPECT_GT(vfs.f_bavail, 0U);
    EXPECT_GT(vfs.f_frsize, 0UL);

    ASSERT_EQ(adapter.mkdir("/Docs", 0755), 0);
    struct fuse_file_info fi {};
    ASSERT_EQ(adapter.create("/Docs/a.txt", 0644, &fi), 0);
    EXPECT_EQ(adapter.rename("/Docs/a.txt", "/Docs/b.txt", 1), -EINVAL);
    EXPECT_EQ(adapter.rename("/Docs/a.txt", "/Docs/b.txt", RENAME_EXCHANGE), -EINVAL);
    ASSERT_EQ(adapter.rename("/Docs/a.txt", "/Docs/b.txt", RENAME_NOREPLACE), 0);
    ASSERT_EQ(adapter.create("/Docs/c.txt", 0644, &fi), 0);
    EXPECT_EQ(adapter.rename("/Docs/c.txt", "/Docs/b.txt", RENAME_NOREPLACE), -EEXIST);
    ASSERT_EQ(adapter.unlink("/Docs/c.txt"), 0);
    ASSERT_EQ(adapter.chmod("/Docs/b.txt", 0600, nullptr), 0);
    ASSERT_EQ(adapter.chown("/Docs/b.txt", 501, 20, nullptr), 0);
    ASSERT_EQ(adapter.utimens("/Docs/b.txt", nullptr, nullptr), 0);
    EXPECT_EQ(adapter.chmod("/Docs/missing", 0600, nullptr), -ENOENT);
    EXPECT_EQ(adapter.rmdir("/Docs"), -ENOTEMPTY);

    // Symlink create, stat, readlink, open (-ELOOP), rename, unlink
    ASSERT_EQ(adapter.symlink("../target/bin", "/Docs/link"), 0);
    EXPECT_EQ(adapter.symlink("", "/Docs/bad"), -EINVAL);
    struct stat lnkSt {};
    ASSERT_EQ(adapter.getattr("/Docs/link", &lnkSt, nullptr), 0);
    EXPECT_TRUE(S_ISLNK(lnkSt.st_mode));
    EXPECT_EQ(lnkSt.st_size, static_cast<off_t>(std::strlen("../target/bin")));
    char targetBuf[64] = {};
    ASSERT_EQ(adapter.readlink("/Docs/link", targetBuf, sizeof(targetBuf)), 0);
    EXPECT_STREQ(targetBuf, "../target/bin");
    EXPECT_EQ(adapter.open("/Docs/link", &fi), -ELOOP);
    EXPECT_EQ(adapter.readlink("/Docs/b.txt", targetBuf, sizeof(targetBuf)), -EINVAL);
    ASSERT_EQ(adapter.rename("/Docs/link", "/Docs/link2", RENAME_NOREPLACE), 0);
    ASSERT_EQ(adapter.unlink("/Docs/link2"), 0);

    ASSERT_EQ(adapter.unlink("/Docs/b.txt"), 0);
    ASSERT_EQ(adapter.rmdir("/Docs"), 0);
}


TEST(FuseAdapterTest, symlinkReadlinkFsyncAndReadOnlyEdgeCases) {
    tgdrive::ReadOnlyFs roFs;
    roFs.addFile("/a.txt", "abc");
    roFs.addDirectory("/dir");
    tgdrive::FuseAdapter roAdapter(roFs);

    struct statvfs roVfs {};
    ASSERT_EQ(roAdapter.statfs("/", &roVfs), 0);
    EXPECT_NE(roVfs.f_flag & ST_RDONLY, 0UL);
    EXPECT_EQ(roVfs.f_blocks, 0U);
    EXPECT_EQ(roAdapter.symlink("/a.txt", "/lnk"), -EROFS);
    EXPECT_EQ(roAdapter.fsync("/a.txt", 0, nullptr), 0);

    tgdrive::metadata::Database db(":memory:");
    tgdrive::metadata::migrateSchema(db, 100);
    tgdrive::metadata::SqliteDirectoryRepository dirs(db);
    tgdrive::metadata::SqliteFileRepository files(db);
    tgdrive::metadata::SqliteInodeManager inodes(db);
    tgdrive::VirtualFsService service(
        dirs, files, inodes, [&](const std::function<void()>& fn) { db.inTransaction(fn); }
    );
    tgdrive::FuseAdapter rwAdapter(service, &service, &service, "/no/such/staging/dir");

    struct statvfs fallbackVfs {};
    ASSERT_EQ(rwAdapter.statfs("/", &fallbackVfs), 0);
    EXPECT_GT(fallbackVfs.f_blocks, 0U);
    EXPECT_EQ(fallbackVfs.f_bavail, fallbackVfs.f_blocks);

    ASSERT_EQ(rwAdapter.mkdir("/Docs", 0755), 0);
    EXPECT_EQ(rwAdapter.symlink("target", "/Missing/lnk"), -ENOENT);
    EXPECT_EQ(rwAdapter.symlink(std::string(1025, 'x').c_str(), "/Docs/huge"), -EINVAL);
    EXPECT_FALSE(service.createSymlink(std::string_view("a\0b", 3), "/Docs/nul").hasValue());
    ASSERT_EQ(rwAdapter.symlink("../bin/tool", "/Docs/lnk"), 0);
    EXPECT_EQ(rwAdapter.symlink("other", "/Docs/lnk"), -EEXIST);

    char emptyBuf[1] = {};
    EXPECT_EQ(rwAdapter.readlink("/Docs/lnk", emptyBuf, 0), -EINVAL);
    EXPECT_EQ(rwAdapter.readlink("/Docs/missing", emptyBuf, 1), -ENOENT);
    EXPECT_EQ(rwAdapter.readlink("/Docs", emptyBuf, sizeof(emptyBuf)), -EINVAL);

    char tiny[6] = {};
    EXPECT_EQ(rwAdapter.readlink("/Docs/lnk", tiny, sizeof(tiny)), -ENAMETOOLONG);
    char exact[12];
    std::memset(exact, 'x', sizeof(exact));
    ASSERT_EQ(rwAdapter.readlink("/Docs/lnk", exact, sizeof(exact)), 0);
    ASSERT_EQ(exact[sizeof(exact) - 1], '\0');
    EXPECT_STREQ(exact, "../bin/tool");

    EXPECT_EQ(service.readFile("/Docs/lnk", 0, 10).error(), tgdrive::FsError::InvalidPath);
    EXPECT_EQ(rwAdapter.chmod("/Docs/lnk", 0600, nullptr), 0);
    EXPECT_EQ(service.getAttributes("/Docs/lnk").value().permissions, 0777U);
    EXPECT_EQ(rwAdapter.flush("/Docs/lnk", nullptr), 0);
    EXPECT_EQ(rwAdapter.fsync("/Docs/lnk", 1, nullptr), 0);
}

}  // namespace
