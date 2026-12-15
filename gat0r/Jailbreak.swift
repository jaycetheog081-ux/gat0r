import Foundation

struct JailbreakCoordinator {

    static let shared = JailbreakCoordinator()

    private init() {}

    /// Where the user drops bootstrap.tar and a package-manager .deb.
    private var bootstrapDirectory: String {
        let docs = FileManager.default.urls(for: .documentDirectory,
                                            in: .userDomainMask)[0]
        let dir = docs.appendingPathComponent("bootstrap", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir,
                                                 withIntermediateDirectories: true)
        return dir.path
    }

    func start(completion: @escaping (Bool, String) -> Void) {
        GTRLogger.shared.log("Jailbreak request received.")

        let device = DeviceInfo.current
        guard device.isCompatible else {
            let message = "This device does not match gat0r's iOS 11.0-11.4.1 ARM64 target."
            GTRLogger.shared.log("Rejected: \(message)")
            DispatchQueue.main.async { completion(false, message) }
            return
        }

        let bootstrapDir = bootstrapDirectory

        DispatchQueue.global(qos: .userInitiated).async {
            GTRLogger.shared.log("Starting machswap2 backend.")
            let result = machswap2_run()

            guard result.success else {
                let message = String(cString: result.error_msg)
                GTRLogger.shared.log("Backend failed: \(message)")
                DispatchQueue.main.async { completion(false, message) }
                return
            }

            let kbase = String(format: "0x%llx", result.kbase)
            GTRLogger.shared.log("tfp0 acquired. kbase \(kbase), uid \(result.uid)")

            var lines = [
                "KERNEL ACCESS",
                "-------------",
                "tfp0: held",
                "kbase: \(kbase)",
                "uid: \(result.uid)"
            ]

            // With kernel access and root, run the post-exploitation stages.
            var post = GTRPostResult()
            if result.uid == 0 {
                post = gtr_post_stage(bootstrapDir)
                let detail = String(cString: gtr_post_text(&post))
                GTRLogger.shared.log(detail)
                lines.append("")
                lines.append(detail)
            } else {
                lines.append("")
                lines.append("Not root: post-exploitation stages were not run.")
            }

            let jailbroken = result.uid == 0 && post.remount && post.bootstrap && post.packages
            DispatchQueue.main.async { completion(jailbroken, lines.joined(separator: "\n")) }
        }
    }
}
