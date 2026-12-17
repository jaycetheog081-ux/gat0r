# Untether research — candidate classes for iOS 12

No search. Reasoning from the boot timeline on a rootful iOS 12 device
(A7–A11) after a semi-untethered jailbreak. The goal: a primitive that fires
on a normal reboot, with no host attached, before or outside AMFI.

## The constraint that shapes every idea

```
boot:  BootROM → iBSS → iBEC → LLB → iBoot → kernel → launchd → daemons
                         signature checks here        AMFI here
```

An untether needs code execution from storage at one of:

1. a boot-chain parser fed by NAND/NOR data (iBoot, LLB, device tree, img4),
2. the kernel parsing persistent data before userspace,
3. a boot-time root daemon parsing attacker-written **unsigned** data
   (plists, caches, fonts, preferences) — the only class that needs no new
   boot-chain bug,
4. launchd itself honouring attacker-written configuration.

Persistence is the easy half: after a rootful jailbreak you own the rootfs.
The hard half is that Apple-signed code is the only code AMFI runs.

## H1 — launchd honours a planted LaunchDaemon that runs a signed interpreter

Test (5 minutes, jailbroken device, before anything clever):

```bash
cat > /System/Library/LaunchDaemons/com.gat0r.probe.plist <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>Label</key><string>com.gat0r.probe</string>
  <key>ProgramArguments</key><array>
    <string>/bin/sh</string><string>-c</string>
    <string>id > /tmp/gat0r.probe 2>&1</string>
  </array>
  <key>RunAtLoad</key><true/>
</dict></plist>
EOF
chown root:wheel /System/Library/LaunchDaemons/com.gat0r.probe.plist
chmod 644 /System/Library/LaunchDaemons/com.gat0r.probe.plist
# reboot stock, no jailbreak, then check:
cat /tmp/gat0r.probe
```

- **File exists:** launchd will run a signed interpreter with attacker args
  at boot. That is a persistent root execution primitive. Next unknown: turn
  a shell script into memory-corruption code execution (a signed binary that
  loads a dylib via env: `DYLD_INSERT_LIBRARIES=... /usr/bin/…`; or a script
  that drives a memory-corruption bug in a daemon). Historically this class
  was closed by AMFI/env stripping — whether iOS 12 closes it is the test.
- **No file:** launchd validates daemon plists or the interpreter path; look
  at `launchd` strings for the check (path allowlist, `ProgramArguments`
  rules, `_TrackType`).

## H2 — a boot daemon parses our data with a memory bug

Every daemon that starts at boot reads *unsigned* files we can rewrite while
jailbroken. Bug in any of these parsers = code exec in that daemon's context;
machswap2 then runs from there. Attack surfaces, in order of "parsed before
any human touches the device":

| daemon / surface | file it reads at boot | why interesting |
|---|---|---|
| `cfprefsd` | every `*.plist` under `/var/mobile/Library/Preferences`, `/Library/Preferences` | BSD plist parser, runs as root for some domains, huge input space, runs before SpringBoard |
| `SpringBoard` | `com.apple.springboard.plist`, wallpaper caches, icon state | parses many small binary caches before lock screen |
| `backboardd` | backboard prefs, bootlogo state | starts earliest in userspace |
| `powerd` / `IOPM` | `com.apple.PowerManagement.plist` | root, reads at boot |
| `lockdownd` / `usbmuxd` | lockdown plists | root |
| `wifi`/`wifid` | `/Library/Preferences/SystemConfiguration/*` | root, parses at boot |
| font loading (`fontd`, `CoreText` in SpringBoard) | `/System/Library/Fonts/*` | fonts are unsigned data, complex parser |

Method: take each file format, plant a structurally mutated copy (valid
outer container, one field off-by-one / huge count / negative length), reboot,
read panic or crash log. A crash in a daemon at boot = a candidate; then
triage exploitability (which allocation, which write).

Most likely to yield first: a **binary plist** field with a length/size pair
the parser trusts (`bplist` offsets table, `CFData` length) — the parser is
old, C, and runs on our input before anyone is logged in.

## H3 — a kernel structure derived from rootfs data at mount

Kernel parses APFS metadata for the root volume at boot. With root you can
write raw blocks to the root volume; APFS checksums (Fletcher-64) are not
keyed, so a malformed-but-checksum-valid B-tree node or xattr is writable.
If the kernel's APFS reader corrupts memory on it, code execution happens in
kernel context before launchd — no AMFI in the path. This is the highest
ceiling and the highest effort: requires an APFS structural fuzzer and a
second device for panics.

## H4 — NVRAM variables consulted at boot

After jailbreak, `nvram` as root can set variables. Candidate keys that boot
code or early kernel reads *without* signature: regulator/region/Wi-Fi
calibration keys, `boot-args` (production gating?), `debug`. Test: set each
candidate to a malformed value from a jailbroken state, reboot, watch for a
different code path (panic in iBoot/kernel, or a value echoed in
`nvram -p`). A parser bug in iBoot's NVRAM handling is a real boot-chain
surface because NVRAM is plain storage it trusts.

## H5 — overlay / freeze the rootfs hash check with a crafted snapshot

If rootfs integrity is only checked for the *sealed* snapshot and mutable
files live in the data volume, then anything launchd reads from `/var` is
outside the seal. This supports H1/H2: focus on `/var`-resident config, not
`/System`.

## Order I'd work in

1. H1 — one reboot to learn whether the class is open at all.
2. H2 on `cfprefsd` and `SpringBoard` prefs — broad, tolerant of crashes,
   no boot-chain risk beyond a normal panic.
3. H3 APFS fuzzing only with spare hardware.

None of these is "found" yet. H1 is the cheapest signal: if launchd runs
`/bin/sh` from a planted plist at boot, the untether problem collapses to
"get code execution inside a root shell's reach", and that is a much smaller
research problem than a boot-chain bug.
