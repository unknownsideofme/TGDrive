cmake_minimum_required(VERSION 3.20)
project(telegram_drive LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TGDRIVE_BUILD_FUSE "Build macFUSE/FUSE3 filesystem adapter and binary" ON)

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(PkgConfig REQUIRED)
if(TGDRIVE_BUILD_FUSE)
    pkg_check_modules(FUSE3 REQUIRED IMPORTED_TARGET fuse3)
endif()
pkg_check_modules(SQLITE3 REQUIRED IMPORTED_TARGET sqlite3)
find_package(nlohmann_json REQUIRED)

add_library(tgdrive_core
    core/src/domain/path.cpp
    core/src/application/read_only_fs.cpp
    core/src/application/virtual_fs_service.cpp
    core/src/application/recovery_service.cpp
)
target_include_directories(tgdrive_core PUBLIC core/include)

add_library(tgdrive_metadata
    metadata/src/database.cpp
    metadata/src/schema.cpp
    metadata/src/inode_manager.cpp
    metadata/src/directory_repository.cpp
    metadata/src/file_repository.cpp
    metadata/src/cache_repository.cpp
    metadata/src/operation_repository.cpp
)
target_include_directories(tgdrive_metadata PUBLIC metadata/include)
target_link_libraries(tgdrive_metadata PUBLIC tgdrive_core PkgConfig::SQLITE3)

add_library(tgdrive_storage
    storage/src/sha256.cpp
    storage/src/staging_store.cpp
    storage/src/upload_manager.cpp
    storage/src/download_manager.cpp
    storage/src/cache_manager.cpp
)
target_include_directories(tgdrive_storage PUBLIC storage/include)
target_link_libraries(tgdrive_storage PUBLIC tgdrive_core)

if(NOT WIN32)
    add_library(tgdrive_ipc
        ipc/src/unix_socket_client.cpp
        ipc/src/loopback_tcp_client.cpp
        ipc/src/ipc_storage_backend.cpp
    )
    target_include_directories(tgdrive_ipc PUBLIC ipc/include)
    target_link_libraries(tgdrive_ipc PUBLIC tgdrive_core nlohmann_json::nlohmann_json)
endif()

if(TGDRIVE_BUILD_FUSE)
    add_library(tgdrive_fuse
        filesystem/src/fuse_adapter.cpp
    )
    target_include_directories(tgdrive_fuse PUBLIC filesystem/include)
    target_link_libraries(tgdrive_fuse PUBLIC tgdrive_core PkgConfig::FUSE3)
    target_compile_definitions(tgdrive_fuse PUBLIC FUSE_USE_VERSION=35 FUSE_DARWIN_ENABLE_EXTENSIONS=0)

    add_executable(telegram_drive src/main.cpp)
    target_link_libraries(telegram_drive PRIVATE tgdrive_fuse tgdrive_metadata tgdrive_storage tgdrive_ipc)
endif()

enable_testing()
find_package(GTest REQUIRED)

if(TGDRIVE_BUILD_FUSE)
    add_executable(tgdrive_unit_tests
        tests/unit/test_path.cpp
        tests/unit/test_read_only_fs.cpp
        tests/unit/test_metadata_repos.cpp
        tests/unit/test_virtual_fs_service.cpp
        tests/unit/test_fuse_adapter.cpp
        tests/unit/test_ipc_storage_backend.cpp
        tests/unit/test_staging_and_upload.cpp
        tests/unit/test_download_manager.cpp
        tests/unit/test_cache_engine.cpp
        tests/unit/test_recovery_and_ops.cpp
        tests/unit/test_edge_cases.cpp
    )
    target_link_libraries(
        tgdrive_unit_tests
        PRIVATE tgdrive_fuse tgdrive_metadata tgdrive_storage tgdrive_ipc GTest::gtest_main
    )
else()
    add_executable(tgdrive_unit_tests
        tests/unit/test_path.cpp
        tests/unit/test_read_only_fs.cpp
        tests/unit/test_metadata_repos.cpp
        tests/unit/test_virtual_fs_service.cpp
        tests/unit/test_staging_and_upload.cpp
        tests/unit/test_download_manager.cpp
        tests/unit/test_cache_engine.cpp
        tests/unit/test_recovery_and_ops.cpp
    )
    target_link_libraries(
        tgdrive_unit_tests
        PRIVATE tgdrive_metadata tgdrive_storage tgdrive_core GTest::gtest_main
    )
endif()

if(NOT WIN32)
    add_executable(tgdrive_ipc_smoke tests/integration/ipc_smoke.cpp)
    target_link_libraries(tgdrive_ipc_smoke PRIVATE tgdrive_ipc)
endif()

include(GoogleTest)
gtest_discover_tests(tgdrive_unit_tests)
