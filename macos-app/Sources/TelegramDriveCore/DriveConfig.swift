import Foundation

public struct DriveConfig: Sendable, Equatable {
    public let stateDir: URL
    public let mountPoint: URL
    public let dbPath: URL
    public let stagingDir: URL
    public let socketPath: URL
    public let sessionPath: URL
    public let maxCacheBytes: UInt64

    public init(
        stateDir: URL,
        mountPoint: URL,
        maxCacheBytes: UInt64 = 512 * 1024 * 1024
    ) {
        self.stateDir = stateDir
        self.mountPoint = mountPoint
        self.dbPath = stateDir.appendingPathComponent("metadata.db")
        self.stagingDir = stateDir.appendingPathComponent("staging")
        self.socketPath = stateDir.appendingPathComponent("telegram_service.sock")
        self.sessionPath = stateDir.appendingPathComponent("telegram.session")
        self.maxCacheBytes = maxCacheBytes
    }

    public static func defaultConfig(home: URL = FileManager.default.homeDirectoryForCurrentUser) -> DriveConfig {
        DriveConfig(
            stateDir: home.appendingPathComponent(".telegram_drive"),
            mountPoint: home.appendingPathComponent("TelegramDrive")
        )
    }

    public var isSocketPathValid: Bool {
        socketPath.path.utf8.count < 104
    }
}
