#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "telegram_drive/application/read_only_fs.hpp"
#include "telegram_drive/application/recovery_service.hpp"
#include "telegram_drive/application/virtual_fs_service.hpp"
#include "telegram_drive/fuse_adapter.hpp"
#include "telegram_drive/ipc/ipc_storage_backend.hpp"
#include "telegram_drive/ipc/unix_socket_client.hpp"
#include "telegram_drive/metadata/database.hpp"
#include "telegram_drive/metadata/cache_repository.hpp"
#include "telegram_drive/metadata/directory_repository.hpp"
#include "telegram_drive/metadata/file_repository.hpp"
#include "telegram_drive/metadata/inode_manager.hpp"
#include "telegram_drive/metadata/operation_repository.hpp"
#include "telegram_drive/metadata/schema.hpp"
#include "telegram_drive/storage/cache_manager.hpp"
#include "telegram_drive/storage/download_manager.hpp"
#include "telegram_drive/storage/staging_store.hpp"
#include "telegram_drive/storage/upload_manager.hpp"

int main(int argc, char* argv[]) {
    std::string dbPath;
    std::string stagingDir;
    std::string socketPath;
    std::uint64_t maxCacheBytes = 512ULL * 1024ULL * 1024ULL;
    std::vector<char*> fuseArgv;
    fuseArgv.push_back(argv[0]);

    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        if ((arg == "--db" || arg == "--staging" || arg == "--socket" || arg == "--max-cache-bytes") && i + 1 >= argc) {
            std::cerr << "Error: " << arg << " requires a value\n";
            return 1;
        }
        if (arg == "--db") {
            dbPath = argv[++i];
            continue;
        }
        if (arg == "--staging") {
            stagingDir = argv[++i];
            continue;
        }
        if (arg == "--socket") {
            socketPath = argv[++i];
            continue;
        }
        if (arg == "--max-cache-bytes") {
            maxCacheBytes = std::stoull(argv[++i]);
            continue;
        }
        fuseArgv.push_back(argv[i]);
    }

    const auto now = static_cast<std::uint64_t>(std::time(nullptr));

    if (!dbPath.empty()) {
        try {
            if (stagingDir.empty()) {
                const auto dbParent = std::filesystem::path(dbPath).parent_path();
                stagingDir = (dbParent.empty() ? std::filesystem::path(".") : dbParent) / "staging";
            }

            tgdrive::metadata::Database db(dbPath);
            tgdrive::metadata::migrateSchema(db, now);
            tgdrive::metadata::SqliteDirectoryRepository dirs(db);
            tgdrive::metadata::SqliteFileRepository files(db);
            tgdrive::metadata::SqliteInodeManager inodes(db);

            if (socketPath.empty()) {
                tgdrive::VirtualFsService service(
                    dirs,
                    files,
                    inodes,
                    [&](const std::function<void()>& fn) { db.inTransaction(fn); }
                );
                tgdrive::FuseAdapter adapter(service, &service);
                const fuse_operations ops = tgdrive::FuseAdapter::makeOperations(true, false);
                return fuse_main(static_cast<int>(fuseArgv.size()), fuseArgv.data(), &ops, &adapter);
            }

            tgdrive::storage::LocalStagingStore staging(stagingDir);
            staging.cleanupStaleTempFiles();
            tgdrive::ipc::UnixSocketClient ipcClient(socketPath);
            tgdrive::ipc::IpcStorageBackend storageBackend(ipcClient);
            tgdrive::storage::DownloadManager downloader(
                storageBackend,
                staging,
                std::filesystem::path(stagingDir) / ".downloads"
            );
            downloader.cleanupIncompleteDownloads();

            tgdrive::VirtualFsService* servicePtr = nullptr;
            tgdrive::metadata::SqliteCacheRepository cacheRepo(db);
            tgdrive::metadata::SqliteOperationRepository opRepo(db);
            tgdrive::storage::CacheManager cacheManager(
                cacheRepo,
                staging,
                tgdrive::storage::CacheConfig{.maxCacheBytes = maxCacheBytes},
                [&](std::string_view fileId) {
                    return servicePtr != nullptr && servicePtr->isFileEvictable(fileId);
                }
            );
            tgdrive::storage::UploadManager uploader(
                storageBackend,
                [&](const tgdrive::UploadTask& task, const tgdrive::UploadResult& res) {
                    if (servicePtr != nullptr) {
                        servicePtr->recordUploadConfirmed(
                            task.fileId,
                            res.id.chatId,
                            res.id.messageId,
                            task.sha256,
                            res.sizeBytes
                        );
                        (void)servicePtr->feedPendingUploads(64);
                    }
                },
                [&](const tgdrive::UploadTask& task, tgdrive::StorageError, const std::string& msg) {
                    if (servicePtr != nullptr) {
                        servicePtr->recordUploadFailed(task.fileId, msg);
                        (void)servicePtr->feedPendingUploads(64);
                    }
                },
                tgdrive::storage::UploadManagerConfig{.workerCount = 4, .maxQueueSize = 4096},
                [&](const tgdrive::UploadTask& task) {
                    return servicePtr != nullptr && servicePtr->isFileDeleted(task.fileId);
                }
            );

            struct StopUploaderGuard {
                tgdrive::storage::UploadManager& mgr;
                ~StopUploaderGuard() { mgr.stop(); }
            };

            tgdrive::VirtualFsService service(
                dirs,
                files,
                inodes,
                [&](const std::function<void()>& fn) { db.inTransaction(fn); },
                nullptr,
                nullptr,
                &staging,
                &uploader,
                &downloader,
                &cacheManager,
                &opRepo
            );
            servicePtr = &service;
            StopUploaderGuard stopBeforeServiceDies{uploader};

            tgdrive::RecoveryService recovery(files, opRepo, cacheRepo, staging, uploader);
            const auto report = recovery.recoverAndCheck();
            if (report.reEnqueued > 0 || report.reconciledAlreadyUploaded > 0 ||
                report.prunedStaleCacheEntries > 0 || report.failedMissingLocal > 0 ||
                report.brokenUploadedRefs > 0) {
                std::cerr << "Recovery: re-enqueued=" << report.reEnqueued
                          << " reconciled=" << report.reconciledAlreadyUploaded
                          << " missing_local=" << report.failedMissingLocal
                          << " pruned_cache=" << report.prunedStaleCacheEntries
                          << " broken_refs=" << report.brokenUploadedRefs << "\n";
            }

            tgdrive::FuseAdapter adapter(service, &service, &service, stagingDir);
            const fuse_operations ops = tgdrive::FuseAdapter::makeOperations(true, true);
            const int rc = fuse_main(static_cast<int>(fuseArgv.size()), fuseArgv.data(), &ops, &adapter);
            uploader.waitForIdle();
            return rc;
        } catch (const std::exception& exc) {
            std::cerr << "Error initializing metadata database: " << exc.what() << "\n";
            return 1;
        }
    }

    tgdrive::ReadOnlyFs fs;
    fs.addFile(
        "/README.txt",
        "TelegramDrive Milestone 1: read-only virtual filesystem via macFUSE.\n",
        now
    );
    fs.addFile(
        "/Documents/Welcome.txt",
        "Virtual files are served from memory behind IReadOnlyFilesystem.\n",
        now
    );
    fs.addFile(
        "/Projects/TelegramDrive/notes.txt",
        "Next milestone: SQLite metadata & inode persistence.\n",
        now
    );
    fs.addDirectory("/Images", now);

    tgdrive::FuseAdapter adapter(fs);
    const fuse_operations ops = tgdrive::FuseAdapter::makeOperations(false, false);
    return fuse_main(static_cast<int>(fuseArgv.size()), fuseArgv.data(), &ops, &adapter);
}
