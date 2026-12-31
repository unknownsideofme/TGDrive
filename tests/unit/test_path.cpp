#include <gtest/gtest.h>

#include "telegram_drive/domain/path.hpp"

namespace {

TEST(PathTest, normalizesRootSlashesAndTrailingSlash) {
    EXPECT_EQ(tgdrive::normalizePath("/").value(), "/");
    EXPECT_EQ(tgdrive::normalizePath("///").value(), "/");
    EXPECT_EQ(tgdrive::normalizePath("/Docs//Sub/").value(), "/Docs/Sub");
}

TEST(PathTest, rejectsEmptyRelativeTraversalDotAndNullByte) {
    EXPECT_FALSE(tgdrive::normalizePath("").hasValue());
    EXPECT_FALSE(tgdrive::normalizePath("relative/path").hasValue());
    EXPECT_FALSE(tgdrive::normalizePath("/../etc").hasValue());
    EXPECT_FALSE(tgdrive::normalizePath("/Docs/.").hasValue());
    EXPECT_FALSE(tgdrive::normalizePath("/Docs/..").hasValue());
    EXPECT_FALSE(tgdrive::normalizePath(std::string_view("/a\0b", 4)).hasValue());
    EXPECT_FALSE(tgdrive::normalizePath("/" + std::string(256, 'a')).hasValue());
}

TEST(PathTest, splitsParentAndNameCorrectly) {
    const auto [p1, n1] = tgdrive::splitParentAndName("/README.txt");
    EXPECT_EQ(p1, "/");
    EXPECT_EQ(n1, "README.txt");

    const auto [p2, n2] = tgdrive::splitParentAndName("/Docs/Sub/notes.txt");
    EXPECT_EQ(p2, "/Docs/Sub");
    EXPECT_EQ(n2, "notes.txt");
}

}  // namespace
