import Foundation

/// Stores TelegramDrive credentials in the macOS login Keychain via `/usr/bin/security`
/// so ad-hoc signed app rebuilds and the `./tgdrive` CLI share the exact same items
/// without triggering repeating legacy Keychain ACL password dialogs.
/// Secrets are passed via stdin hex (`security -i`) and read via stdout — never CLI args.
public enum KeychainStore {
    private static let service = "com.telegramdrive.credentials"
    private static let securityURL = URL(fileURLWithPath: "/usr/bin/security")

    public static func save(key: String, value: String) -> Bool {
        let hex = Data(value.utf8).map { String(format: "%02x", $0) }.joined()
        let cmd = "add-generic-password -U -s \(service) -a \(key) -X \(hex)\n"

        let proc = Process()
        proc.executableURL = securityURL
        proc.arguments = ["-i"]

        let inPipe = Pipe()
        proc.standardInput = inPipe
        proc.standardOutput = FileHandle.nullDevice
        proc.standardError = FileHandle.nullDevice

        do {
            try proc.run()
            inPipe.fileHandleForWriting.write(Data(cmd.utf8))
            inPipe.fileHandleForWriting.closeFile()
            proc.waitUntilExit()
            return proc.terminationStatus == 0
        } catch {
            return false
        }
    }

    public static func exists(key: String) -> Bool {
        let proc = Process()
        proc.executableURL = securityURL
        proc.arguments = ["find-generic-password", "-s", service, "-a", key]
        proc.standardOutput = FileHandle.nullDevice
        proc.standardError = FileHandle.nullDevice
        do {
            try proc.run()
            proc.waitUntilExit()
            return proc.terminationStatus == 0
        } catch {
            return false
        }
    }

    public static func load(key: String) -> String? {
        let proc = Process()
        proc.executableURL = securityURL
        proc.arguments = ["find-generic-password", "-s", service, "-a", key, "-w"]
        let outPipe = Pipe()
        proc.standardOutput = outPipe
        proc.standardError = FileHandle.nullDevice
        do {
            try proc.run()
            let data = outPipe.fileHandleForReading.readDataToEndOfFile()
            proc.waitUntilExit()
            guard proc.terminationStatus == 0 else { return nil }
            let value = String(decoding: data, as: UTF8.self)
                .trimmingCharacters(in: .newlines)
            return value.isEmpty ? nil : value
        } catch {
            return nil
        }
    }

    public static func delete(key: String) {
        let proc = Process()
        proc.executableURL = securityURL
        proc.arguments = ["delete-generic-password", "-s", service, "-a", key]
        proc.standardOutput = FileHandle.nullDevice
        proc.standardError = FileHandle.nullDevice
        try? proc.run()
        proc.waitUntilExit()
    }
}
