import Foundation
import ServiceManagement

public enum MountState: Sendable, Equatable {
    case stopped
    case starting
    case mounted
    case error(String)
}

public enum SetupStep: Sendable, Equatable {
    case credentials
    case verifyCode
    case password
    case channel
}

public enum ChannelMode: String, Sendable, Equatable {
    case autoTGDrive
    case custom
}

@MainActor
public final class ServiceController: ObservableObject {
    @Published public private(set) var mountState: MountState = .stopped
    @Published public private(set) var status: DriveStatus = .empty
    @Published public private(set) var isAuthenticated: Bool = false
    @Published public private(set) var serviceRunning: Bool = false
    @Published public private(set) var hasCredentials: Bool = false
    @Published public private(set) var storageChannel: String?
    @Published public var launchAtLogin: Bool = false

    // Setup wizard state (kept on controller to avoid @State macro requirement under CLT)
    @Published public var showSetup: Bool = false
    @Published public var setupStep: SetupStep = .credentials
    @Published public var apiIdInput: String = ""
    @Published public var apiHashInput: String = ""
    @Published public var phoneInput: String = ""
    @Published public var codeInput: String = ""
    @Published public var passwordInput: String = ""
    @Published public var channelMode: ChannelMode = .autoTGDrive
    @Published public var customChannelInput: String = ""
    @Published public var setupBusy: Bool = false
    @Published public var setupError: String?
    @Published public var statusMessage: String?

    public let config: DriveConfig
    private var phoneCodeHash: String = ""
    private var fsProcess: Process?
    private var telegramProcess: Process?
    private var lifecycleTask: Task<Void, Never>?

    private var svcPidFile: URL { config.stateDir.appendingPathComponent("telegram_service.pid") }
    private var fsPidFile: URL { config.stateDir.appendingPathComponent("telegram_drive.pid") }
    private var svcLogFile: URL { config.stateDir.appendingPathComponent("telegram_service.log") }
    private var fsLogFile: URL { config.stateDir.appendingPathComponent("telegram_drive.log") }

    public init(config: DriveConfig = .defaultConfig()) {
        self.config = config
        refresh()
    }

    public var needsSetup: Bool {
        !hasCredentials || !isAuthenticated || (storageChannel?.isEmpty ?? true)
    }

    public func setLaunchAtLogin(_ enabled: Bool) {
        do {
            if enabled {
                try SMAppService.mainApp.register()
            } else {
                try SMAppService.mainApp.unregister()
            }
        } catch {
            // Unbundled or unsigned builds may not register SMAppService.
        }
        launchAtLogin = SMAppService.mainApp.status == .enabled
    }

