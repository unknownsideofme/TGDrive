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
    if (currentSchemaVersion(db) >= kLatestSchemaVersion) {
        return;
    }

    db.inTransaction([&] {
        db.exec(kMigrationV1Sql);

        auto seedRoot = db.prepare(
            "INSERT INTO directories (id, inode, parent_id, name, created_at, modified_at) "
            "VALUES (?1, 1, NULL, '/', ?2, ?2);"
        );
        seedRoot.bindText(1, kRootDirectoryId);
        seedRoot.bindInt64(2, static_cast<std::int64_t>(nowEpochSec));
        seedRoot.execute();

        auto recordVersion = db.prepare(
            "INSERT INTO schema_version (version, applied_at) VALUES (?1, ?2);"
        );
        recordVersion.bindInt64(1, kLatestSchemaVersion);
        recordVersion.bindInt64(2, static_cast<std::int64_t>(nowEpochSec));
        recordVersion.execute();
    });
}

}  // namespace tgdrive::metadata
