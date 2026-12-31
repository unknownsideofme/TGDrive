#include <ctime>
#include <iostream>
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

int main(int argc, char* argv[]) {
    std::string dbPath;
    std::vector<char*> fuseArgv;
    fuseArgv.push_back(argv[0]);

    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        if (arg == "--db" && i + 1 < argc) {
            dbPath = argv[++i];
            continue;
        }
        if (arg == "--db") {
            std::cerr << "Error: --db requires a file path\n";
            return 1;
        }
        fuseArgv.push_back(argv[i]);
    }

    const auto now = static_cast<std::uint64_t>(std::time(nullptr));

    if (!dbPath.empty()) {
        try {
            tgdrive::metadata::Database db(dbPath);
            tgdrive::metadata::migrateSchema(db, now);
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
            const fuse_operations ops = tgdrive::FuseAdapter::makeOperations(true);
            return fuse_main(static_cast<int>(fuseArgv.size()), fuseArgv.data(), &ops, &adapter);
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
    const fuse_operations ops = tgdrive::FuseAdapter::makeOperations(false);
    return fuse_main(static_cast<int>(fuseArgv.size()), fuseArgv.data(), &ops, &adapter);
}
