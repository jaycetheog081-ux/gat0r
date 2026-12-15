import Foundation

enum KernelProfileStatus: String {
    case verified = "VERIFIED"
    case referenceOnly = "REFERENCE_ONLY"
    case unsupported = "UNSUPPORTED"
    case unknown = "UNKNOWN"
}

struct KernelProfile {
    let identifier: String
    let deviceFamily: String
    let status: KernelProfileStatus
    let source: String
    let notes: String
}

/// Only kernels that ship offsets in the vendored backend are VERIFIED.
/// Everything else in the iOS 11 range needs an offsets entry derived from
/// that build's kernelcache before the exploit can run at all.
struct KernelProfileRegistry {

    static let profiles: [KernelProfile] = [

        KernelProfile(
            identifier: "Darwin Kernel Version 17.7.0: Mon Jun 11 19:06:26 PDT 2018; root:xnu-4570.70.24~3/RELEASE_ARM64_S5L8960X",
            deviceFamily: "Apple A7 (iPhone 5s)",
            status: .verified,
            source: "PsychoTea/machswap2 offsets",
            notes: "Offsets present in the vendored backend. iOS 11.4.1."
        ),

        KernelProfile(
            identifier: "Darwin Kernel Version 17.",
            deviceFamily: "iOS 11.0 – 11.3.x",
            status: .referenceOnly,
            source: "offsets table gap",
            notes: "Exploit code covers CVE-2019-6225, but this build has no offsets entry. Derive them from the kernelcache and add a profile."
        ),

        KernelProfile(
            identifier: "Darwin Kernel Version 18.2.0",
            deviceFamily: "iOS 12.1.x (A9/A10)",
            status: .unsupported,
            source: "PsychoTea/machswap2 offsets",
            notes: "Offsets exist upstream, but iOS 12 is outside gat0r's target range."
        ),

        KernelProfile(
            identifier: "Darwin Kernel Version 16.7.0",
            deviceFamily: "iOS 10.3.3 (A7)",
            status: .unsupported,
            source: "PsychoTea/machswap2 offsets",
            notes: "Outside gat0r's target range."
        )
    ]

    static func lookup(kernelVersion: String) -> KernelProfile? {
        return profiles.first {
            kernelVersion.contains($0.identifier)
        }
    }

    static func status(for kernelVersion: String) -> KernelProfileStatus {
        guard let profile = lookup(kernelVersion: kernelVersion) else {
            return .unknown
        }
        return profile.status
    }

    static func report(for kernelVersion: String) -> String {
        guard let profile = lookup(kernelVersion: kernelVersion) else {
            return [
                "KERNEL PROFILE",
                "--------------",
                "Status: UNKNOWN",
                "No matching reference profile was found.",
                "Exploit compatibility has not been established."
            ].joined(separator: "\n")
        }

        return [
            "KERNEL PROFILE",
            "--------------",
            "Identifier: \(profile.identifier)",
            "Device family: \(profile.deviceFamily)",
            "Status: \(profile.status.rawValue)",
            "Source: \(profile.source)",
            "Notes: \(profile.notes)"
        ].joined(separator: "\n")
    }
}
