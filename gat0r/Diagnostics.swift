import Foundation

struct Gat0rDiagnostics {

    static func generateReport() -> String {
        let firmware = FirmwareAudit.current
        let compatibility = CompatibilityReport.evaluate(
            firmware: firmware
        )

        return [
            "GAT0R SYSTEM DIAGNOSTICS",
            "========================",
            "",
            firmware.formattedReport,
            "",
            compatibility.formattedReport,
            "",
            "BACKEND STATUS",
            "--------------",
            "Exploit backend: machswap2 (vendored, compiled)",
            "Kernel operations: available after a run",
            "Bootstrap: see the post-exploit log",
            "Package manager: chosen in the app (cydia/sileo/zebra/melder)",
            "Tweak injection: not implemented",
            "",
            "DIAGNOSTIC COMPLETE"
        ].joined(separator: "\n")
    }

    static func saveReport() -> URL? {
        let filename = "gat0r-diagnostics.txt"
        let directory = FileManager.default.temporaryDirectory
        let destination = directory.appendingPathComponent(filename)

        do {
            try generateReport().write(
                to: destination,
                atomically: true,
                encoding: .utf8
            )

            return destination
        } catch {
            return nil
        }
    }
}
