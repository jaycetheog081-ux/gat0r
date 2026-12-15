# Which bootstrap, and why

gat0r targets **iOS 11.0 – 11.4.1, rootful**. The bootstrap that matches that
target is the one from the iOS 11 jailbreak generation:

| bootstrap | target | notes |
|---|---|---|
| **Electra / CoolStar bootstrap** | iOS 11.0 – 11.3.1, 11.4.x | the canonical rootful set for this range; ships dpkg, apt, coreutils, launchctl |
| unc0ver bootstrap | iOS 11 – 14 | same family, packaged for unc0ver's flow |
| Procursus (Odysseyra1n) | iOS 12+ | newer layout, `usr/libexec` and `/var/jb` assumptions — do **not** mix with an 11 rootfs |

Use **one** of them. Mixing a Procursus tree into an Electra rootfs produces
missing-but-present libraries and a boot loop you will spend a night on.

## What the tarball gives you

`bootstrap.tar` (ustar, uncompressed) lays down:

```text
/usr/bin/{dpkg,apt,apt-get,sh,bash...,tar,gzip,xz}
/usr/lib/dpkg, /var/lib/dpkg, /var/lib/apt
/usr/libexec/cydia, /udbin, /usr/sbin/ldrestart, /usr/bin/uicache
```

That is the floor. It does **not** include a package manager UI, a tweak
runtime, or anything tweaks expect.

## What gat0r installs on top

`bootstrap/packages.txt` is read at run time, one package per line:

- **Sileo** — package manager (Zebra/Cydia/Melder are drop-in swaps; change the first line).
- **mobilesubstrate** — Substrate is what iOS 11 tweaks link against. `substitute` and `libhooker` also work; comment one, uncomment another.
- **preferenceloader, applist, rocketbootstrap** — required by most tweaks in the wild.
- **uikittools** — `uicache`, `ldrestart`, `sbreload`.
- **bash, coreutils, curl, rsync, zip/unzip** — a usable shell.

## Three ways to get the files onto the device

**1. Bundle them in the app (offline).** Put `bootstrap.tar` and every `.deb`
you want into `Documents/bootstrap/`. gat0r installs debs in alphabetical
order, so prefix when order matters (`00-…deb`, `01-…deb`).

**2. Let APT fetch them (network).** Put only `bootstrap.tar` and
`packages.txt` in place. After extraction gat0r runs `apt-get -y install` for
each manifest line; the bootstrap's own sources must be reachable.

**3. Semtethered hybrid.** Bundle the small essentials, let APT pull the rest.
This is what the current stage order does if a `.deb` matching a manifest line
is present: it installs locally, otherwise it falls back to APT.

## Order of operations gat0r enforces

```text
remount / read-write
extract bootstrap.tar over /
dpkg -i bundled debs (alphabetical)
apt-get -y install <packages.txt>       (skips what dpkg -s already reports)
uicache -a ; ldrestart
```

A failure at any line stops the chain and reports the errno. `EROFS` on
remount means the build needs kernel patches before the rootfs will open —
nothing downstream can fix that.