    public func refresh() {
        hasCredentials = KeychainStore.exists(key: "TG_API_ID") && KeychainStore.exists(key: "TG_API_HASH")
        storageChannel = KeychainStore.load(key: "TG_STORAGE_CHANNEL")
        isAuthenticated = FileManager.default.fileExists(atPath: config.sessionPath.path)
        serviceRunning = Self.isSocketListening(config.socketPath.path)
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

    public func openSetupIfNeededOrMount() {
        refresh()
        statusMessage = nil
        if needsSetup {
            beginSetup()
        } else {
            startMount()
        }
    }

    public func beginSetup() {
        refresh()
        setupError = nil
        codeInput = ""
        passwordInput = ""
        phoneCodeHash = ""

        if let existingId = KeychainStore.load(key: "TG_API_ID"), apiIdInput.isEmpty {
            apiIdInput = existingId
        }
        if let existingHash = KeychainStore.load(key: "TG_API_HASH"), apiHashInput.isEmpty {
            apiHashInput = existingHash
        }
        if let existingChannel = storageChannel, !existingChannel.isEmpty {
            customChannelInput = existingChannel
        }

        if hasCredentials && isAuthenticated {
            setupStep = .channel
        } else {
            setupStep = .credentials
        }
        showSetup = true
    }

    public func submitCredentialsAndSendCode() {
        let apiId = apiIdInput.trimmingCharacters(in: .whitespacesAndNewlines)
        let apiHash = apiHashInput.trimmingCharacters(in: .whitespacesAndNewlines)
        let phone = phoneInput.trimmingCharacters(in: .whitespacesAndNewlines)

        guard !apiId.isEmpty, apiId.allSatisfy(\.isNumber) else {
            setupError = "API ID must be numeric (from my.telegram.org)."
            return
        }
        guard !apiHash.isEmpty else {
            setupError = "API Hash cannot be empty."
            return
        }
        guard let service = BundledBinaries.locate().serviceExecutable else {
            setupError = "Bundled tgdrive-service binary was not found."
            return
        }

        if isAuthenticated {
            _ = KeychainStore.save(key: "TG_API_ID", value: apiId)
            _ = KeychainStore.save(key: "TG_API_HASH", value: apiHash)
            refresh()
            setupError = nil
            setupStep = .channel
            return
        }

        guard !phone.isEmpty, phone.hasPrefix("+") else {
            setupError = "Enter your phone number with country code (e.g. +919876543210)."
            return
        }

        setupBusy = true
        setupError = nil
        Task {
            do {
                let result = try await ServiceRunner.requestCode(
                    service: service,
                    apiId: apiId,
                    apiHash: apiHash,
                    phone: phone,
                    sessionPath: config.sessionPath
                )
                _ = KeychainStore.save(key: "TG_API_ID", value: apiId)
                _ = KeychainStore.save(key: "TG_API_HASH", value: apiHash)
                if result.status == "already_authorized" {
                    refresh()
                    setupStep = .channel
                } else if let hash = result.phoneCodeHash, !hash.isEmpty {
                    phoneCodeHash = hash
                    setupStep = .verifyCode
                } else {
                    setupError = "Telegram did not return a verification hash. Try again."
                }
            } catch {
                setupError = error.localizedDescription
            }
            setupBusy = false
        }
    }

    public func submitVerificationCode() {
        let apiId = apiIdInput.trimmingCharacters(in: .whitespacesAndNewlines)
        let apiHash = apiHashInput.trimmingCharacters(in: .whitespacesAndNewlines)
        let phone = phoneInput.trimmingCharacters(in: .whitespacesAndNewlines)
        let code = codeInput.trimmingCharacters(in: .whitespacesAndNewlines)
        let password = setupStep == .password ? passwordInput : nil

        if setupStep == .verifyCode && code.isEmpty {
            setupError = "Enter the verification code sent by Telegram."
            return
        }
        if setupStep == .password && (password?.isEmpty ?? true) {
            setupError = "Enter your Telegram 2FA password."
            return
        }
        guard let service = BundledBinaries.locate().serviceExecutable else {
            setupError = "Bundled tgdrive-service binary was not found."
            return
        }

        setupBusy = true
        setupError = nil
        Task {
            do {
                let result = try await ServiceRunner.signIn(
                    service: service,
                    apiId: apiId,
                    apiHash: apiHash,
                    phone: phone,
                    code: code,
                    phoneCodeHash: phoneCodeHash,
                    password: password,
                    sessionPath: config.sessionPath
                )
                if result.status == "password_needed" {
                    setupStep = .password
                } else if result.status == "authorized" {
                    passwordInput = ""
                    codeInput = ""
                    refresh()
                    setupStep = .channel
                } else {
                    setupError = "Unexpected sign-in status: \(result.status)"
                }
            } catch {
                setupError = error.localizedDescription
            }
            setupBusy = false
        }
    }

    public func finishChannelSetupAndMount() {
        guard let apiId = KeychainStore.load(key: "TG_API_ID"),
              let apiHash = KeychainStore.load(key: "TG_API_HASH") else {
            setupError = "Missing saved API credentials. Go back and enter them again."
            setupStep = .credentials
            return
        }

        if channelMode == .custom {
            let custom = customChannelInput.trimmingCharacters(in: .whitespacesAndNewlines)
            guard Self.isValidChannelId(custom) else {
                setupError = "Enter a valid numeric group/channel ID (e.g. -1001234567890) or @username."
                return
            }
            _ = KeychainStore.save(key: "TG_STORAGE_CHANNEL", value: custom)
            showSetup = false
            refresh()
            startMount()
            return
        }

        guard let service = BundledBinaries.locate().serviceExecutable else {
            setupError = "Bundled tgdrive-service binary was not found."
            return
        }

        setupBusy = true
        setupError = nil
        Task {
            do {
                let channelId = try await ServiceRunner.ensureDefaultChannel(
                    service: service,
                    apiId: apiId,
                    apiHash: apiHash,
                    sessionPath: config.sessionPath
                )
                guard Self.isValidChannelId(channelId) else {
                    throw ServiceError.invalidOutput("Invalid channel ID returned: \(channelId)")
                }
                _ = KeychainStore.save(key: "TG_STORAGE_CHANNEL", value: channelId)
                showSetup = false
                refresh()
                startMount()
            } catch {
                setupError = error.localizedDescription
            }
            setupBusy = false
        }
    }

    public func startMount() {
        let binaries = BundledBinaries.locate()
        guard let fsBinary = binaries.fsBinary else {
            mountState = .error("Missing telegram_drive binary.")
            return
        }
        guard let serviceExe = binaries.serviceExecutable else {
            mountState = .error("Missing tgdrive-service binary.")
            return
        }
        guard config.isSocketPathValid else {
            mountState = .error("Socket path exceeds 104-byte AF_UNIX limit.")
            return
        }
        if Self.isPathMounted(config.mountPoint.path) && Self.isSocketListening(config.socketPath.path) {
            mountState = .mounted
            refresh()
            return
        }

        lifecycleTask?.cancel()
        mountState = .starting
        statusMessage = "Starting Telegram service..."

        lifecycleTask = Task {
            do {
                let fm = FileManager.default
                try fm.createDirectory(
                    at: config.stateDir,
                    withIntermediateDirectories: true,
                    attributes: [.posixPermissions: 0o700]
                )
                try fm.createDirectory(at: config.mountPoint, withIntermediateDirectories: true)

                if !Self.isSocketListening(config.socketPath.path) {
                    try launchTelegramService(serviceExe)
                    try await waitForSocket(timeoutSeconds: 30)
                }

                if !Self.isPathMounted(config.mountPoint.path) {
                    statusMessage = "Mounting ~/TelegramDrive..."
                    try launchFilesystem(fsBinary)
                    try await waitForMount(timeoutSeconds: 15)
                }

                statusMessage = nil
                mountState = .mounted
                refresh()
            } catch {
                statusMessage = nil
                mountState = .error(error.localizedDescription)
                refresh()
            }
        }
    }

    public func unmount() {
        lifecycleTask?.cancel()
        lifecycleTask = nil
        statusMessage = "Unmounting..."

        let mountPath = config.mountPoint.path
        let ownedFs = fsProcess
        let ownedSvc = telegramProcess
        let fsPid = fsPidFile
        let svcPid = svcPidFile

        fsProcess = nil
        telegramProcess = nil

        Task {
            await Task.detached(priority: .userInitiated) {
                if Self.isPathMounted(mountPath) {
                    let umount = Process()
                    umount.executableURL = URL(fileURLWithPath: "/sbin/umount")
                    umount.arguments = [mountPath]
                    try? umount.run()
                    umount.waitUntilExit()

                    if umount.terminationStatus != 0 {
                        let diskutil = Process()
                        diskutil.executableURL = URL(fileURLWithPath: "/usr/sbin/diskutil")
                        diskutil.arguments = ["unmount", "force", mountPath]
                        try? diskutil.run()
                        diskutil.waitUntilExit()
                    }
                }

                ownedFs?.terminate()
                Self.terminatePidFile(fsPid)
                ownedSvc?.terminate()
                Self.terminatePidFile(svcPid)
            }.value

            statusMessage = nil
            mountState = .stopped
            refresh()
        }
    }

    public func resetCredentials() {
        KeychainStore.delete(key: "TG_API_ID")
        KeychainStore.delete(key: "TG_API_HASH")
        KeychainStore.delete(key: "TG_STORAGE_CHANNEL")
        try? FileManager.default.removeItem(at: config.sessionPath)
        apiIdInput = ""
        apiHashInput = ""
        phoneInput = ""
        codeInput = ""
        passwordInput = ""
        customChannelInput = ""
        statusMessage = "Saved credentials cleared."
        refresh()
    }

    private func launchTelegramService(_ service: ServiceExecutable) throws {
        var env = ProcessInfo.processInfo.environment
        for (k, v) in service.extraEnvironment { env[k] = v }
        env["TG_SOCKET_PATH"] = config.socketPath.path
        env["TG_SESSION_PATH"] = config.sessionPath.path
        if let apiId = KeychainStore.load(key: "TG_API_ID") { env["TG_API_ID"] = apiId }
        if let apiHash = KeychainStore.load(key: "TG_API_HASH") { env["TG_API_HASH"] = apiHash }
        if let channel = KeychainStore.load(key: "TG_STORAGE_CHANNEL") { env["TG_STORAGE_CHANNEL"] = channel }

        let logHandle = Self.openLogFile(svcLogFile)
        let proc = Process()
        proc.executableURL = service.executableURL
        proc.arguments = service.baseArguments + ["--serve"]
        proc.environment = env
        proc.standardInput = FileHandle.nullDevice
        proc.standardOutput = logHandle
        proc.standardError = logHandle
        try proc.run()
        telegramProcess = proc
        try? String(proc.processIdentifier).write(to: svcPidFile, atomically: true, encoding: .utf8)
    }

    private func launchFilesystem(_ fsBinary: URL) throws {
        let logHandle = Self.openLogFile(fsLogFile)
        let proc = Process()
        proc.executableURL = fsBinary
        proc.arguments = [
            "--db", config.dbPath.path,
            "--staging", config.stagingDir.path,
            "--socket", config.socketPath.path,
            "--max-cache-bytes", String(config.maxCacheBytes),
            "-f",
            "-o", "backend=fskit,local,volname=TelegramDrive",
            config.mountPoint.path,
        ]
        proc.standardInput = FileHandle.nullDevice
        proc.standardOutput = logHandle
        proc.standardError = logHandle
        proc.terminationHandler = { [weak self] _ in
            Task { @MainActor in self?.refresh() }
        }
        try proc.run()
        fsProcess = proc
        try? String(proc.processIdentifier).write(to: fsPidFile, atomically: true, encoding: .utf8)
    }

    private func waitForSocket(timeoutSeconds: Double) async throws {
        let deadline = Date().addingTimeInterval(timeoutSeconds)
        while Date() < deadline {
            try Task.checkCancellation()
            if Self.isSocketListening(config.socketPath.path) {
                return
            }
            if let proc = telegramProcess, !proc.isRunning {
                let tail = Self.tailLog(svcLogFile)
                throw ServiceError.commandFailed(
                    tail.isEmpty ? "Telegram service exited early." : "Telegram service error: \(tail)"
                )
            }
            try await Task.sleep(nanoseconds: 200_000_000)
        }
        throw ServiceError.commandFailed("Timed out waiting for Telegram service. Check ~/.telegram_drive/telegram_service.log")
    }

    private func waitForMount(timeoutSeconds: Double) async throws {
        let deadline = Date().addingTimeInterval(timeoutSeconds)
        while Date() < deadline {
            try Task.checkCancellation()
            if Self.isPathMounted(config.mountPoint.path) {
                return
            }
            if let proc = fsProcess, !proc.isRunning {
                let tail = Self.tailLog(fsLogFile)
                throw ServiceError.commandFailed(
                    tail.isEmpty ? "Mount failed. Make sure macFUSE and macFUSE (local) are enabled in System Settings." : tail
                )
            }
            try await Task.sleep(nanoseconds: 200_000_000)
        }
        throw ServiceError.commandFailed("Mount timed out. Check ~/.telegram_drive/telegram_drive.log")
    }

    private static func isValidChannelId(_ value: String) -> Bool {
        let numeric = value.range(of: "^-?[0-9]+$", options: .regularExpression) != nil
        let handle = value.range(of: "^@?[A-Za-z0-9_]+$", options: .regularExpression) != nil
        return numeric || handle
    }

    private static func openLogFile(_ url: URL) -> FileHandle {
        let fm = FileManager.default
        if !fm.fileExists(atPath: url.path) {
            fm.createFile(atPath: url.path, contents: nil, attributes: [.posixPermissions: 0o600])
        }
        guard let handle = try? FileHandle(forWritingTo: url) else {
            return FileHandle.nullDevice
        }
        _ = try? handle.seekToEnd()
        return handle
    }

    private static func tailLog(_ url: URL) -> String {
        guard let data = try? Data(contentsOf: url) else { return "" }
        let text = String(decoding: data.suffix(512), as: UTF8.self)
        return text.split(whereSeparator: \.isNewline).last.map(String.init) ?? ""
    }

    nonisolated private static func terminatePidFile(_ pidFile: URL) {
        if let raw = try? String(contentsOf: pidFile, encoding: .utf8),
           let pid = Int32(raw.trimmingCharacters(in: .whitespacesAndNewlines)),
           pid > 0 {
            kill(pid, SIGTERM)
        }
        try? FileManager.default.removeItem(at: pidFile)
    }

    nonisolated public static func isSocketListening(_ path: String) -> Bool {
        guard FileManager.default.fileExists(atPath: path) else { return false }
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/usr/sbin/lsof")
        proc.arguments = [path]
        proc.standardOutput = Pipe()
        proc.standardError = Pipe()
        do {
            try proc.run()
            proc.waitUntilExit()
            return proc.terminationStatus == 0
        } catch {
            return false
        }
    }

    nonisolated public static func isPathMounted(_ path: String) -> Bool {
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
