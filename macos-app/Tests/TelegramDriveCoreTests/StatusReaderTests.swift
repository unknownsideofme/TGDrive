import Foundation
import SQLite3
import Testing
@testable import TelegramDriveCore

@Test func defaultConfigUsesExpectedPathsAndValidSocketLength() {
    let home = URL(fileURLWithPath: "/tmp/tgd-user")
    let cfg = DriveConfig.defaultConfig(home: home)
    #expect(cfg.mountPoint.path == "/tmp/tgd-user/TelegramDrive")
    #expect(cfg.dbPath.path == "/tmp/tgd-user/.telegram_drive/metadata.db")
    #expect(cfg.isSocketPathValid)
}

@Test func missingDatabaseReturnsEmptyStatus() {
    let missing = URL(fileURLWithPath: "/tmp/does-not-exist-\(UUID().uuidString).db")
    #expect(StatusReader.read(dbPath: missing) == .empty)
}

@Test func readsCountsAndByteTotalsFromMetadataDatabase() {
    let dbURL = URL(fileURLWithPath: "/tmp/tgd-swift-test-\(UUID().uuidString).db")
    defer { try? FileManager.default.removeItem(at: dbURL) }

    var db: OpaquePointer?
    #expect(sqlite3_open(dbURL.path, &db) == SQLITE_OK)
    let sql = """
    CREATE TABLE files (id TEXT PRIMARY KEY, size INTEGER NOT NULL, remote_status TEXT NOT NULL, deleted_at INTEGER);
    CREATE TABLE cache_entries (file_id TEXT PRIMARY KEY, size INTEGER NOT NULL);
    CREATE TABLE operations (id TEXT PRIMARY KEY, status TEXT NOT NULL);
    INSERT INTO files VALUES ('1', 1024, 'UPLOADED', NULL);
    INSERT INTO files VALUES ('2', 2048, 'UPLOADED', NULL);
    INSERT INTO files VALUES ('3', 512, 'QUEUED', NULL);
    INSERT INTO files VALUES ('4', 128, 'FAILED', NULL);
    INSERT INTO files VALUES ('5', 9999, 'UPLOADED', 123);
    INSERT INTO files VALUES ('6', 42, 'SYMLINK', NULL);
    INSERT INTO cache_entries VALUES ('1', 1024);
    INSERT INTO operations VALUES ('op1', 'PENDING');
    """
    #expect(sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK)
    sqlite3_close(db)

    let status = StatusReader.read(dbPath: dbURL)
    #expect(status.totalFiles == 4)
    #expect(status.uploadedFiles == 2)
    #expect(status.queuedFiles == 1)
    #expect(status.failedFiles == 1)
    #expect(status.cloudBytes == 3072)
    #expect(status.cacheBytes == 1024)
    #expect(status.pendingOperations == 1)
}
