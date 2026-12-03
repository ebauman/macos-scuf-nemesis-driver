import SwiftUI
import SystemExtensions

// Installer for the SCUF Nemesis driver extension. Only needed to install,
// update or remove the driver; once approved, macOS loads the driver on its own
// whenever the controller is connected.

let driverIdentifier = "com.eamonbauman.scuf-nemesis-driver"

// System Settings → General → Login Items & Extensions. There's no deep link to
// the Driver Extensions list itself, so this is as close as macOS lets us get.
let loginItemsSettingsURL = URL(string: "x-apple.systempreferences:com.apple.LoginItems-Settings.extension")!

@main
struct ScufNemesisApp: App {
    var body: some Scene {
        WindowGroup("SCUF Nemesis Driver") {
            ContentView()
                .frame(width: 420)
                .padding()
        }
        .windowResizability(.contentSize)
    }
}

struct ContentView: View {
    @StateObject private var installer = DriverInstaller()

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            Text("SCUF Nemesis Driver")
                .font(.title2.bold())
            Text("Makes the SCUF Nemesis Pro 8K work as a standard gamepad on macOS.")
                .foregroundStyle(.secondary)

            HStack {
                Button("Install") { installer.submit(.activate) }
                    .keyboardShortcut(.defaultAction)
                Button("Uninstall") { installer.submit(.deactivate) }
            }
            .disabled(installer.busy)

            Text(installer.status)
                .font(.callout)
                .textSelection(.enabled)
                .frame(maxWidth: .infinity, alignment: .leading)

            if installer.needsApproval {
                Button("Open Login Items & Extensions Settings") {
                    NSWorkspace.shared.open(loginItemsSettingsURL)
                }
                Text("Then click the ⓘ next to Driver Extensions and turn on SCUF Nemesis Driver.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
            }
        }
    }
}

@MainActor
final class DriverInstaller: NSObject, ObservableObject, OSSystemExtensionRequestDelegate {
    enum Action { case activate, deactivate }

    @Published var status = "Not started."
    @Published var busy = false
    @Published var needsApproval = false

    func submit(_ action: Action) {
        let request: OSSystemExtensionRequest
        switch action {
        case .activate:
            request = .activationRequest(forExtensionWithIdentifier: driverIdentifier, queue: .main)
            status = "Requesting installation…"
        case .deactivate:
            request = .deactivationRequest(forExtensionWithIdentifier: driverIdentifier, queue: .main)
            status = "Requesting removal…"
        }
        request.delegate = self
        busy = true
        needsApproval = false
        OSSystemExtensionManager.shared.submitRequest(request)
    }

    nonisolated func request(_ request: OSSystemExtensionRequest,
                             actionForReplacingExtension existing: OSSystemExtensionProperties,
                             withExtension ext: OSSystemExtensionProperties) -> OSSystemExtensionRequest.ReplacementAction {
        // Always take the bundled build, so rebuilding and reinstalling updates the driver
        .replace
    }

    nonisolated func requestNeedsUserApproval(_ request: OSSystemExtensionRequest) {
        Task { @MainActor in
            needsApproval = true
            status = "Approve the driver in System Settings → General → Login Items & Extensions → Driver Extensions."
        }
    }

    nonisolated func request(_ request: OSSystemExtensionRequest,
                             didFinishWithResult result: OSSystemExtensionRequest.Result) {
        Task { @MainActor in
            busy = false
            needsApproval = false
            switch result {
            case .completed: status = "Done."
            case .willCompleteAfterReboot: status = "Done. Restart to finish."
            @unknown default: status = "Finished (\(result.rawValue))."
            }
        }
    }

    nonisolated func request(_ request: OSSystemExtensionRequest, didFailWithError error: Error) {
        Task { @MainActor in
            busy = false
            status = "Failed: \(error.localizedDescription)"
        }
    }
}
