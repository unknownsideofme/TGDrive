#include "telegram_drive/metadata/cache_repository.hpp"

namespace tgdrive::metadata {

namespace {

CacheEntry readCacheRow(const Statement& stmt) {
    return CacheEntry{
        .fileId = stmt.columnText(0),
        .localPath = stmt.columnText(1),
        .sizeBytes = static_cast<std::uint64_t>(stmt.columnInt64(2)),
        .lastAccessedEpochSec = static_cast<std::uint64_t>(stmt.columnInt64(3)),
        .checksum = stmt.columnIsNull(4) ? std::nullopt : std::optional<std::string>(stmt.columnText(4)),
        .status = stmt.columnText(5),
    };
}

}  // namespace

SqliteCacheRepository::SqliteCacheRepository(Database& db) : db_(db) {}

std::optional<CacheEntry> SqliteCacheRepository::findById(std::string_view fileId) const {
    auto stmt = db_.prepare(
        "SELECT file_id, local_path, size, last_accessed, checksum, cache_status "
        "FROM cache_entries WHERE file_id = ?1;"
    );
    stmt.bindText(1, fileId);
    if (!stmt.step()) {
        return std::nullopt;
    }
    return readCacheRow(stmt);
}

std::vector<CacheEntry> SqliteCacheRepository::listByLru() const {
    auto stmt = db_.prepare(
        "SELECT file_id, local_path, size, last_accessed, checksum, cache_status "
        "FROM cache_entries ORDER BY last_accessed ASC, file_id ASC;"
    );

    std::vector<CacheEntry> entries;
    while (stmt.step()) {
        entries.push_back(readCacheRow(stmt));
    }
    return entries;
}

std::uint64_t SqliteCacheRepository::totalCachedBytes() const {
    auto stmt = db_.prepare("SELECT COALESCE(SUM(size), 0) FROM cache_entries;");
    if (!stmt.step()) {
        return 0;
    }
    return static_cast<std::uint64_t>(stmt.columnInt64(0));
}

void SqliteCacheRepository::upsert(const CacheEntry& entry) {
    auto stmt = db_.prepare(
        "INSERT INTO cache_entries (file_id, local_path, size, last_accessed, checksum, cache_status) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6) "
        "ON CONFLICT(file_id) DO UPDATE SET "
        "local_path = excluded.local_path, "
        "size = excluded.size, "
        "last_accessed = excluded.last_accessed, "
        "checksum = excluded.checksum, "
        "cache_status = excluded.cache_status;"
    );
    stmt.bindText(1, entry.fileId);
    stmt.bindText(2, entry.localPath);
    stmt.bindInt64(3, static_cast<std::int64_t>(entry.sizeBytes));
    stmt.bindInt64(4, static_cast<std::int64_t>(entry.lastAccessedEpochSec));
    if (entry.checksum.has_value()) {
        stmt.bindText(5, *entry.checksum);
    } else {
        stmt.bindNull(5);
    }
    stmt.bindText(6, entry.status);
    stmt.execute();
}

void SqliteCacheRepository::touchAccess(std::string_view fileId, std::uint64_t lastAccessedEpochSec) {
    auto stmt = db_.prepare(
        "UPDATE cache_entries SET last_accessed = ?1 WHERE file_id = ?2;"
    );
    stmt.bindInt64(1, static_cast<std::int64_t>(lastAccessedEpochSec));
    stmt.bindText(2, fileId);
    stmt.execute();
}

void SqliteCacheRepository::updateStatus(std::string_view fileId, std::string_view status) {
    auto stmt = db_.prepare(
        "UPDATE cache_entries SET cache_status = ?1 WHERE file_id = ?2;"
    );
    stmt.bindText(1, status);
    stmt.bindText(2, fileId);
    stmt.execute();
}

void SqliteCacheRepository::remove(std::string_view fileId) {
    auto stmt = db_.prepare("DELETE FROM cache_entries WHERE file_id = ?1;");
    stmt.bindText(1, fileId);
    stmt.execute();
}

}  // namespace tgdrive::metadata
