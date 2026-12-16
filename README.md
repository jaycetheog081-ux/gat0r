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
- [x] Rootful bootstrap installation — `post.c` extracts `bootstrap.tar` over `/`
- [x] Package manager integration — installs the first `.deb` found (Sileo)
- [ ] Remount on every build — needs the per-build kernel patches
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

## Supported devices and builds

| SoC | iOS 11.0 – 11.3.x | iOS 11.4.x |
|---|---|---|
| A7 (5s) | offsets needed | **works** (upstream entry) |
| A8 – A11 | offsets needed | **works** (prefix match on `xnu-4570.70.24`) |

The exploit itself (CVE-2019-6225) is not SoC-specific; the *offsets* are
per-kernel-build. A build without an offsets entry is refused, not guessed.
Deriving one means reading ten values out of that build's kernelcache — the
comments in `engine/machswap2/offsets.h` name each one.

iOS 12.1.x entries exist upstream and are marked unsupported: outside range.

## Bootstrap and package manager

The post-exploitation stages expect two files in the app's Documents:

```text
Documents/bootstrap/bootstrap.tar     rootful bootstrap, ustar, uncompressed
Documents/bootstrap/packages.txt      package manifest (see bootstrap/)
Documents/bootstrap/*.deb             optional offline debs, installed in order
```

`bootstrap/README.md` covers which tarball to use (CoolStar's for iOS 11) and
the manifest that goes with it.

`gtr_post_stage()` then runs, in order: remount `/` read-write, extract the
tarball over `/`, `dpkg -i sileo.deb`. Each stage prints its own result; a
failure stops the chain and says why (usually `EROFS` on a build that needs
kernel patches before the remount can succeed).

Package manager: **chosen in the app** — Cydia, Sileo, Zebra, Melder, any
combination. Each ticked one is installed by name through APT after the
bootstrap; the selection is stored in UserDefaults.

Root password: the field under the chips is the `su` password (default
`alpine`). It rewrites the hash in `/etc/master.passwd`, keeping the original
at `/var/lib/gat0r/passwd.bak`.

## Package names

| manager | APT names tried, in order |
|---|---|
| Sileo | `org.coolstar.sileo` (confirmed on repo.getsileo.app), then `sileo` |
| Zebra | `zebra`, `xyz.willy.zebra`, `org.zebra` |
| Cydia | `cydia`, `org.saurik.cydia` |
| Melder | `melder`, `org.melder`, `com.melder` |

Only Sileo's id was confirmed from a live repo index in this environment; the
others fall through the candidate list and log which name resolved or that
none did. Bundle a `.deb` locally and it is used before APT is consulted.

## Bundled package manager debs

`bootstrap/debs/` now carries them, so they install offline and before APT is
consulted (prefix controls order):

| file | package | sourced from |
|---|---|---|
| `00-lz4_1.7.5-1.deb` | lz4 | repo.getsileo.app/pool |
| `01-libzstd1_1.5.0.deb` | libzstd1 | repo.getsileo.app/pool |
| `02-cydia_1.1.41.deb` | cydia 1.1.41 | apt.bingner.com/debs/1443.00 |
| `03-zebra_1.1.36.deb` | xyz.willy.zebra 1.1.36 | getzbra.com/repo/pool |
| `04-sileo_2.5.1.deb` | org.coolstar.sileo 2.5.1 | repo.getsileo.app/pool |

Melder was dropped from the UI and the candidate table.

Notes: all are `iphoneos-arm`; arm64e devices run the arm slice. Sileo 2.5.1
declares `org.swift.libswift (>=5.0)` for iOS 11 and the deb does not embed
Swift, so `apt-get -f install` runs right after the bundled debs to settle it
if the bootstrap repos carry libswift. Cydia pulls `cydia-lproj` and friends
the same way.

## Restore, bootstrap and password notes

- bootstrap.tar may be plain ustar or gzip; xz is refused with a named error
  instead of half-extracting. Hardlinks and prefix long names are handled.
- Overwritten files are backed up under `/var/lib/gat0r/overwritten` and put
  back by restore; packages installed by gat0r are purged while dpkg is still
  present; `/etc/master.passwd` is reverted from `passwd.bak`.
- Password hash: SHA-512 crypt when libc and the bootstrap's `passwd` binary
  both know `$6$`, otherwise DES. The chosen scheme is printed in the log.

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
