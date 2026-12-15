import Foundation

struct JailbreakCoordinator {

    static let shared = JailbreakCoordinator()

    private init() {}

    func start(completion: @escaping (Bool, String) -> Void) {
        GTRLogger.shared.log("Jailbreak request received.")

        let device = DeviceInfo.current

        guard device.isCompatible else {
            let message = "This device does not match gat0r's iOS 11.0-11.4.1 ARM64 target."
            GTRLogger.shared.log("Rejected: \(message)")
            DispatchQueue.main.async { completion(false, message) }
            return
        }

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

            let root = result.uid == 0
            let lines = [
                "KERNEL ACCESS",
                "-------------",
                "tfp0: held",
                "kbase: \(kbase)",
                "uid: \(result.uid)\(root ? " (root)" : "")",
                "",
                root
                    ? "Kernel read/write is live and the process is root. Bootstrap, remount and injection are the remaining stages."
                    : "Kernel access is live but the process is not root: the credential swap did not survive."
            ]
            let message = lines.joined(separator: "\n")

            DispatchQueue.main.async { completion(true, message) }
        }
    }
}
