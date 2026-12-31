#include <gtest/gtest.h>

#include <string>

#include "telegram_drive/application/read_only_fs.hpp"

namespace {

std::string toString(const tgdrive::ByteBuffer& bytes) {
    return std::string(bytes.begin(), bytes.end());
}

TEST(ReadOnlyFsTest, rootExistsAsDirectoryWithStableInode) {
    tgdrive::ReadOnlyFs fs;

    const auto attrs = fs.getAttributes("/");
    ASSERT_TRUE(attrs.hasValue());
    EXPECT_EQ(attrs.value().type, tgdrive::NodeType::Directory);
    EXPECT_EQ(attrs.value().inode.value, 1U);
    EXPECT_EQ(fs.getAttributes("/").value().inode, attrs.value().inode);
}

TEST(ReadOnlyFsTest, missingPathReturnsNotFound) {
    tgdrive::ReadOnlyFs fs;

    const auto attrs = fs.getAttributes("/does-not-exist.txt");
    ASSERT_FALSE(attrs.hasValue());
    EXPECT_EQ(attrs.error(), tgdrive::FsError::NotFound);
}

TEST(ReadOnlyFsTest, rejectsPathTraversalAndRelativePaths) {
    tgdrive::ReadOnlyFs fs;

    const auto traversal = fs.getAttributes("/../etc/passwd");
    ASSERT_FALSE(traversal.hasValue());
    EXPECT_EQ(traversal.error(), tgdrive::FsError::InvalidPath);

    const auto relative = fs.getAttributes("Documents/notes.txt");
    ASSERT_FALSE(relative.hasValue());
    EXPECT_EQ(relative.error(), tgdrive::FsError::InvalidPath);
}

TEST(ReadOnlyFsTest, addingNestedFileCreatesParentDirectoriesAndPreservesInodes) {
    tgdrive::ReadOnlyFs fs;
    fs.addFile("/Documents/notes.txt", "hello telegram", 1700000000);

    const auto dirAttrs = fs.getAttributes("/Documents");
    ASSERT_TRUE(dirAttrs.hasValue());
    EXPECT_EQ(dirAttrs.value().type, tgdrive::NodeType::Directory);

    const auto fileAttrs = fs.getAttributes("/Documents/notes.txt");
    ASSERT_TRUE(fileAttrs.hasValue());
    EXPECT_EQ(fileAttrs.value().type, tgdrive::NodeType::File);
    EXPECT_EQ(fileAttrs.value().sizeBytes, 14U);
    EXPECT_EQ(fileAttrs.value().modifiedAtEpochSec, 1700000000U);
    EXPECT_NE(fileAttrs.value().inode, dirAttrs.value().inode);

    const auto rootEntries = fs.readDirectory("/");
    ASSERT_TRUE(rootEntries.hasValue());
    ASSERT_EQ(rootEntries.value().size(), 1U);
    EXPECT_EQ(rootEntries.value()[0].name, "Documents");

    const auto docEntries = fs.readDirectory("/Documents");
    ASSERT_TRUE(docEntries.hasValue());
    ASSERT_EQ(docEntries.value().size(), 1U);
    EXPECT_EQ(docEntries.value()[0].name, "notes.txt");
}

TEST(ReadOnlyFsTest, trailingSlashResolvesDirectory) {
    tgdrive::ReadOnlyFs fs;
    fs.addDirectory("/Projects");

    const auto attrs = fs.getAttributes("/Projects/");
    ASSERT_TRUE(attrs.hasValue());
    EXPECT_EQ(attrs.value().type, tgdrive::NodeType::Directory);
}

TEST(ReadOnlyFsTest, readDirectoryOnFileReturnsNotADirectory) {
    tgdrive::ReadOnlyFs fs;
    fs.addFile("/readme.txt", "hi");

    const auto result = fs.readDirectory("/readme.txt");
    ASSERT_FALSE(result.hasValue());
    EXPECT_EQ(result.error(), tgdrive::FsError::NotADirectory);
}

TEST(ReadOnlyFsTest, readFileSupportsFullPartialAndPastEofOffsets) {
    tgdrive::ReadOnlyFs fs;
    fs.addFile("/hello.txt", "0123456789");

    const auto full = fs.readFile("/hello.txt", 0, 100);
    ASSERT_TRUE(full.hasValue());
    EXPECT_EQ(toString(full.value()), "0123456789");

    const auto slice = fs.readFile("/hello.txt", 3, 4);
    ASSERT_TRUE(slice.hasValue());
    EXPECT_EQ(toString(slice.value()), "3456");

    const auto eof = fs.readFile("/hello.txt", 10, 5);
    ASSERT_TRUE(eof.hasValue());
    EXPECT_TRUE(eof.value().empty());

    const auto beyond = fs.readFile("/hello.txt", 50, 5);
    ASSERT_TRUE(beyond.hasValue());
    EXPECT_TRUE(beyond.value().empty());
}

TEST(ReadOnlyFsTest, readFileOnDirectoryReturnsIsADirectory) {
    tgdrive::ReadOnlyFs fs;
    fs.addDirectory("/Images");

    const auto result = fs.readFile("/Images", 0, 10);
    ASSERT_FALSE(result.hasValue());
    EXPECT_EQ(result.error(), tgdrive::FsError::IsADirectory);
}

}  // namespace
