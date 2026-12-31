import AppKit
import SwiftUI
import TelegramDriveCore

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.regular)
        NSApp.activate(ignoringOtherApps: true)
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        false
    }
}

@main
struct TelegramDriveMenuBarApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var appDelegate
    @StateObject private var controller = ServiceController()
    @Environment(\.openWindow) private var openWindow

    var body: some Scene {
        Window("TelegramDrive", id: "main") {
            MainContentView(controller: controller)
                .frame(minWidth: 420, idealWidth: 440, minHeight: 440)
        }
        .windowResizability(.contentSize)

        MenuBarExtra("TelegramDrive", systemImage: iconName) {
            Text(stateLabel)
                .font(.headline)
            Divider()
            Button("Show TelegramDrive") {
                openWindow(id: "main")
                NSApp.activate(ignoringOtherApps: true)
            }
            Divider()
            Button("Mount") {
                if controller.needsSetup {
                    openWindow(id: "main")
                    NSApp.activate(ignoringOtherApps: true)
                }
                controller.openSetupIfNeededOrMount()
            }
            .disabled(controller.mountState == .mounted || controller.mountState == .starting)
            Button("Unmount") {
                controller.unmount()
            }
            .disabled(controller.mountState != .mounted && !controller.serviceRunning)
            Button("Status") {
                controller.refresh()
                openWindow(id: "main")
                NSApp.activate(ignoringOtherApps: true)
            }
            if controller.mountState == .mounted {
                Divider()
                Button("Open in Finder") {
                    NSWorkspace.shared.open(controller.config.mountPoint)
                }
            }
            Divider()
            Button("Quit App") {
                NSApplication.shared.terminate(nil)
            }
            Button("Unmount & Quit") {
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
}

struct MainContentView: View {
    @ObservedObject var controller: ServiceController

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            header

            if controller.showSetup {
                SetupWizardView(controller: controller)
            } else {
                actionsRow
                statusCard
                footerRow
            }
        }
        .padding(20)
        .onAppear {
            controller.refresh()
        }
    }

    private var header: some View {
        HStack(spacing: 12) {
            Image(systemName: headerIcon)
                .font(.system(size: 30))
                .foregroundStyle(headerColor)
            VStack(alignment: .leading, spacing: 2) {
                Text("TelegramDrive")
                    .font(.title2.weight(.semibold))
                Text(headerSubtitle)
                    .font(.subheadline)
                    .foregroundStyle(.secondary)
                    .lineLimit(2)
            }
            Spacer()
        }
    }

    private var actionsRow: some View {
        HStack(spacing: 10) {
            Button {
                controller.openSetupIfNeededOrMount()
            } label: {
                Label("Mount", systemImage: "externaldrive.badge.plus")
                    .frame(maxWidth: .infinity)
            }
            .buttonStyle(.borderedProminent)
            .controlSize(.large)
            .disabled(controller.mountState == .mounted || controller.mountState == .starting)

            Button {
                controller.unmount()
            } label: {
                Label("Unmount", systemImage: "eject")
                    .frame(maxWidth: .infinity)
            }
            .buttonStyle(.bordered)
            .controlSize(.large)
            .disabled(controller.mountState != .mounted && !controller.serviceRunning)

            Button {
                controller.refresh()
                controller.statusMessage = "Status refreshed."
            } label: {
                Label("Status", systemImage: "arrow.clockwise")
                    .frame(maxWidth: .infinity)
            }
            .buttonStyle(.bordered)
            .controlSize(.large)
        }
    }

    private var statusCard: some View {
        VStack(alignment: .leading, spacing: 10) {
            if let message = controller.statusMessage, !message.isEmpty {
                HStack(spacing: 8) {
                    if controller.mountState == .starting {
                        ProgressView().controlSize(.small)
                    }
                    Text(message)
                        .font(.callout)
                        .foregroundStyle(.secondary)
                }
            }

            if case .error(let err) = controller.mountState {
                Text(err)
                    .font(.callout)
                    .foregroundStyle(.red)
                    .textSelection(.enabled)
            }

            Grid(alignment: .leading, horizontalSpacing: 16, verticalSpacing: 6) {
                statusRow("Drive", driveStateText)
                statusRow("Telegram", controller.isAuthenticated ? "Signed in" : "Setup required")
                statusRow("Service", controller.serviceRunning ? "Running" : "Stopped")
                statusRow("Storage", controller.storageChannel ?? "Not selected")
                statusRow("Files", "\(controller.status.uploadedFiles) / \(controller.status.totalFiles) uploaded")
                if controller.status.queuedFiles > 0 || controller.status.pendingOperations > 0 {
                    statusRow("Pending", "\(max(controller.status.queuedFiles, controller.status.pendingOperations))")
                }
                if controller.status.failedFiles > 0 {
                    statusRow("Failed", "\(controller.status.failedFiles)")
                }
                statusRow("Cloud", formatBytes(controller.status.cloudBytes))
                statusRow("Cache", "\(formatBytes(controller.status.cacheBytes)) / \(formatBytes(controller.config.maxCacheBytes))")
            }

            if controller.mountState == .mounted {
                Divider()
                Button {
                    NSWorkspace.shared.open(controller.config.mountPoint)
                } label: {
                    Label("Open in Finder", systemImage: "folder")
                }
                .buttonStyle(.link)
            }
        }
        .padding(14)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(.quaternary.opacity(0.5), in: RoundedRectangle(cornerRadius: 10))
    }

    private var footerRow: some View {
        HStack {
            Toggle("Launch at Login", isOn: Binding(
                get: { controller.launchAtLogin },
                set: { controller.setLaunchAtLogin($0) }
            ))
            .toggleStyle(.checkbox)
            .font(.caption)

            Spacer()

            Button("Configure") {
                controller.beginSetup()
            }
            .buttonStyle(.link)
            .font(.caption)

            Button("Reset Credentials") {
                controller.resetCredentials()
            }
            .buttonStyle(.link)
            .font(.caption)
            .foregroundStyle(.secondary)
        }
    }

    private func statusRow(_ label: String, _ value: String) -> some View {
        GridRow {
            Text(label)
                .font(.callout)
                .foregroundStyle(.secondary)
            Text(value)
                .font(.callout.monospacedDigit())
                .textSelection(.enabled)
        }
    }

    private var driveStateText: String {
        switch controller.mountState {
        case .mounted: return "Mounted (~/TelegramDrive)"
        case .starting: return "Starting..."
        case .error: return "Error"
        case .stopped: return "Stopped"
        }
    }

    private var headerIcon: String {
        switch controller.mountState {
        case .mounted: return "externaldrive.fill.badge.checkmark"
        case .starting: return "externaldrive.badge.timemachine"
        case .error: return "externaldrive.badge.exclamationmark"
        case .stopped: return "externaldrive.fill"
        }
    }

    private var headerColor: Color {
        switch controller.mountState {
        case .mounted: return .green
        case .starting: return .orange
        case .error: return .red
        case .stopped: return .accentColor
        }
    }

    private var headerSubtitle: String {
        switch controller.mountState {
        case .mounted: return "Available in Finder → Locations"
        case .starting: return "Connecting to Telegram and mounting drive..."
        case .error: return "Something went wrong — check details below"
        case .stopped: return controller.needsSetup ? "First-time setup required before mounting" : "Ready to mount"
        }
    }

    private func formatBytes(_ bytes: UInt64) -> String {
        ByteCountFormatter.string(fromByteCount: Int64(min(bytes, UInt64(Int64.max))), countStyle: .file)
    }
}

