#include <gtest/gtest.h>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <vector>

#include "telegram_drive/application/read_only_fs.hpp"
#include "telegram_drive/fuse_adapter.hpp"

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
    EXPECT_EQ(tgdrive::FuseAdapter::toErrno(tgdrive::FsError::InvalidPath), -EINVAL);
    EXPECT_EQ(tgdrive::FuseAdapter::toErrno(tgdrive::FsError::PermissionDenied), -EACCES);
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

TEST(FuseAdapterTest, openRejectsWriteFlagsAndDirectories) {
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

TEST(FuseAdapterTest, makeOperationsRegistersReadOnlyCallbacksOnly) {
    const fuse_operations ops = tgdrive::FuseAdapter::makeOperations();
    EXPECT_NE(ops.getattr, nullptr);
    EXPECT_NE(ops.readdir, nullptr);
    EXPECT_NE(ops.open, nullptr);
    EXPECT_NE(ops.read, nullptr);
    EXPECT_NE(ops.statfs, nullptr);
    EXPECT_EQ(ops.write, nullptr);
    EXPECT_EQ(ops.create, nullptr);
    EXPECT_EQ(ops.mkdir, nullptr);
    EXPECT_EQ(ops.unlink, nullptr);
}

}  // namespace
