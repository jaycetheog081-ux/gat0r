import Foundation

/// One place that decides what state the device is in and runs the two long
/// operations. The UI asks it; it never guesses.
final class JailbreakCoordinator {

    static let shared = JailbreakCoordinator()

    private init() {}

    private var documents: URL {
        FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
    }

    /// Drop bootstrap.tar / packages.txt / *.deb here.
    var bootstrapDirectory: String {
        let dir = documents.appendingPathComponent("bootstrap", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir.path
    }

    private var statePath: String {
        documents.appendingPathComponent("gat0r.state").path
    }

    var isJailbroken: Bool { gtr_state_read(statePath) }

    // MARK: - user options

    /// Package managers the user ticked (ids used by APT).
    var selectedPackageManagers: [String] {
        let v = UserDefaults.standard.stringArray(forKey: "gat0r.pms") ?? ["sileo"]
        return v.filter { ["cydia", "sileo", "zebra", "melder"].contains($0) }
    }

    /// Password set for root (the `su` password). Empty disables the step.
    var rootPassword: String {
        let v = UserDefaults.standard.string(forKey: "gat0r.rootpw") ?? ""
        return v.isEmpty ? "alpine" : v
    }

    // MARK: - jailbreak

    func start(completion: @escaping (Bool, String) -> Void) {
        GTRLogger.shared.log("jawbite requested")

        let device = DeviceInfo.current
        guard device.isCompatible else {
            let message = "This device is outside gat0r's iOS 11.0-11.4.1 ARM64 target."
            GTRLogger.shared.log("rejected: \(message)")
            DispatchQueue.main.async { completion(false, message) }
            return
        }

        let bootstrapDir = bootstrapDirectory
        let bootlogo = Bundle.main.path(forResource: "alligator-1024", ofType: "png")
            ?? Bundle.main.path(forResource: "alligator-512", ofType: "png")

        DispatchQueue.global(qos: .userInitiated).async {
            let result = machswap2_run()
            guard result.success else {
                let message = String(cString: result.error_msg)
                GTRLogger.shared.log("backend failed: \(message)")
                DispatchQueue.main.async { completion(false, message) }
                return
            }

            let kbase = String(format: "0x%llx", result.kbase)
            GTRLogger.shared.log("tfp0 held, kbase \(kbase), uid \(result.uid)")

            var lines = [
                "SWAMP ACCESS",
                "------------",
                "tfp0: held",
                "kbase: \(kbase)",
                "uid: \(result.uid)"
            ]

            var post = GTRPostResult()
            if result.uid == 0 {
                post = gtr_post_stage(bootstrapDir)
                lines.append("")
                lines.append(String(cString: gtr_post_text(&post)))

                if post.bootstrap {
                    var msg = [CChar](repeating: 0, count: 2048)

                    let pms = self.selectedPackageManagers.joined(separator: ",")
                    let pmCount = gtr_install_pms(pms, &msg, 2048)
                    lines.append("package managers: \(pmCount) installed (\(pms))")
                    lines.append(String(cString: msg))

                    let pw = self.rootPassword
                    var pmsg = [CChar](repeating: 0, count: 512)
                    let pwOK = gtr_set_password("root", pw, &pmsg, 512)
                    lines.append(String(cString: pmsg))
                    GTRLogger.shared.log("root password: \(pwOK ? "set" : "not set")")
                }

                if let logo = bootlogo, post.bootstrap {
                    var buf = [CChar](repeating: 0, count: 1024)
                    let n = gtr_apply_bootlogo(logo, &buf, 1024)
                    lines.append("bootlogo: \(n) file(s) replaced")
                    GTRLogger.shared.log("bootlogo: \(n) replaced")
                }
            } else {
                lines.append("")
                lines.append("Not root: post-exploitation stages were skipped.")
            }

            let done = result.uid == 0 && post.remount && post.bootstrap
            if done { gtr_state_write(self.statePath, true) }

            GTRLogger.shared.log(done ? "state: jailbroken" : "state: incomplete")
            DispatchQueue.main.async { completion(done, lines.joined(separator: "\n")) }
        }
    }

    // MARK: - restore

    func restoreRootfs(completion: @escaping (Bool, String) -> Void) {
        GTRLogger.shared.log("restore requested")
        let statePath = self.statePath

        DispatchQueue.global(qos: .userInitiated).async {
            var buf = [CChar](repeating: 0, count: 2048)
            let ok = gtr_restore_rootfs(&buf, 2048)
            let detail = String(cString: buf)

            if ok { gtr_state_write(statePath, false) }
            GTRLogger.shared.log("restore: \(ok ? "complete" : "incomplete")")
            DispatchQueue.main.async { completion(ok, detail) }
        }
    }
}
