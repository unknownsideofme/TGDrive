import Foundation

public struct AuthResult: Sendable, Equatable {
    public let status: String
    public let phoneCodeHash: String?
}

public enum ServiceError: LocalizedError, Sendable {
    case missingBinary(String)
    case commandFailed(String)
    case invalidOutput(String)

    public var errorDescription: String? {
        switch self {
        case .missingBinary(let name): return "Missing required component: \(name)"
        case .commandFailed(let msg): return msg
        case .invalidOutput(let msg): return "Unexpected service response: \(msg)"
        }
    }
}

public enum ServiceRunner {
    private struct RawOutput: Sendable {
        let status: Int32
        let stdout: String
        let stderr: String
    }

    public static func requestCode(
        service: ServiceExecutable,
        apiId: String,
        apiHash: String,
        phone: String,
        sessionPath: URL
    ) async throws -> AuthResult {
        let output = try await run(
            service: service,
            arguments: ["--auth-request-code"],
            environment: [
                "TG_API_ID": apiId,
                "TG_API_HASH": apiHash,
                "TG_PHONE": phone,
                "TG_SESSION_PATH": sessionPath.path,
            ]
        )
        return try parseAuthOutput(output)
    }

    public static func signIn(
        service: ServiceExecutable,
        apiId: String,
        apiHash: String,
        phone: String,
        code: String,
        phoneCodeHash: String,
        password: String?,
        sessionPath: URL
    ) async throws -> AuthResult {
        var env: [String: String] = [
            "TG_API_ID": apiId,
            "TG_API_HASH": apiHash,
            "TG_PHONE": phone,
            "TG_CODE": code,
            "TG_PHONE_CODE_HASH": phoneCodeHash,
            "TG_SESSION_PATH": sessionPath.path,
        ]
        if let password, !password.isEmpty {
            env["TG_PASSWORD"] = password
        }
        let output = try await run(
            service: service,
            arguments: ["--auth-sign-in"],
            environment: env
        )
        return try parseAuthOutput(output)
    }

    public static func ensureDefaultChannel(
        service: ServiceExecutable,
        apiId: String,
        apiHash: String,
        sessionPath: URL
    ) async throws -> String {
        let output = try await run(
            service: service,
            arguments: ["--ensure-tg-drive"],
            environment: [
                "TG_API_ID": apiId,
                "TG_API_HASH": apiHash,
                "TG_SESSION_PATH": sessionPath.path,
            ]
        )
        guard output.status == 0 else {
            let msg = output.stderr.trimmingCharacters(in: .whitespacesAndNewlines)
            throw ServiceError.commandFailed(msg.isEmpty ? "Failed to find or create TG_DRIVE channel." : msg)
        }
        let lines = output.stdout.split(whereSeparator: \.isNewline).map { $0.trimmingCharacters(in: .whitespaces) }
        guard let channelId = lines.last, !channelId.isEmpty else {
            throw ServiceError.invalidOutput("Empty channel ID")
        }
        return channelId
    }

    private static func parseAuthOutput(_ output: RawOutput) throws -> AuthResult {
        guard output.status == 0 else {
            let msg = output.stderr.trimmingCharacters(in: .whitespacesAndNewlines)
            throw ServiceError.commandFailed(msg.isEmpty ? "Telegram authentication failed." : msg)
        }
        guard let lastLine = output.stdout.split(whereSeparator: \.isNewline).last,
              let data = String(lastLine).data(using: .utf8),
              let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              let status = json["status"] as? String else {
            throw ServiceError.invalidOutput(output.stdout.trimmingCharacters(in: .whitespacesAndNewlines))
        }
        return AuthResult(status: status, phoneCodeHash: json["phone_code_hash"] as? String)
    }

    private static func run(
        service: ServiceExecutable,
        arguments: [String],
        environment: [String: String]
    ) async throws -> RawOutput {
        try await Task.detached(priority: .userInitiated) {
            let proc = Process()
            proc.executableURL = service.executableURL
            proc.arguments = service.baseArguments + arguments

            var env = ProcessInfo.processInfo.environment
            for (k, v) in service.extraEnvironment { env[k] = v }
            for (k, v) in environment { env[k] = v }
            proc.environment = env

            let outPipe = Pipe()
            let errPipe = Pipe()
            proc.standardOutput = outPipe
            proc.standardError = errPipe
            proc.standardInput = FileHandle.nullDevice

            try proc.run()
            let outData = outPipe.fileHandleForReading.readDataToEndOfFile()
            let errData = errPipe.fileHandleForReading.readDataToEndOfFile()
            proc.waitUntilExit()

            return RawOutput(
                status: proc.terminationStatus,
                stdout: String(decoding: outData, as: UTF8.self),
                stderr: String(decoding: errData, as: UTF8.self)
            )
        }.value
    }
}
