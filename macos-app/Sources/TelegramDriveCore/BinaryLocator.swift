import Foundation

public struct ServiceExecutable: Sendable, Equatable {
    public let executableURL: URL
    public let baseArguments: [String]
    public let extraEnvironment: [String: String]

    public init(
        executableURL: URL,
        baseArguments: [String] = [],
        extraEnvironment: [String: String] = [:]
    ) {
        self.executableURL = executableURL
        self.baseArguments = baseArguments
        self.extraEnvironment = extraEnvironment
    }
}

public struct BundledBinaries: Sendable, Equatable {
    public let fsBinary: URL?
    public let serviceExecutable: ServiceExecutable?

    public static func locate(
        bundleURL: URL = Bundle.main.bundleURL,
        cwdURL: URL = URL(fileURLWithPath: FileManager.default.currentDirectoryPath)
    ) -> BundledBinaries {
        let fm = FileManager.default
        let helpersDir = bundleURL.appendingPathComponent("Contents/Helpers")

        let bundledFs = helpersDir.appendingPathComponent("telegram_drive")
        let devFs = cwdURL.appendingPathComponent("build/telegram_drive")
        let fsBinary: URL?
        if fm.isExecutableFile(atPath: bundledFs.path) {
            fsBinary = bundledFs
        } else if fm.isExecutableFile(atPath: devFs.path) {
            fsBinary = devFs
        } else {
            fsBinary = nil
        }

        let bundledService = helpersDir.appendingPathComponent("tgdrive-service")
        let devPython = cwdURL.appendingPathComponent("telegram-service/.venv/bin/python")
        let devSrc = cwdURL.appendingPathComponent("telegram-service/src")
        let serviceExecutable: ServiceExecutable?
        if fm.isExecutableFile(atPath: bundledService.path) {
            serviceExecutable = ServiceExecutable(executableURL: bundledService)
        } else if fm.isExecutableFile(atPath: devPython.path), fm.fileExists(atPath: devSrc.path) {
            serviceExecutable = ServiceExecutable(
                executableURL: devPython,
                baseArguments: ["-m", "telegram_service"],
                extraEnvironment: ["PYTHONPATH": devSrc.path]
            )
        } else {
            serviceExecutable = nil
        }

        return BundledBinaries(fsBinary: fsBinary, serviceExecutable: serviceExecutable)
    }
}
