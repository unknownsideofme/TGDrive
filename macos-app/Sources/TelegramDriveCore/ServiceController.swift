import Foundation
import ServiceManagement

public enum MountState: Sendable, Equatable {
    case stopped
    case starting
    case mounted
    case error(String)
}

@MainActor
public final class ServiceController: ObservableObject {
    @Published public private(set) var mountState: MountState = .stopped
    @Published public private(set) var status: DriveStatus = .empty
    @Published public private(set) var isAuthenticated: Bool = false
    @Published public var launchAtLogin: Bool = false

    public let config: DriveConfig
    private var fsProcess: Process?
    private var telegramProcess: Process?

    public init(config: DriveConfig = .defaultConfig()) {
        self.config = config
        refresh()
    }

    public func setLaunchAtLogin(_ enabled: Bool) {
        do {
            if enabled {
                try SMAppService.mainApp.register()
            } else {
                try SMAppService.mainApp.unregister()
            }
        } catch {
            // Unbundled dev builds cannot register SMAppService.
        }
        launchAtLogin = SMAppService.mainApp.status == .enabled
    }

    public func refresh() {
        isAuthenticated = FileManager.default.fileExists(atPath: config.sessionPath.path)
        launchAtLogin = SMAppService.mainApp.status == .enabled
        status = StatusReader.read(dbPath: config.dbPath)
        if Self.isPathMounted(config.mountPoint.path) {
            mountState = .mounted
        } else if case .starting = mountState {
            return
        } else if case .error = mountState {
            return
        } else {
            mountState = .stopped
        }
    }

    public func mount(binaryURL: URL, pythonURL: URL?, serviceSrcURL: URL?) {
        guard config.isSocketPathValid else {
            mountState = .error("Socket path exceeds 104-byte AF_UNIX limit")
            return
        }
        guard !Self.isPathMounted(config.mountPoint.path) else {
            mountState = .mounted
            return
        }
        mountState = .starting

        do {
            try FileManager.default.createDirectory(
                at: config.stateDir,
                withIntermediateDirectories: true,
                attributes: [.posixPermissions: 0o700]
            )
            try FileManager.default.createDirectory(
                at: config.mountPoint,
                withIntermediateDirectories: true
            )

            if let pythonURL, let serviceSrcURL,
               !FileManager.default.fileExists(atPath: config.socketPath.path) {
                startTelegramService(pythonURL: pythonURL, serviceSrcURL: serviceSrcURL)
            }

            let proc = Process()
            proc.executableURL = binaryURL
            proc.arguments = [
                "--db", config.dbPath.path,
                "--staging", config.stagingDir.path,
                "--socket", config.socketPath.path,
                "--max-cache-bytes", String(config.maxCacheBytes),
                "-f",
                "-o", "backend=fskit,local,volname=TelegramDrive",
                config.mountPoint.path,
            ]
            proc.terminationHandler = { [weak self] _ in
                Task { @MainActor in self?.refresh() }
            }
            try proc.run()
            fsProcess = proc
        } catch {
            mountState = .error(error.localizedDescription)
        }
    }

    public func unmount() {
        let umount = Process()
        umount.executableURL = URL(fileURLWithPath: "/sbin/umount")
        umount.arguments = [config.mountPoint.path]
        try? umount.run()
        umount.waitUntilExit()

        fsProcess?.terminate()
        fsProcess = nil
        telegramProcess?.terminate()
        telegramProcess = nil
        mountState = .stopped
        refresh()
    }

    private func startTelegramService(pythonURL: URL, serviceSrcURL: URL) {
        var env = ProcessInfo.processInfo.environment
        env["PYTHONPATH"] = serviceSrcURL.path
        env["TG_SOCKET_PATH"] = config.socketPath.path
        env["TG_SESSION_PATH"] = config.sessionPath.path
        if let apiId = KeychainStore.load(key: "TG_API_ID") { env["TG_API_ID"] = apiId }
        if let apiHash = KeychainStore.load(key: "TG_API_HASH") { env["TG_API_HASH"] = apiHash }
        if let channel = KeychainStore.load(key: "TG_STORAGE_CHANNEL") { env["TG_STORAGE_CHANNEL"] = channel }

        let proc = Process()
        proc.executableURL = pythonURL
        proc.arguments = ["-m", "telegram_service"]
        proc.environment = env
        try? proc.run()
        telegramProcess = proc
    }

    public static func isPathMounted(_ path: String) -> Bool {
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/sbin/mount")
        let pipe = Pipe()
        proc.standardOutput = pipe
        do {
            try proc.run()
            proc.waitUntilExit()
        } catch {
            return false
        }
        let data = pipe.fileHandleForReading.readDataToEndOfFile()
        let output = String(decoding: data, as: UTF8.self)
        let resolved = URL(fileURLWithPath: path).resolvingSymlinksInPath().path
        return output.contains(" on \(resolved) ") || output.contains(" on \(path) ")
    }
}
