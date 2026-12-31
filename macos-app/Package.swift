// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "TelegramDriveApp",
    platforms: [.macOS(.v14)],
    products: [
        .library(name: "TelegramDriveCore", targets: ["TelegramDriveCore"]),
        .executable(name: "TelegramDriveApp", targets: ["TelegramDriveApp"]),
    ],
    targets: [
        .target(
            name: "TelegramDriveCore",
            linkerSettings: [.linkedLibrary("sqlite3"), .linkedFramework("Security")]
        ),
        .executableTarget(
            name: "TelegramDriveApp",
            dependencies: ["TelegramDriveCore"],
            linkerSettings: [.linkedFramework("ServiceManagement")]
        ),
        .testTarget(
            name: "TelegramDriveCoreTests",
            dependencies: ["TelegramDriveCore"],
            linkerSettings: [.linkedLibrary("sqlite3")]
        ),
    ]
)
