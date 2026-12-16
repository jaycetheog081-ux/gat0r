// language: C, file: post.c, target: iOS 11, clang
//
// Stages after tfp0. They assume root (the bridge keeps the credential swap)
// and report rather than guess: a remount returning EROFS is a fact, and the
// chain stops there with that errno.

#include "post.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <time.h>
#include <zlib.h>

extern char **environ;

#define DEB_MAX 64

/* Written to as the tarball is extracted, read back by restore. */
static char g_manifest_path[512];
static bool copy_file(const char *from, const char *to);
int gtr_install_tweak_runtime(char *msg, size_t cap);

static void append(char *buf, size_t cap, const char *fmt, ...) {
    size_t len = strlen(buf);
    if (len >= cap - 1) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf + len, cap - len, fmt, ap);
    va_end(ap);
}

/* ------------------------------------------------------------------ root */

bool gtr_remount_rootfs(void) {
    if (getuid() != 0) { errno = EPERM; return false; }
    struct statfs sfs;
    if (statfs("/", &sfs) != 0) return false;
    if ((sfs.f_flags & MNT_RDONLY) == 0) return true;
    sfs.f_flags &= ~MNT_RDONLY;
    return mount("apfs", "/", MNT_UPDATE, &sfs) == 0;
}

/* ----------------------------------------------------------------- spawn */

