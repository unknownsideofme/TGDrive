#include "telegram_drive/metadata/schema.hpp"

namespace tgdrive::metadata {

namespace {

constexpr const char* kSchemaVersionTableSql = R"sql(
CREATE TABLE IF NOT EXISTS schema_version (
    version INTEGER PRIMARY KEY,
    applied_at INTEGER NOT NULL
);
)sql";

constexpr const char* kMigrationV1Sql = R"sql(
CREATE TABLE inode_sequence (
    id INTEGER PRIMARY KEY CHECK (id = 1),
    next_inode INTEGER NOT NULL
);

INSERT INTO inode_sequence (id, next_inode) VALUES (1, 2);

CREATE TABLE directories (
    id TEXT PRIMARY KEY,
    inode INTEGER UNIQUE NOT NULL,
    parent_id TEXT REFERENCES directories(id),
    name TEXT NOT NULL,
    created_at INTEGER NOT NULL,
    modified_at INTEGER NOT NULL,
    deleted_at INTEGER
);

CREATE UNIQUE INDEX idx_directories_active_name
    ON directories(parent_id, name) WHERE deleted_at IS NULL;
CREATE INDEX idx_directories_parent
    ON directories(parent_id) WHERE deleted_at IS NULL;

CREATE TABLE files (
    id TEXT PRIMARY KEY,
    inode INTEGER UNIQUE NOT NULL,
    parent_id TEXT NOT NULL REFERENCES directories(id),
    name TEXT NOT NULL,
    size INTEGER NOT NULL DEFAULT 0,
    mime_type TEXT,
    sha256 TEXT,
    telegram_chat_id TEXT,
    telegram_message_id TEXT,
    remote_status TEXT NOT NULL DEFAULT 'LOCAL_ONLY',
    created_at INTEGER NOT NULL,
    modified_at INTEGER NOT NULL,
    deleted_at INTEGER
);

CREATE UNIQUE INDEX idx_files_active_name
    ON files(parent_id, name) WHERE deleted_at IS NULL;
CREATE INDEX idx_files_parent
    ON files(parent_id) WHERE deleted_at IS NULL;
)sql";

constexpr const char* kMigrationV2Sql = R"sql(
CREATE TABLE cache_entries (
    file_id TEXT PRIMARY KEY,
    local_path TEXT NOT NULL,
    size INTEGER NOT NULL,
    last_accessed INTEGER NOT NULL,
    checksum TEXT,
    cache_status TEXT NOT NULL
);

CREATE INDEX idx_cache_entries_lru
    ON cache_entries(last_accessed ASC);
)sql";

void recordVersion(Database& db, int version, std::uint64_t nowEpochSec) {
    auto stmt = db.prepare(
        "INSERT INTO schema_version (version, applied_at) VALUES (?1, ?2);"
    );
    stmt.bindInt64(1, version);
    stmt.bindInt64(2, static_cast<std::int64_t>(nowEpochSec));
    stmt.execute();
}

}  // namespace

int currentSchemaVersion(const Database& db) {
    auto stmt = db.prepare("SELECT COALESCE(MAX(version), 0) FROM schema_version;");
    if (!stmt.step()) {
        return 0;
    }
    return static_cast<int>(stmt.columnInt64(0));
}

void migrateSchema(Database& db, std::uint64_t nowEpochSec) {
    db.exec(kSchemaVersionTableSql);
    int version = currentSchemaVersion(db);

    if (version < 1) {
        db.inTransaction([&] {
            db.exec(kMigrationV1Sql);

            auto seedRoot = db.prepare(
                "INSERT INTO directories (id, inode, parent_id, name, created_at, modified_at) "
                "VALUES (?1, 1, NULL, '/', ?2, ?2);"
            );
            seedRoot.bindText(1, kRootDirectoryId);
            seedRoot.bindInt64(2, static_cast<std::int64_t>(nowEpochSec));
            seedRoot.execute();

            recordVersion(db, 1, nowEpochSec);
        });
        version = 1;
    }

    if (version < 2) {
        db.inTransaction([&] {
            db.exec(kMigrationV2Sql);
            recordVersion(db, 2, nowEpochSec);
        });
    }
}

}  // namespace tgdrive::metadata