struct SetupWizardView: View {
    @ObservedObject var controller: ServiceController

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text(stepTitle)
                .font(.headline)

            switch controller.setupStep {
            case .credentials:
                credentialsStep
            case .verifyCode:
                verifyCodeStep
            case .password:
                passwordStep
            case .channel:
                channelStep
            }

            if let err = controller.setupError, !err.isEmpty {
                Text(err)
                    .font(.caption)
                    .foregroundStyle(.red)
                    .textSelection(.enabled)
            }

            Divider()

            HStack {
                Button("Cancel") {
                    controller.showSetup = false
                    controller.setupError = nil
                }
                .disabled(controller.setupBusy)

                Spacer()

                if controller.setupBusy {
                    ProgressView().controlSize(.small)
                }

                Button(primaryButtonTitle) {
                    handlePrimary()
                }
                .buttonStyle(.borderedProminent)
                .disabled(controller.setupBusy)
            }
        }
        .padding(14)
        .background(.quaternary.opacity(0.5), in: RoundedRectangle(cornerRadius: 10))
    }

    private var credentialsStep: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text("Get your API ID & Hash from my.telegram.org → API development tools. Stored securely in macOS Keychain.")
                .font(.caption)
                .foregroundStyle(.secondary)

            TextField("API ID (numeric)", text: $controller.apiIdInput)
                .textFieldStyle(.roundedBorder)
            SecureField("API Hash", text: $controller.apiHashInput)
                .textFieldStyle(.roundedBorder)
            if !controller.isAuthenticated {
                TextField("Phone number (e.g. +919876543210)", text: $controller.phoneInput)
                    .textFieldStyle(.roundedBorder)
            } else {
                Text("Existing Telegram session detected — phone verification will be skipped.")
                    .font(.caption)
                    .foregroundStyle(.green)
            }
        }
    }

    private var verifyCodeStep: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text("Enter the login code Telegram sent to \(controller.phoneInput).")
                .font(.caption)
                .foregroundStyle(.secondary)
            TextField("Verification code", text: $controller.codeInput)
                .textFieldStyle(.roundedBorder)
        }
    }

    private var passwordStep: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text("Two-step verification is enabled on your account. Enter your Telegram 2FA password.")
                .font(.caption)
                .foregroundStyle(.secondary)
            SecureField("2FA Password", text: $controller.passwordInput)
                .textFieldStyle(.roundedBorder)
        }
    }

    private var channelStep: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("Choose where TelegramDrive stores your files:")
                .font(.caption)
                .foregroundStyle(.secondary)

            Picker("Storage", selection: $controller.channelMode) {
                Text("Default — auto-find/create private channel \"TG_DRIVE\"").tag(ChannelMode.autoTGDrive)
                Text("Custom group or channel ID").tag(ChannelMode.custom)
            }
            .pickerStyle(.radioGroup)
            .labelsHidden()

            if controller.channelMode == .custom {
                TextField("e.g. -1001234567890 or -5389117326", text: $controller.customChannelInput)
                    .textFieldStyle(.roundedBorder)
                Text("Tip: In Telegram Web, open the group/channel and copy the number after '#' in the URL. In Desktop/Mobile, copy a message link (https://t.me/c/ID/msg) and prepend -100.")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
            }
        }
    }

    private var stepTitle: String {
        switch controller.setupStep {
        case .credentials: return "Step 1 of 3 — Telegram API Credentials"
        case .verifyCode: return "Step 2 of 3 — Verification Code"
        case .password: return "Step 2 of 3 — Two-Step Verification"
        case .channel: return "Step 3 of 3 — Storage Destination"
        }
    }

    private var primaryButtonTitle: String {
        switch controller.setupStep {
        case .credentials: return controller.isAuthenticated ? "Continue" : "Send Code"
        case .verifyCode, .password: return "Verify & Sign In"
        case .channel: return "Finish & Mount"
        }
    }

    private func handlePrimary() {
        switch controller.setupStep {
        case .credentials: controller.submitCredentialsAndSendCode()
        case .verifyCode, .password: controller.submitVerificationCode()
        case .channel: controller.finishChannelSetupAndMount()
        }
    }
}