static int run(char *const argv[]) {
    pid_t pid = 0;
    int status = 0;
    int rc = posix_spawn(&pid, argv[0], NULL, NULL, argv, environ);
    if (rc != 0) return -1;
    if (waitpid(pid, &status, 0) < 0) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int run_quiet(char *const argv[]) {
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    pid_t pid = 0;
    int status = 0;
    int rc = posix_spawn(&pid, argv[0], &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    if (rc != 0) return -1;
    if (waitpid(pid, &status, 0) < 0) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void record_package(const char *name) {
    mkdir("/var/lib/gat0r", 0755);
    FILE *f = fopen("/var/lib/gat0r/packages.installed", "a");
    if (f) { fprintf(f, "%s\n", name); fclose(f); }
}

static const char *tool(const char *a, const char *b);

/* dpkg-query -W -f '${Package}\n' > path */
static int dump_pkgs(const char *path) {
    const char *q = tool("/usr/bin/dpkg-query", "/bin/dpkg-query");
    if (!q) return -1;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, path,
                                     O_WRONLY | O_CREAT | O_TRUNC, 0644);
    pid_t pid = 0; int st = 0;
    char *argv[] = { (char *)q, "-W", "-f", "${Package}\n", NULL };
    int rc = posix_spawn(&pid, q, &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    if (rc != 0) return -1;
    if (waitpid(pid, &st, 0) < 0) return -1;
    return WIFEXITED(st) && WEXITSTATUS(st) == 0 ? 0 : -1;
}

static bool in_list(const char *path, const char *name) {
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[160];
    bool hit = false;
    while (fgets(line, sizeof line, f)) {
        size_t l = strlen(line);
        while (l && (line[l-1] == '\n' || line[l-1] == '\r')) line[--l] = 0;
        if (!strcmp(line, name)) { hit = true; break; }
    }
    fclose(f);
    return hit;
}

/* Records every package present after but not before (bundled debs included). */
static void record_pkg_diff(const char *before, const char *after) {
    FILE *f = fopen(after, "r");
    if (!f) return;
    char line[160];
    while (fgets(line, sizeof line, f)) {
        size_t l = strlen(line);
        while (l && (line[l-1] == '\n' || line[l-1] == '\r')) line[--l] = 0;
        if (!l) continue;
        if (!in_list(before, line)) record_package(line);
    }
    fclose(f);
}

static const char *tool(const char *a, const char *b) {
    if (access(a, X_OK) == 0) return a;
    if (access(b, X_OK) == 0) return b;
    return NULL;
}

/* ------------------------------------------------------------------- tar */

static int mkpath(const char *path) {
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p != '/') continue;
        *p = '\0';
        if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
        *p = '/';
    }
    return 0;
}

static bool safe_entry(const char *name) {
    if (!name[0]) return false;
    if (name[0] == '/') return false;
    if (strstr(name, "..")) return false;
    return true;
}

static unsigned long long octal(const char *field, size_t n) {
    unsigned long long v = 0;
    for (size_t i = 0; i < n; i++) {
        char c = field[i];
        if (c >= '0' && c <= '7') v = v * 8 + (unsigned long long)(c - '0');
        else if (c == ' ' || c == '\0') break;
    }
    return v;
}

static char g_tar_error[160];
const char *gtr_tar_error(void) { return g_tar_error; }

/* Detects gzip/xz, decompresses gzip via zlib, refuses xz loudly. */
static const char *prepare_tar(const char *tapath, char *out, size_t cap) {
    snprintf(out, cap, "%s", tapath);
    g_tar_error[0] = '\0';
    FILE *probe = fopen(tapath, "rb");
    if (!probe) { snprintf(g_tar_error, sizeof g_tar_error, "cannot open"); return NULL; }
    unsigned char m[6] = { 0 };
    size_t n = fread(m, 1, 6, probe);
    fclose(probe);
    (void)n;
    bool gz = (m[0] == 0x1f && m[1] == 0x8b);
    bool xz = (m[0] == 0xfd && m[1] == 0x37 && m[2] == 0x7a && m[3] == 0x58 && m[4] == 0x5a && m[5] == 0x00);
    if (xz) {
        snprintf(g_tar_error, sizeof g_tar_error, "xz-compressed bootstrap.tar is not supported; repack as .tar or .tar.gz");
        return NULL;
    }
    if (!gz) return tapath;

    mkdir("/var/lib/gat0r", 0755);
    char gun[512];
    snprintf(gun, sizeof gun, "/var/lib/gat0r/bootstrap.ungz");
    gzFile in = gzopen(tapath, "rb");
    if (!in) { snprintf(g_tar_error, sizeof g_tar_error, "gzopen failed"); return NULL; }
    FILE *fo = fopen(gun, "wb");
    if (!fo) { gzclose(in); snprintf(g_tar_error, sizeof g_tar_error, "cannot write %s", gun); return NULL; }
    char buf[16384];
    int r;
    while ((r = gzread(in, buf, sizeof buf)) > 0) fwrite(buf, 1, (size_t)r, fo);
    bool bad = (r < 0);
    fclose(fo);
    gzclose(in);
    if (bad) { snprintf(g_tar_error, sizeof g_tar_error, "gzread failed"); return NULL; }
    snprintf(out, cap, "%s", gun);
    return out;
}

bool gtr_extract_tar(const char *tarpath, const char *dest) {
    char prepared[512];
    const char *src = prepare_tar(tarpath, prepared, sizeof prepared);
    if (!src) return false;
    FILE *f = fopen(src, "rb");
    if (!f) { snprintf(g_tar_error, sizeof g_tar_error, "cannot open prepared tar"); return false; }

    unsigned char hdr[512];
    bool ok = true;
    while (fread(hdr, 1, 512, f) == 512) {
        bool zero = true;
        for (int i = 0; i < 512; i++) if (hdr[i]) { zero = false; break; }
        if (zero) break;

        char name[256] = { 0 }, prefix[156] = { 0 }, linkname[101] = { 0 };
        memcpy(name, hdr, 100);
        memcpy(prefix, hdr + 345, 155);
        memcpy(linkname, hdr + 157, 100);
        unsigned long long size = octal((char *)hdr + 124, 12);
        char type = (char)hdr[156];
        mode_t mode = (mode_t)octal((char *)hdr + 100, 8) & 07777;

        char rel[512];
        if (prefix[0]) snprintf(rel, sizeof rel, "%s/%s", prefix, name);
        else snprintf(rel, sizeof rel, "%s", name);

        bool consumed = false;
        if (!safe_entry(rel)) {
            if (fseeko(f, (off_t)((size + 511) & ~511ULL), SEEK_CUR) != 0) break;
            continue;
        }

        char full[1024];
        snprintf(full, sizeof full, "%s/%s", dest, rel);

        if (g_manifest_path[0]) {
            FILE *mf = fopen(g_manifest_path, "a");
            if (mf) { fprintf(mf, "%s\n", full); fclose(mf); }
        }

        if (type == '5') {
            if (mkpath(full) != 0 ||
                (mkdir(full, mode ? mode : 0755) != 0 && errno != EEXIST)) ok = false;
        } else if (type == '2') {
            unlink(full);
            if (symlink(linkname, full) != 0) ok = false;
        } else if (type == '1') {
            char target[1024];
            snprintf(target, sizeof target, "%s/%s", dest, linkname);
            unlink(full);
            if (link(target, full) != 0) { ok = false; }
        } else if (type == '0' || type == '\0') {
            mkpath(full);
            consumed = true;
            /* if something already lives at this path, keep it for restore */
            if (access(full, F_OK) == 0) {
                char backup[600];
                mkdir("/var/lib/gat0r/overwritten", 0700);
                static int seq = 0;
                snprintf(backup, sizeof backup, "/var/lib/gat0r/overwritten/%u_%d.bak", (unsigned)time(NULL), seq++);
                if (copy_file(full, backup)) {
                    FILE *mf = fopen("/var/lib/gat0r/restore.map", "a");
                    if (mf) { fprintf(mf, "%s\t%s\n", full, backup); fclose(mf); }
                }
            }
            FILE *out = fopen(full, "wb");
            if (!out) { ok = false; }
            else {
                unsigned long long left = size;
                unsigned char buf[4096];
                while (left > 0) {
                    size_t want = left > sizeof buf ? sizeof buf : (size_t)left;
                    size_t got = fread(buf, 1, want, f);
                    if (got == 0) { ok = false; break; }
                    fwrite(buf, 1, got, out);
                    left -= got;
                }
                fclose(out);
                chmod(full, mode ? mode : 0644);
            }
        }

        off_t skip;
        if (consumed) skip = (off_t)((512 - (size % 512)) % 512);
        else skip = (off_t)((size + 511) & ~511ULL);
        if (skip > 0 && fseeko(f, skip, SEEK_CUR) != 0) break;
    }
    fclose(f);
    return ok;
}

/* --------------------------------------------------------------- packages */

int gtr_install_package(const char *debpath) {
    const char *dpkg = tool("/usr/bin/dpkg", "/bin/dpkg");
    if (!dpkg) { errno = ENOENT; return -1; }
    char *argv[] = { (char *)dpkg, "-i", (char *)debpath, NULL };
    return run(argv);
}

static int cmp_str(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* Installs every .deb in `dir`, alphabetically, so 00-… runs before 01-…. */
static int install_bundled_debs(const char *dir, char *msg, size_t cap) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    const char *names[DEB_MAX];
    size_t n = 0;
    struct dirent *e;
    while ((e = readdir(d)) && n < DEB_MAX) {
        size_t l = strlen(e->d_name);
        if (l < 5 || strcmp(e->d_name + l - 4, ".deb") != 0) continue;
        names[n++] = strdup(e->d_name);
    }
    closedir(d);
    if (n == 0) return 0;

    qsort(names, n, sizeof names[0], cmp_str);
    int installed = 0;
    for (size_t i = 0; i < n; i++) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", dir, names[i]);
        int rc = gtr_install_package(path);
        append(msg, cap, "  deb %-32s %s\n", names[i], rc == 0 ? "ok" : "failed");
        if (rc == 0) installed++;
        free((void *)names[i]);
    }
    return installed;
}

