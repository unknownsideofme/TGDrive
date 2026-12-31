#include "telegram_drive/metadata/operation_repository.hpp"

namespace tgdrive::metadata {

namespace {

OperationRecord readOperationRow(const Statement& stmt) {
    return OperationRecord{
        .id = stmt.columnText(0),
        .operationType = stmt.columnText(1),
        .fileId = stmt.columnText(2),
        .status = stmt.columnText(3),
        .retryCount = static_cast<std::uint32_t>(stmt.columnInt64(4)),
        .errorMessage = stmt.columnIsNull(5) ? std::nullopt : std::optional<std::string>(stmt.columnText(5)),
        .createdAtEpochSec = static_cast<std::uint64_t>(stmt.columnInt64(6)),
        .updatedAtEpochSec = static_cast<std::uint64_t>(stmt.columnInt64(7)),
    };
}

}  // namespace

SqliteOperationRepository::SqliteOperationRepository(Database& db) : db_(db) {}

void SqliteOperationRepository::insert(const OperationRecord& record) {
    auto stmt = db_.prepare(
        "INSERT INTO operations "
        "(id, operation_type, file_id, status, retry_count, error_message, created_at, updated_at) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8);"
    );
    stmt.bindText(1, record.id);
    stmt.bindText(2, record.operationType);
    stmt.bindText(3, record.fileId);
    stmt.bindText(4, record.status);
    stmt.bindInt64(5, static_cast<std::int64_t>(record.retryCount));
    if (record.errorMessage.has_value()) {
        stmt.bindText(6, *record.errorMessage);
    } else {
        stmt.bindNull(6);
    }
    stmt.bindInt64(7, static_cast<std::int64_t>(record.createdAtEpochSec));
    stmt.bindInt64(8, static_cast<std::int64_t>(record.updatedAtEpochSec));
    stmt.execute();
}

void SqliteOperationRepository::updateStatus(
    std::string_view id,
    std::string_view status,
    std::uint32_t retryCount,
    std::optional<std::string_view> errorMessage,
    std::uint64_t updatedAtEpochSec
) {
    auto stmt = db_.prepare(
        "UPDATE operations SET status = ?1, retry_count = ?2, error_message = ?3, updated_at = ?4 "
        "WHERE id = ?5;"
    );
    stmt.bindText(1, status);
    stmt.bindInt64(2, static_cast<std::int64_t>(retryCount));
    if (errorMessage.has_value()) {
        stmt.bindText(3, *errorMessage);
    } else {
        stmt.bindNull(3);
    }
    stmt.bindInt64(4, static_cast<std::int64_t>(updatedAtEpochSec));
    stmt.bindText(5, id);
    stmt.execute();
}

void SqliteOperationRepository::markFileOperationsStatus(
    std::string_view fileId,
    std::string_view status,
    std::optional<std::string_view> errorMessage,
    std::uint64_t updatedAtEpochSec
) {
    auto stmt = db_.prepare(
        "UPDATE operations SET status = ?1, error_message = ?2, updated_at = ?3 "
        "WHERE file_id = ?4 AND status IN ('PENDING', 'IN_PROGRESS');"
    );
    stmt.bindText(1, status);
    if (errorMessage.has_value()) {
        stmt.bindText(2, *errorMessage);
    } else {
        stmt.bindNull(2);
    }
    stmt.bindInt64(3, static_cast<std::int64_t>(updatedAtEpochSec));
    stmt.bindText(4, fileId);
    stmt.execute();
}

std::vector<OperationRecord> SqliteOperationRepository::listIncomplete() const {
    auto stmt = db_.prepare(
        "SELECT id, operation_type, file_id, status, retry_count, error_message, created_at, updated_at "
        "FROM operations WHERE status IN ('PENDING', 'IN_PROGRESS') "
        "ORDER BY updated_at ASC;"
    );
    std::vector<OperationRecord> results;
    while (stmt.step()) {
        results.push_back(readOperationRow(stmt));
    }
    return results;
}

std::optional<OperationRecord> SqliteOperationRepository::findLatestForFile(
    std::string_view fileId
) const {
    auto stmt = db_.prepare(
        "SELECT id, operation_type, file_id, status, retry_count, error_message, created_at, updated_at "
        "FROM operations WHERE file_id = ?1 ORDER BY updated_at DESC, rowid DESC LIMIT 1;"
    );
    stmt.bindText(1, fileId);
    if (!stmt.step()) {
        return std::nullopt;
    }
    return readOperationRow(stmt);
}

}  // namespace tgdrive::metadata
