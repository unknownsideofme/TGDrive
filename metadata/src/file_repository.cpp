#include "telegram_drive/metadata/file_repository.hpp"

namespace tgdrive::metadata {

namespace {

FileRecord readFileRow(const Statement& stmt) {
    return FileRecord{
        .id = stmt.columnText(0),
        .inode = InodeId{static_cast<std::uint64_t>(stmt.columnInt64(1))},
        .parentId = stmt.columnText(2),
        .name = stmt.columnText(3),
        .sizeBytes = static_cast<std::uint64_t>(stmt.columnInt64(4)),
        .remoteStatus = stmt.columnText(5),
        .createdAtEpochSec = static_cast<std::uint64_t>(stmt.columnInt64(6)),
        .modifiedAtEpochSec = static_cast<std::uint64_t>(stmt.columnInt64(7)),
    };
}

}  // namespace

SqliteFileRepository::SqliteFileRepository(Database& db) : db_(db) {}

std::optional<FileRecord> SqliteFileRepository::findChild(
    std::string_view parentId,
    std::string_view name
) const {
    auto stmt = db_.prepare(
        "SELECT id, inode, parent_id, name, size, remote_status, created_at, modified_at "
        "FROM files WHERE parent_id = ?1 AND name = ?2 AND deleted_at IS NULL;"
    );
    stmt.bindText(1, parentId);
    stmt.bindText(2, name);
    if (!stmt.step()) {
        return std::nullopt;
    }
    return readFileRow(stmt);
}

std::vector<FileRecord> SqliteFileRepository::listChildren(std::string_view parentId) const {
    auto stmt = db_.prepare(
        "SELECT id, inode, parent_id, name, size, remote_status, created_at, modified_at "
        "FROM files WHERE parent_id = ?1 AND deleted_at IS NULL ORDER BY name ASC;"
    );
    stmt.bindText(1, parentId);

    std::vector<FileRecord> results;
    while (stmt.step()) {
        results.push_back(readFileRow(stmt));
    }
    return results;
}

void SqliteFileRepository::insert(const FileRecord& record) {
    auto stmt = db_.prepare(
        "INSERT INTO files (id, inode, parent_id, name, size, remote_status, created_at, modified_at) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8);"
    );
    stmt.bindText(1, record.id);
    stmt.bindInt64(2, static_cast<std::int64_t>(record.inode.value));
    stmt.bindText(3, record.parentId);
    stmt.bindText(4, record.name);
    stmt.bindInt64(5, static_cast<std::int64_t>(record.sizeBytes));
    stmt.bindText(6, record.remoteStatus);
    stmt.bindInt64(7, static_cast<std::int64_t>(record.createdAtEpochSec));
    stmt.bindInt64(8, static_cast<std::int64_t>(record.modifiedAtEpochSec));
    stmt.execute();
}

void SqliteFileRepository::move(
    std::string_view id,
    std::string_view newParentId,
    std::string_view newName,
    std::uint64_t modifiedAtEpochSec
) {
    auto stmt = db_.prepare(
        "UPDATE files SET parent_id = ?1, name = ?2, modified_at = ?3 "
        "WHERE id = ?4 AND deleted_at IS NULL;"
    );
    stmt.bindText(1, newParentId);
    stmt.bindText(2, newName);
    stmt.bindInt64(3, static_cast<std::int64_t>(modifiedAtEpochSec));
    stmt.bindText(4, id);
    stmt.execute();
}

void SqliteFileRepository::softDelete(std::string_view id, std::uint64_t deletedAtEpochSec) {
    auto stmt = db_.prepare(
        "UPDATE files SET deleted_at = ?1, modified_at = ?1 "
        "WHERE id = ?2 AND deleted_at IS NULL;"
    );
    stmt.bindInt64(1, static_cast<std::int64_t>(deletedAtEpochSec));
    stmt.bindText(2, id);
    stmt.execute();
}

}  // namespace tgdrive::metadata
