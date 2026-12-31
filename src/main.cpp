#include <ctime>

#include "telegram_drive/application/read_only_fs.hpp"
#include "telegram_drive/fuse_adapter.hpp"

int main(int argc, char* argv[]) {
    tgdrive::ReadOnlyFs fs;
    const auto now = static_cast<std::uint64_t>(std::time(nullptr));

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
    const fuse_operations ops = tgdrive::FuseAdapter::makeOperations();
    return fuse_main(argc, argv, &ops, &adapter);
}
