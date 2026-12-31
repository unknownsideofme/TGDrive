cmake_minimum_required(VERSION 3.20)
project(telegram_drive LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic)

find_package(PkgConfig REQUIRED)
pkg_check_modules(FUSE3 REQUIRED IMPORTED_TARGET fuse3)

add_library(tgdrive_core
    core/src/application/read_only_fs.cpp
)
target_include_directories(tgdrive_core PUBLIC core/include)

add_library(tgdrive_fuse
    filesystem/src/fuse_adapter.cpp
)
target_include_directories(tgdrive_fuse PUBLIC filesystem/include)
target_link_libraries(tgdrive_fuse PUBLIC tgdrive_core PkgConfig::FUSE3)
target_compile_definitions(tgdrive_fuse PUBLIC FUSE_USE_VERSION=35 FUSE_DARWIN_ENABLE_EXTENSIONS=0)

add_executable(telegram_drive src/main.cpp)
target_link_libraries(telegram_drive PRIVATE tgdrive_fuse)

enable_testing()
find_package(GTest REQUIRED)

add_executable(tgdrive_unit_tests
    tests/unit/test_read_only_fs.cpp
    tests/unit/test_fuse_adapter.cpp
)
target_link_libraries(tgdrive_unit_tests PRIVATE tgdrive_fuse GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(tgdrive_unit_tests)
