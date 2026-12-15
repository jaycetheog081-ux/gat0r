# 🐊 gat0r

**An experimental rootful jailbreak project for iOS 11.**

gat0r is an independent iOS jailbreak development project targeting iOS 11.0–11.4.1 and supported 64-bit Apple devices.

The goal is to build an alternative to the classic CoolStar jailbreak experience, with an original architecture, interface, and jailbreak implementation.

## Target compatibility

| Component      | Target                   |
| -------------- | ------------------------ |
| Minimum iOS    | 11.0                     |
| Maximum iOS    | 11.4.1                   |
| Architecture   | ARM64                    |
| Devices        | Supported 64-bit devices |
| Jailbreak type | Rootful                  |
| Interface      | UIKit                    |
| Language       | Swift                    |
| Build system   | XcodeGen                 |
| CI             | GitHub Actions           |

Device compatibility must be individually verified. ARM64 support alone does not guarantee exploit compatibility.

## Features and development roadmap

- [x] Swift application foundation
- [x] Device information detection
- [x] Compatibility checks
- [x] Diagnostic logging
- [x] Jailbreak coordinator
- [x] Modular exploit backend interface
- [x] Working kernel exploit — PsychoTea/machswap2 vendored under `engine/machswap2`
- [x] Privileged system integration — tfp0 held, credentials escalated, kbase resolved
- [ ] Rootful bootstrap installation
- [ ] Package manager integration
- [ ] Tweak injection
- [ ] Respring functionality
- [ ] Jailbreak removal

## Project structure

```text
gat0r/
├── project.yml
├── README.md
├── .github/
│   └── workflows/
│       └── build.yml
└── gat0r/
    ├── AppDelegate.swift
    ├── ViewController.swift
    ├── Jailbreak.swift
    ├── DeviceInfo.swift
    └── Logger.swift
```

## Building

The project uses XcodeGen.

### Requirements

- macOS
- Xcode
- XcodeGen
- iOS SDK

### Generate project

```bash
xcodegen generate --spec project.yml
```

### Build

```bash
xcodebuild \
  -project gat0r.xcodeproj \
  -scheme gat0r \
  -configuration Release \
  -sdk iphoneos \
  CODE_SIGNING_ALLOWED=NO \
  build
```

GitHub Actions also provides an automated unsigned IPA build.

## Architecture

gat0r separates its application interface from its jailbreak implementation.

| File                   | Responsibility          |
| ---------------------- | ----------------------- |
| `AppDelegate.swift`    | Application lifecycle   |
| `ViewController.swift` | User interface          |
| `Jailbreak.swift`      | Jailbreak orchestration |
| `DeviceInfo.swift`     | Device compatibility    |
| `Logger.swift`         | Diagnostic logging      |

## Important

gat0r is currently experimental.

The application scaffold does not contain a working kernel exploit or privilege-escalation implementation. The jailbreak interface must not be interpreted as evidence of a successful jailbreak.

Do not use experimental exploit implementations on devices containing important data without appropriate backups.

## Exploit provenance

`engine/machswap2/` is the upstream source of
[PsychoTea/machswap2](https://github.com/PsychoTea/machswap2) — CVE-2019-6225,
iOS 11 – 12.1.2, A7 – A11. It ships offsets for four kernels only; the app
refuses to run where `get_offsets()` returns NULL rather than guessing.

Local patches, marked in the file:

- exported `gat0r_ourproc`, `gat0r_ourtask`, `gat0r_kernproc`
- `gat0r_keep_creds` — leaves the temporary kernel-credential swap in place so
  `setuid(0)` survives the return

Upstream carries no license file. It is vendored here for personal use with
provenance recorded; do not redistribute this repository as GPL-3 while that
is true.

## Philosophy

gat0r aims to provide an independent, modular, and maintainable alternative to legacy jailbreak projects.

**Independent development. Original implementation. Legacy iOS support.**

## License

License: GPL-3.0