/* dpkg -s <pkg> == 0 means present; otherwise apt/dpkg installs it. */
static bool package_present(const char *pkg) {
    const char *dpkg = tool("/usr/bin/dpkg", "/bin/dpkg");
    if (!dpkg) return false;
    char *argv[] = { (char *)dpkg, "-s", (char *)pkg, NULL };
    return run_quiet(argv) == 0;
}

static int install_manifest(const char *dir, char *msg, size_t cap) {
    char path[1024];
    snprintf(path, sizeof path, "%s/packages.txt", dir);
    FILE *f = fopen(path, "r");
    if (!f) {
        append(msg, cap, "  manifest: none (%s)\n", path);
        return 0;
    }

    const char *apt = tool("/usr/bin/apt-get", "/bin/apt-get");
    char line[256];
    int ok = 0, failed = 0;
    while (fgets(line, sizeof line, f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        size_t l = strlen(p);
        while (l && (p[l - 1] == '\n' || p[l - 1] == '\r' || p[l - 1] == ' ')) p[--l] = '\0';
        if (!l || *p == '#') continue;

        if (package_present(p)) {
            append(msg, cap, "  pkg %-24s present\n", p);
            ok++;
            continue;
        }
        int rc = -1;
        if (apt) {
            char *argv[] = { (char *)apt, "-y", "install", p, NULL };
            rc = run_quiet(argv);
        }
        append(msg, cap, "  pkg %-24s %s\n", p, rc == 0 ? "installed" : "failed");
        if (rc == 0) { ok++; record_package(p); } else failed++;
    }
    fclose(f);
    if (failed) append(msg, cap, "  manifest: %d installed, %d failed\n", ok, failed);
    return ok;
}

/* ---------------------------------------------------------------- driver */

static const char *find_file(const char *dir, const char *suffix, char *out, size_t cap) {
    DIR *d = opendir(dir);
    if (!d) return NULL;
    struct dirent *e;
    while ((e = readdir(d))) {
        size_t n = strlen(e->d_name), w = strlen(suffix);
        if (n >= w && strcmp(e->d_name + n - w, suffix) == 0) {
            snprintf(out, cap, "%s/%s", dir, e->d_name);
            closedir(d);
            return out;
        }
    }
    closedir(d);
    return NULL;
}

const char *gtr_post_text(const GTRPostResult *r) {
    return r ? r->message : "";
}

GTRPostResult gtr_post_stage(const char *dir) {
    GTRPostResult r;
    memset(&r, 0, sizeof r);
    append(r.message, sizeof r.message, "POST-EXPLOIT\n------------\n");

    r.remount = gtr_remount_rootfs();
    append(r.message, sizeof r.message, "remount: %s%s\n",
           r.remount ? "ok" : "failed ", r.remount ? "" : strerror(errno));
    if (!r.remount) {
        append(r.message, sizeof r.message,
               "rootfs read-only; bootstrap skipped. This build needs kernel patches first.\n");
        return r;
    }

    dump_pkgs("/var/lib/gat0r/pkgs.before");

    char tar[1024];
    if (!find_file(dir, ".tar", tar, sizeof tar)) {
        append(r.message, sizeof r.message,
               "bootstrap: no .tar in %s (drop bootstrap.tar there)\n", dir);
        return r;
    }
    mkdir("/var/lib/gat0r", 0755);
    snprintf(g_manifest_path, sizeof g_manifest_path, "/var/lib/gat0r/bootstrap.files");
    r.bootstrap = gtr_extract_tar(tar, "/");
    g_manifest_path[0] = '\0';
    append(r.message, sizeof r.message, "bootstrap: %s%s%s\n", r.bootstrap ? "extracted" : "failed",
           (!r.bootstrap && gtr_tar_error()[0]) ? " — " : "",
           (!r.bootstrap && gtr_tar_error()[0]) ? gtr_tar_error() : "");
    if (r.bootstrap) {
        /* gzip copy is an intermediate artifact */
        unlink("/var/lib/gat0r/bootstrap.ungz");
    }

    if (!r.bootstrap) {
        append(r.message, sizeof r.message, "stopping: nothing to install packages into\n");
        return r;
    }

    append(r.message, sizeof r.message, "bundled debs:\n");
    int bundled = install_bundled_debs(dir, r.message, sizeof r.message);
    {
        char sub[1024];
        snprintf(sub, sizeof sub, "%s/debs", dir);
        bundled += install_bundled_debs(sub, r.message, sizeof r.message);
    }
    /* bundled packages may want deps the bootstrap repos know (e.g. libswift
       for Sileo on iOS 11); let APT settle them before the manifest step. */
    {
        const char *aptf = tool("/usr/bin/apt-get", "/bin/apt-get");
        if (aptf) {
            char *argv[] = { (char *)aptf, "-y", "-f", "install", NULL };
            int frc = run_quiet(argv);
            append(r.message, sizeof r.message, "apt -f: %s\n", frc == 0 ? "ok" : "incomplete");
        }
    }

    append(r.message, sizeof r.message, "manifest:\n");
    int from_manifest = install_manifest(dir, r.message, sizeof r.message);

    /* an injection runtime is what makes installed tweaks live */
    append(r.message, sizeof r.message, "tweak runtime:\n");
    gtr_install_tweak_runtime(r.message, sizeof r.message);

    dump_pkgs("/var/lib/gat0r/pkgs.after");
    record_pkg_diff("/var/lib/gat0r/pkgs.before", "/var/lib/gat0r/pkgs.after");
    unlink("/var/lib/gat0r/pkgs.before");
    unlink("/var/lib/gat0r/pkgs.after");

    r.packages = (bundled + from_manifest) > 0;
    append(r.message, sizeof r.message, "packages: %d installed\n", bundled + from_manifest);

    const char *uicache = tool("/usr/bin/uicache", "/bin/uicache");
    if (uicache) { char *argv[] = { (char *)uicache, "-a", NULL }; run(argv); }
    const char *ldrestart = tool("/usr/bin/ldrestart", "/usr/sbin/ldrestart");
    if (ldrestart) { char *argv[] = { (char *)ldrestart, NULL }; run(argv); }

    append(r.message, sizeof r.message, "refreshed: %s%s\n",
           uicache ? "uicache" : "no uicache",
           ldrestart ? " + ldrestart" : "");
    return r;
}
/* --------------------------------------------------------------- bootlogo */

static const char *kLogoPaths[] = {
    "/System/Library/PrivateFrameworks/ProgressUI.framework/apple-logo.png",
    "/System/Library/PrivateFrameworks/ProgressUI.framework/apple-logo@2x.png",
    "/System/Library/PrivateFrameworks/ProgressUI.framework/apple-logo@3x.png",
    "/System/Library/CoreServices/SpringBoard.app/apple-logo.png",
    "/System/Library/CoreServices/apple-logo.png",
    NULL
};

static bool copy_file(const char *from, const char *to) {
    FILE *in = fopen(from, "rb");
    if (!in) return false;
    FILE *out = fopen(to, "wb");
    if (!out) { fclose(in); return false; }
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
    fclose(in);
    fclose(out);
    return true;
}

/* Replaces the boot logo wherever this build keeps it, backing up originals
 * under /var/lib/gat0r/bootlogo so restore can put them back. */
int gtr_apply_bootlogo(const char *png, char *msg, size_t cap) {
    if (access(png, R_OK) != 0) {
        append(msg, cap, "bootlogo: %s missing\n", png);
        return 0;
    }
    mkdir("/var/lib/gat0r/bootlogo", 0755);
    char map[512];
    snprintf(map, sizeof map, "/var/lib/gat0r/bootlogo.map");
    int replaced = 0;
    for (int i = 0; kLogoPaths[i]; i++) {
        if (access(kLogoPaths[i], F_OK) != 0) continue;
        char backup[600];
        snprintf(backup, sizeof backup, "/var/lib/gat0r/bootlogo/%d.img", i);
        if (copy_file(kLogoPaths[i], backup)) {
            FILE *mf = fopen(map, "a");
            if (mf) { fprintf(mf, "%s\t%s\n", kLogoPaths[i], backup); fclose(mf); }
        }
        if (copy_file(png, kLogoPaths[i])) {
            append(msg, cap, "bootlogo: replaced %s\n", kLogoPaths[i]);
            replaced++;
        }
    }
    if (!replaced)
        append(msg, cap, "bootlogo: no known apple-logo path on this build\n");
    return replaced;
}

/* ---------------------------------------------------------------- restore */

static int cmp_desc(const void *a, const void *b) {
    return -strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* Deletes exactly what the bootstrap manifest lists, then puts the original 
 * boot logo files back. Nothing outside the manifest is touched. */
static void restore_overwritten(char *msg, size_t cap, int *removed) {
    FILE *map = fopen("/var/lib/gat0r/restore.map", "r");
    if (!map) return;
    char target[512], backup[600];
    while (fscanf(map, "%511s\t%599s", target, backup) == 2) {
        if (copy_file(backup, target)) (*removed)++;
        unlink(backup);
    }
    fclose(map);
    unlink("/var/lib/gat0r/restore.map");
    rmdir("/var/lib/gat0r/overwritten");
}

bool gtr_restore_rootfs(char *msg, size_t cap) {
    int removed = 0, failed = 0;

    /* 1. purge packages we installed, while dpkg still exists */
    const char *dpkg = tool("/usr/bin/dpkg", "/bin/dpkg");
    FILE *pl = fopen("/var/lib/gat0r/packages.installed", "r");
    int purged = 0;
    if (pl && dpkg) {
        char names[512][128];
        int n = 0;
        while (n < 512 && fgets(names[n], sizeof names[0], pl)) {
            size_t l = strlen(names[n]);
            while (l && (names[n][l-1] == '\n' || names[n][l-1] == '\r')) names[n][--l] = 0;
            if (l) n++;
        }
        for (int i = n - 1; i >= 0; i--) {
            char *argv[] = { (char *)dpkg, "--purge", names[i], NULL };
            if (run_quiet(argv) == 0) purged++;
        }
    }
    if (pl) fclose(pl);
    unlink("/var/lib/gat0r/packages.installed");
    append(msg, cap, "  packages purged: %d\n", purged);

    /* 2. delete what the tarball placed */
    FILE *mf = fopen("/var/lib/gat0r/bootstrap.files", "r");
    if (mf) {
        char *lines[8192];
        size_t n = 0;
        char line[1024];
        while (fgets(line, sizeof line, mf) && n < 8192) {
            size_t l = strlen(line);
            while (l && (line[l-1] == '\n' || line[l-1] == '\r')) line[--l] = 0;
            if (l) lines[n++] = strdup(line);
        }
        fclose(mf);
        qsort(lines, n, sizeof lines[0], cmp_desc);
        for (size_t i = 0; i < n; i++) {
            if (unlink(lines[i]) == 0 || rmdir(lines[i]) == 0) removed++;
            else failed++;
            free(lines[i]);
        }
        unlink("/var/lib/gat0r/bootstrap.files");
    }

    /* 3. put back anything the tarball overwrote */
    restore_overwritten(msg, cap, &removed);

    /* 4. revert the root password change */
    if (access("/var/lib/gat0r/passwd.bak", F_OK) == 0) {
        if (copy_file("/var/lib/gat0r/passwd.bak", "/etc/master.passwd")) {
            append(msg, cap, "  password: reverted\n");
        }
        unlink("/var/lib/gat0r/passwd.bak");
    }

    /* 5. restore boot logos */
    FILE *map = fopen("/var/lib/gat0r/bootlogo.map", "r");
    if (map) {
        char target[512], backup[600];
        while (fscanf(map, "%511s\t%599s", target, backup) == 2) {
            if (copy_file(backup, target)) removed++;
            unlink(backup);
        }
        fclose(map);
    }
    unlink("/var/lib/gat0r/bootlogo.map");
    rmdir("/var/lib/gat0r/bootlogo");

    const char *uicache = tool("/usr/bin/uicache", "/bin/uicache");
    if (uicache) { char *argv[] = { (char *)uicache, "-a", NULL }; run(argv); }
    const char *ldrestart = tool("/usr/bin/ldrestart", "/usr/sbin/ldrestart");
    if (ldrestart) { char *argv[] = { (char *)ldrestart, NULL }; run(argv); }

    append(msg, cap, "restore: %d entries removed, %d skipped\n", removed, failed);
    return failed == 0;
}


/* ------------------------------------------------------- package managers */

int gtr_install_pms(const char *csv, char *msg, size_t cap) {
    if (!csv || !*csv) return 0;
    const char *apt = tool("/usr/bin/apt-get", "/bin/apt-get");
    if (!apt) {
        append(msg, cap, "  package managers: apt-get missing (bootstrap first)\n");
        return 0;
    }
    /* Package names confirmed against the vendor repositories where possible.
     * Sileo: org.coolstar.sileo on repo.getsileo.app. The others are tried by
     * their common names, first one that apt accepts wins. */
    struct pm { const char *id; const char *names[4]; } pms[] = {
        { "sileo",  { "org.coolstar.sileo", "sileo", NULL, NULL } },
        { "zebra",  { "zebra", "xyz.willy.zebra", "org.zebra", NULL } },
        { "cydia",  { "cydia", "org.saurik.cydia", NULL, NULL } },
        { NULL, { NULL, NULL, NULL, NULL } }
    };
    char copy[256];
    snprintf(copy, sizeof copy, "%s", csv);
    int ok = 0;
    char *save = NULL;
    for (char *wanted = strtok_r(copy, ",", &save); wanted;
         wanted = strtok_r(NULL, ",", &save)) {
        while (*wanted == ' ') wanted++;
        char *e = wanted + strlen(wanted);
        while (e > wanted && e[-1] == ' ') *--e = '\0';
        if (!*wanted) continue;
        struct pm *m = NULL;
        for (int i = 0; pms[i].id; i++) if (!strcmp(pms[i].id, wanted)) { m = &pms[i]; break; }
        if (!m) { append(msg, cap, "  pm  %-16s unknown id\n", wanted); continue; }

        bool done = false;
        for (int k = 0; m->names[k] && !done; k++) {
            const char *nm = m->names[k];
            if (package_present(nm)) {
                append(msg, cap, "  pm  %-16s present (%s)\n", wanted, nm);
                record_package(nm);
                ok++; done = true; break;
            }
            char *argv[] = { (char *)apt, "-y", "install", (char *)nm, NULL };
            if (run_quiet(argv) == 0) {
                append(msg, cap, "  pm  %-16s installed (%s)\n", wanted, nm);
                record_package(nm);
                ok++; done = true;
            }
        }
        if (!done) append(msg, cap, "  pm  %-16s failed: no candidate name resolved\n", wanted);
    }
    return ok;
}

/* ------------------------------------------------------- tweak runtime */

/* Makes sure an injection runtime exists; the bootstrap normally ships one,
 * otherwise install the first candidate APT knows. */
int gtr_install_tweak_runtime(char *msg, size_t cap) {
    static const char *cands[] = { "substitute", "mobilesubstrate", "libhooker", "ellekit", NULL };
    const char *apt = tool("/usr/bin/apt-get", "/bin/apt-get");
    for (int i = 0; cands[i]; i++) {
        if (package_present(cands[i])) {
            append(msg, cap, "  tweak runtime: %s present\n", cands[i]);
            return 1;
        }
    }
    if (!apt) {
        append(msg, cap, "  tweak runtime: none installed and apt-get missing\n");
        return 0;
    }
    for (int i = 0; cands[i]; i++) {
        char *argv[] = { (char *)apt, "-y", "install", (char *)cands[i], NULL };
        if (run_quiet(argv) == 0) {
            append(msg, cap, "  tweak runtime: %s installed\n", cands[i]);
            record_package(cands[i]);
            return 1;
        }
    }
    append(msg, cap, "  tweak runtime: no candidate could be installed\n");
    return 0;
}

/* ------------------------------------------------------------- password */

/* /etc/master.passwd: name:password:uid:gid:class:change:expire:gecos:home:shell */
bool gtr_set_password(const char *user, const char *password, char *msg, size_t cap) {
    if (!user || !*user || !password || !*password) return false;
    const char *path = "/etc/master.passwd";
    FILE *in = fopen(path, "r");
    if (!in) {
        append(msg, cap, "  password: %s unreadable (%s)\n", path, strerror(errno));
        return false;
    }
    mkdir("/var/lib/gat0r", 0755);
    if (access("/var/lib/gat0r/passwd.bak", F_OK) != 0) {
        copy_file(path, "/var/lib/gat0r/passwd.bak");
    }

    /* Which hash format? If this libc can produce SHA-512 crypt ($6$) and the
     * bootstrap's passwd binary knows about it (or isn't installed yet), use
     * SHA-512; otherwise fall back to DES, which every iOS 11 passwd accepts. */
    static const char salt_chars[] =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789./";
    unsigned seed = (unsigned)time(NULL) ^ (unsigned)getpid();
    char probe_salt[40];
    snprintf(probe_salt, sizeof probe_salt, "$6$gtrprobe$");
    char *probe = crypt(password, probe_salt);
    bool libc_sha512 = probe && strncmp(probe, "$6$", 3) == 0;

    bool passwd_knows_sha512 = true;
    const char *pwbin = tool("/usr/bin/passwd", "/bin/passwd");
    if (pwbin) {
        passwd_knows_sha512 = false;
        FILE *pf = fopen(pwbin, "rb");
        if (pf) {
            char hay[65536];
            size_t n = fread(hay, 1, sizeof hay, pf);
            fclose(pf);
            for (size_t i = 0; i + 3 <= n; i++)
                if (!memcmp(hay + i, "$6$", 3)) { passwd_knows_sha512 = true; break; }
        }
    }

    char salt[48];
    if (libc_sha512 && passwd_knows_sha512) {
        char s[17];
        for (int i = 0; i < 16; i++) s[i] = salt_chars[(seed >> (i % 4)) * 7 + (unsigned)i * 13 & 63];
        s[16] = 0;
        snprintf(salt, sizeof salt, "$6$%s$", s);
    } else {
        salt[0] = salt_chars[seed % 64];
        salt[1] = salt_chars[(seed / 64) % 64];
        salt[2] = 0;
    }
    char *hash = crypt(password, salt);
    if (!hash || hash[0] == '*') {
        fclose(in);
        append(msg, cap, "  password: crypt failed\n");
        return false;
    }
    append(msg, cap, "  password: scheme %s\n",
           strncmp(hash, "$6$", 3) == 0 ? "sha512" : "des");

    char tmp[] = "/etc/master.passwd.gtr.XXXXXX";
    int tfd = mkstemp(tmp);
    if (tfd < 0) { fclose(in); return false; }
    FILE *out = fdopen(tfd, "w");
    char line[1024];
    size_t ulen = strlen(user);
    bool hit = false;
    while (fgets(line, sizeof line, in)) {
        if (!hit && strncmp(line, user, ulen) == 0 && line[ulen] == ':') {
            char *p1 = strchr(line, ':') + 1;
            char *p2 = strchr(p1, ':');
            if (p2) {
                fprintf(out, "%.*s%s%s", (int)(p1 - line), line, hash, p2);
                hit = true;
                continue;
            }
        }
        fputs(line, out);
    }
    fclose(in);
    fclose(out);
    if (!hit) { unlink(tmp); append(msg, cap, "  password: no %s entry\n", user); return false; }
    chmod(tmp, 0600);
    if (rename(tmp, path) != 0) { unlink(tmp); return false; }
    append(msg, cap, "  password: %s updated (hash %s…)\n", user, hash);
    return true;
}

/* ------------------------------------------------------------------ state */

bool gtr_state_read(const char *path) {
    return access(path, F_OK) == 0;
}

void gtr_state_write(const char *path, bool jailed) {
    if (jailed) {
        FILE *f = fopen(path, "w");
        if (f) { fputs("jailbroken\n", f); fclose(f); }
    } else {
        unlink(path);
    }
}
