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

extern char **environ;

#define DEB_MAX 64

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

bool gtr_extract_tar(const char *tarpath, const char *dest) {
    FILE *f = fopen(tarpath, "rb");
    if (!f) return false;

    unsigned char hdr[512];
    bool ok = true;
    while (fread(hdr, 1, 512, f) == 512) {
        bool zero = true;
        for (int i = 0; i < 512; i++) if (hdr[i]) { zero = false; break; }
        if (zero) break;

        char name[256] = { 0 }, prefix[156] = { 0 }, link[101] = { 0 };
        memcpy(name, hdr, 100);
        memcpy(prefix, hdr + 345, 155);
        memcpy(link, hdr + 157, 100);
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

        if (type == '5') {
            if (mkpath(full) != 0 ||
                (mkdir(full, mode ? mode : 0755) != 0 && errno != EEXIST)) ok = false;
        } else if (type == '2') {
            unlink(full);
            if (symlink(link, full) != 0) ok = false;
        } else if (type == '0' || type == '\0') {
            mkpath(full);
            consumed = true;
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
        if (rc == 0) ok++; else failed++;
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

    char tar[1024];
    if (!find_file(dir, ".tar", tar, sizeof tar)) {
        append(r.message, sizeof r.message,
               "bootstrap: no .tar in %s (drop bootstrap.tar there)\n", dir);
        return r;
    }
    r.bootstrap = gtr_extract_tar(tar, "/");
    append(r.message, sizeof r.message, "bootstrap: %s\n", r.bootstrap ? "extracted" : "failed");

    if (!r.bootstrap) {
        append(r.message, sizeof r.message, "stopping: nothing to install packages into\n");
        return r;
    }

    append(r.message, sizeof r.message, "bundled debs:\n");
    int bundled = install_bundled_debs(dir, r.message, sizeof r.message);

    append(r.message, sizeof r.message, "manifest:\n");
    int from_manifest = install_manifest(dir, r.message, sizeof r.message);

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
