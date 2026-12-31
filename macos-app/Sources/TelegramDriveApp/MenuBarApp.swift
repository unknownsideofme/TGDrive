import AppKit
import ServiceManagement
import SwiftUI
import TelegramDriveCore

@main
struct TelegramDriveMenuBarApp: App {
    @StateObject private var controller = ServiceController()

    var body: some Scene {
        MenuBarExtra("TelegramDrive", systemImage: iconName) {
            Text(stateLabel)
                .font(.headline)
            Divider()
            Text("Telegram: \(controller.isAuthenticated ? "Signed in" : "Not configured")")
            Text("Files: \(controller.status.uploadedFiles)/\(controller.status.totalFiles) uploaded")
            if controller.status.pendingOperations > 0 || controller.status.queuedFiles > 0 {
                Text("Pending uploads: \(controller.status.pendingOperations)")
            }
            if controller.status.failedFiles > 0 {
                Text("Failed uploads: \(controller.status.failedFiles)")
            }
            Text("Cloud: \(formatBytes(controller.status.cloudBytes))")
            Text("Cache: \(formatBytes(controller.status.cacheBytes)) / \(formatBytes(controller.config.maxCacheBytes))")
            Divider()
            if controller.mountState == .mounted {
                Button("Open in Finder") {
                    NSWorkspace.shared.open(controller.config.mountPoint)
                }
                Button("Unmount") {
                    controller.unmount()
                }
            } else {
                Button("Mount TelegramDrive") {
                    let cwd = URL(fileURLWithPath: FileManager.default.currentDirectoryPath)
                    controller.mount(
                        binaryURL: cwd.appendingPathComponent("build/telegram_drive"),
                        pythonURL: cwd.appendingPathComponent("telegram-service/.venv/bin/python"),
                        serviceSrcURL: cwd.appendingPathComponent("telegram-service/src")
                    )
                }
            }
            Button("Refresh Status") {
                controller.refresh()
            }
            Toggle("Launch at Login", isOn: Binding(
                get: { controller.launchAtLogin },
                set: { controller.setLaunchAtLogin($0) }
            ))
            Divider()
            Button("Quit") {
                controller.unmount()
                NSApplication.shared.terminate(nil)
            }
        }
    }

    private var iconName: String {
        switch controller.mountState {
        case .mounted: return "externaldrive.fill.badge.checkmark"
        case .starting: return "externaldrive.badge.timemachine"
        case .error: return "externaldrive.badge.exclamationmark"
        case .stopped: return "externaldrive"
        }
    }

    private var stateLabel: String {
        switch controller.mountState {
        case .mounted: return "Mounted"
        case .starting: return "Starting..."
        case .error(let msg): return "Error: \(msg)"
        case .stopped: return "Stopped"
        }
    }

    private func formatBytes(_ bytes: UInt64) -> String {
        ByteCountFormatter.string(fromByteCount: Int64(min(bytes, UInt64(Int64.max))), countStyle: .file)
    }
}
