#include "telegram_drive/metadata/file_repository.hpp"

namespace tgdrive::metadata {

namespace {

std::optional<std::string> nullableText(const Statement& stmt, int index) {
    if (stmt.columnIsNull(index)) return std::nullopt;
    return stmt.columnText(index);
}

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
        .sha256 = nullableText(stmt, 8),
        .telegramChatId = nullableText(stmt, 9),
        .telegramMessageId = nullableText(stmt, 10),
        .permissions = static_cast<std::uint32_t>(stmt.columnInt64(11)),
        .symlinkTarget = nullableText(stmt, 12),
    };
}

}  // namespace

SqliteFileRepository::SqliteFileRepository(Database& db) : db_(db) {}

std::optional<FileRecord> SqliteFileRepository::findById(std::string_view id) const {
    auto stmt = db_.prepare(
        "SELECT id, inode, parent_id, name, size, remote_status, created_at, modified_at, "
        "sha256, telegram_chat_id, telegram_message_id, permissions, symlink_target "
        "FROM files WHERE id = ?1 AND deleted_at IS NULL;"
    );
    stmt.bindText(1, id);
    if (!stmt.step()) {
        return std::nullopt;
    }
    return readFileRow(stmt);
}

std::optional<FileRecord> SqliteFileRepository::findChild(
    std::string_view parentId,
    std::string_view name
) const {
    auto stmt = db_.prepare(
        "SELECT id, inode, parent_id, name, size, remote_status, created_at, modified_at, "
        "sha256, telegram_chat_id, telegram_message_id, permissions, symlink_target "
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
        "SELECT id, inode, parent_id, name, size, remote_status, created_at, modified_at, "
        "sha256, telegram_chat_id, telegram_message_id, permissions, symlink_target "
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
        "INSERT INTO files (id, inode, parent_id, name, size, remote_status, created_at, modified_at, permissions, symlink_target) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10);"
    );
    stmt.bindText(1, record.id);
    stmt.bindInt64(2, static_cast<std::int64_t>(record.inode.value));
    stmt.bindText(3, record.parentId);
    stmt.bindText(4, record.name);
    stmt.bindInt64(5, static_cast<std::int64_t>(record.sizeBytes));
    stmt.bindText(6, record.remoteStatus);
    stmt.bindInt64(7, static_cast<std::int64_t>(record.createdAtEpochSec));
    stmt.bindInt64(8, static_cast<std::int64_t>(record.modifiedAtEpochSec));
    stmt.bindInt64(9, static_cast<std::int64_t>(record.permissions & 0777U));
    if (record.symlinkTarget.has_value()) {
        stmt.bindText(10, *record.symlinkTarget);
    } else {
        stmt.bindNull(10);
    }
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

void SqliteFileRepository::updateLocalContent(
    std::string_view id,
    std::uint64_t sizeBytes,
    std::optional<std::string_view> sha256,
    std::string_view remoteStatus,
    std::uint64_t modifiedAtEpochSec
) {
    auto stmt = db_.prepare(
        "UPDATE files SET size = ?1, sha256 = ?2, remote_status = ?3, modified_at = ?4 "
        "WHERE id = ?5 AND deleted_at IS NULL;"
    );
    stmt.bindInt64(1, static_cast<std::int64_t>(sizeBytes));
    if (sha256.has_value()) {
        stmt.bindText(2, *sha256);
    } else {
        stmt.bindNull(2);
    }
    stmt.bindText(3, remoteStatus);
    stmt.bindInt64(4, static_cast<std::int64_t>(modifiedAtEpochSec));
    stmt.bindText(5, id);
    stmt.execute();
}

void SqliteFileRepository::markUploaded(
    std::string_view id,
    std::string_view telegramChatId,
    std::string_view telegramMessageId,
    std::string_view sha256,
    std::uint64_t sizeBytes,
    std::uint64_t modifiedAtEpochSec
) {
    auto stmt = db_.prepare(
        "UPDATE files SET telegram_chat_id = ?1, telegram_message_id = ?2, sha256 = ?3, "
        "size = ?4, remote_status = ?5, modified_at = ?6 "
        "WHERE id = ?7 AND deleted_at IS NULL;"
    );
    stmt.bindText(1, telegramChatId);
    stmt.bindText(2, telegramMessageId);
    stmt.bindText(3, sha256);
    stmt.bindInt64(4, static_cast<std::int64_t>(sizeBytes));
    stmt.bindText(5, kRemoteStatusUploaded);
    stmt.bindInt64(6, static_cast<std::int64_t>(modifiedAtEpochSec));
    stmt.bindText(7, id);
    stmt.execute();
}

void SqliteFileRepository::updateRemoteStatus(
    std::string_view id,
    std::string_view remoteStatus,
    std::uint64_t modifiedAtEpochSec
) {
    auto stmt = db_.prepare(
        "UPDATE files SET remote_status = ?1, modified_at = ?2 "
        "WHERE id = ?3 AND deleted_at IS NULL;"
    );
    stmt.bindText(1, remoteStatus);
    stmt.bindInt64(2, static_cast<std::int64_t>(modifiedAtEpochSec));
    stmt.bindText(3, id);
    stmt.execute();
}

void SqliteFileRepository::updatePermissions(
    std::string_view id,
    std::uint32_t permissions,
    std::uint64_t modifiedAtEpochSec
) {
    auto stmt = db_.prepare(
        "UPDATE files SET permissions = ?1, modified_at = ?2 "
        "WHERE id = ?3 AND deleted_at IS NULL;"
    );
    stmt.bindInt64(1, static_cast<std::int64_t>(permissions & 0777U));
    stmt.bindInt64(2, static_cast<std::int64_t>(modifiedAtEpochSec));
    stmt.bindText(3, id);
    stmt.execute();
}

void SqliteFileRepository::updateModifiedTime(
    std::string_view id,
    std::uint64_t modifiedAtEpochSec
) {
    auto stmt = db_.prepare(
        "UPDATE files SET modified_at = ?1 WHERE id = ?2 AND deleted_at IS NULL;"
    );
    stmt.bindInt64(1, static_cast<std::int64_t>(modifiedAtEpochSec));
    stmt.bindText(2, id);
    stmt.execute();
}

}  // namespace tgdrive::metadata
