#include "telegram_drive/metadata/directory_repository.hpp"

namespace tgdrive::metadata {

namespace {

DirectoryRecord readDirectoryRow(const Statement& stmt) {
    return DirectoryRecord{
        .id = stmt.columnText(0),
        .inode = InodeId{static_cast<std::uint64_t>(stmt.columnInt64(1))},
        .parentId = stmt.columnIsNull(2) ? std::nullopt : std::optional<std::string>(stmt.columnText(2)),
        .name = stmt.columnText(3),
        .createdAtEpochSec = static_cast<std::uint64_t>(stmt.columnInt64(4)),
        .modifiedAtEpochSec = static_cast<std::uint64_t>(stmt.columnInt64(5)),
        .permissions = static_cast<std::uint32_t>(stmt.columnInt64(6)),
    };
}

}  // namespace

SqliteDirectoryRepository::SqliteDirectoryRepository(Database& db) : db_(db) {}

std::optional<DirectoryRecord> SqliteDirectoryRepository::findById(std::string_view id) const {
    auto stmt = db_.prepare(
        "SELECT id, inode, parent_id, name, created_at, modified_at, permissions "
        "FROM directories WHERE id = ?1 AND deleted_at IS NULL;"
    );
    stmt.bindText(1, id);
    if (!stmt.step()) {
        return std::nullopt;
    }
    return readDirectoryRow(stmt);
}

std::optional<DirectoryRecord> SqliteDirectoryRepository::findChild(
    std::string_view parentId,
    std::string_view name
) const {
    auto stmt = db_.prepare(
        "SELECT id, inode, parent_id, name, created_at, modified_at, permissions "
        "FROM directories WHERE parent_id = ?1 AND name = ?2 AND deleted_at IS NULL;"
    );
    stmt.bindText(1, parentId);
    stmt.bindText(2, name);
    if (!stmt.step()) {
        return std::nullopt;
    }
    return readDirectoryRow(stmt);
}

std::vector<DirectoryRecord> SqliteDirectoryRepository::listChildren(
    std::string_view parentId
) const {
    auto stmt = db_.prepare(
        "SELECT id, inode, parent_id, name, created_at, modified_at, permissions "
        "FROM directories WHERE parent_id = ?1 AND deleted_at IS NULL ORDER BY name ASC;"
    );
    stmt.bindText(1, parentId);

    std::vector<DirectoryRecord> results;
    while (stmt.step()) {
        results.push_back(readDirectoryRow(stmt));
    }
    return results;
}

void SqliteDirectoryRepository::insert(const DirectoryRecord& record) {
    auto stmt = db_.prepare(
        "INSERT INTO directories (id, inode, parent_id, name, created_at, modified_at, permissions) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7);"
    );
    stmt.bindText(1, record.id);
    stmt.bindInt64(2, static_cast<std::int64_t>(record.inode.value));
    if (record.parentId.has_value()) {
        stmt.bindText(3, *record.parentId);
    } else {
        stmt.bindNull(3);
    }
    stmt.bindText(4, record.name);
    stmt.bindInt64(5, static_cast<std::int64_t>(record.createdAtEpochSec));
    stmt.bindInt64(6, static_cast<std::int64_t>(record.modifiedAtEpochSec));
    stmt.bindInt64(7, static_cast<std::int64_t>(record.permissions & 0777U));
    stmt.execute();
}

void SqliteDirectoryRepository::move(
    std::string_view id,
    std::string_view newParentId,
    std::string_view newName,
    std::uint64_t modifiedAtEpochSec
) {
    auto stmt = db_.prepare(
        "UPDATE directories SET parent_id = ?1, name = ?2, modified_at = ?3 "
        "WHERE id = ?4 AND deleted_at IS NULL;"
    );
    stmt.bindText(1, newParentId);
    stmt.bindText(2, newName);
    stmt.bindInt64(3, static_cast<std::int64_t>(modifiedAtEpochSec));
    stmt.bindText(4, id);
    stmt.execute();
}

void SqliteDirectoryRepository::softDelete(std::string_view id, std::uint64_t deletedAtEpochSec) {
    auto stmt = db_.prepare(
        "UPDATE directories SET deleted_at = ?1, modified_at = ?1 "
        "WHERE id = ?2 AND deleted_at IS NULL;"
    );
    stmt.bindInt64(1, static_cast<std::int64_t>(deletedAtEpochSec));
    stmt.bindText(2, id);
    stmt.execute();
}

void SqliteDirectoryRepository::updatePermissions(
    std::string_view id,
    std::uint32_t permissions,
    std::uint64_t modifiedAtEpochSec
) {
    auto stmt = db_.prepare(
        "UPDATE directories SET permissions = ?1, modified_at = ?2 "
        "WHERE id = ?3 AND deleted_at IS NULL;"
    );
    stmt.bindInt64(1, static_cast<std::int64_t>(permissions & 0777U));
    stmt.bindInt64(2, static_cast<std::int64_t>(modifiedAtEpochSec));
    stmt.bindText(3, id);
    stmt.execute();
}

void SqliteDirectoryRepository::updateModifiedTime(
    std::string_view id,
    std::uint64_t modifiedAtEpochSec
) {
    auto stmt = db_.prepare(
        "UPDATE directories SET modified_at = ?1 WHERE id = ?2 AND deleted_at IS NULL;"
    );
    stmt.bindInt64(1, static_cast<std::int64_t>(modifiedAtEpochSec));
    stmt.bindText(2, id);
    stmt.execute();
}

}  // namespace tgdrive::metadata
