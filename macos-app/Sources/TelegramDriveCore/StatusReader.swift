import Foundation
import SQLite3

public struct DriveStatus: Sendable, Equatable {
    public let totalFiles: Int
    public let uploadedFiles: Int
    public let queuedFiles: Int
    public let failedFiles: Int
    public let cloudBytes: UInt64
    public let cacheBytes: UInt64
    public let pendingOperations: Int

    public static let empty = DriveStatus(
        totalFiles: 0,
        uploadedFiles: 0,
        queuedFiles: 0,
        failedFiles: 0,
        cloudBytes: 0,
        cacheBytes: 0,
        pendingOperations: 0
    )
}

public enum StatusReader {
    public static func read(dbPath: URL) -> DriveStatus {
        guard FileManager.default.fileExists(atPath: dbPath.path) else {
            return .empty
        }

        var db: OpaquePointer?
        let flags = SQLITE_OPEN_READONLY | SQLITE_OPEN_NOMUTEX
        guard sqlite3_open_v2(dbPath.path, &db, flags, nil) == SQLITE_OK, let handle = db else {
            if let db { sqlite3_close(db) }
            return .empty
        }
        defer { sqlite3_close(handle) }

        let total = queryInt(handle, "SELECT COUNT(*) FROM files WHERE deleted_at IS NULL AND remote_status != 'SYMLINK';")
        let uploaded = queryInt(handle, "SELECT COUNT(*) FROM files WHERE deleted_at IS NULL AND remote_status = 'UPLOADED';")
        let queued = queryInt(handle, "SELECT COUNT(*) FROM files WHERE deleted_at IS NULL AND remote_status = 'QUEUED';")
        let failed = queryInt(handle, "SELECT COUNT(*) FROM files WHERE deleted_at IS NULL AND remote_status = 'FAILED';")
        let cloudBytes = queryUInt64(handle, "SELECT COALESCE(SUM(size), 0) FROM files WHERE deleted_at IS NULL AND remote_status = 'UPLOADED';")
        let cacheBytes = queryUInt64(handle, "SELECT COALESCE(SUM(size), 0) FROM cache_entries;")
        let pendingOps = queryInt(handle, "SELECT COUNT(*) FROM operations WHERE status IN ('PENDING', 'IN_PROGRESS');")

        return DriveStatus(
            totalFiles: total,
            uploadedFiles: uploaded,
            queuedFiles: queued,
            failedFiles: failed,
            cloudBytes: cloudBytes,
            cacheBytes: cacheBytes,
            pendingOperations: pendingOps
        )
    }

    private static func queryInt(_ db: OpaquePointer, _ sql: String) -> Int {
        Int(queryUInt64(db, sql))
    }

    private static func queryUInt64(_ db: OpaquePointer, _ sql: String) -> UInt64 {
        var stmt: OpaquePointer?
        guard sqlite3_prepare_v2(db, sql, -1, &stmt, nil) == SQLITE_OK, let prepared = stmt else {
            return 0
        }
        defer { sqlite3_finalize(prepared) }
        guard sqlite3_step(prepared) == SQLITE_ROW else {
            return 0
        }
        let raw = sqlite3_column_int64(prepared, 0)
        return raw > 0 ? UInt64(raw) : 0
    }
}
