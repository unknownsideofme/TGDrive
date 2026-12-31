#include "telegram_drive/metadata/inode_manager.hpp"

#include <stdexcept>

namespace tgdrive::metadata {

SqliteInodeManager::SqliteInodeManager(Database& db) : db_(db) {}

InodeId SqliteInodeManager::allocate() {
    auto stmt = db_.prepare(
        "UPDATE inode_sequence SET next_inode = next_inode + 1 WHERE id = 1 "
        "RETURNING next_inode - 1;"
    );
    if (!stmt.step()) {
        throw std::runtime_error("inode_sequence row missing; run migrateSchema first");
    }
    return InodeId{static_cast<std::uint64_t>(stmt.columnInt64(0))};
}

}  // namespace tgdrive::metadata
