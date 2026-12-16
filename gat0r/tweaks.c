// language: C, file: tweaks.c, target: iOS 11, clang
//
// Tweak injection control for the app: detect the injector, move it aside to
// turn tweaks off, move it back to turn them on, and a solid "safe mode" that
// is the same thing plus a marker and a SpringBoard relaunch.

#include "tweaks.h"

#include <errno.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static const char *kInjectors[] = {
    "/usr/lib/substitute-inserter.dylib",
    "/usr/lib/substitute-loader.dylib",
    "/usr/lib/substrate-inserter.dylib",
    "/usr/lib/substrate-loader.dylib",
    "/usr/lib/substrate.dylib",
    NULL
};

static const char kTweakFlag[] = "/var/lib/gat0r/notweaks";
static const char kSafeFlag[]  = "/var/lib/gat0r/safemode";

static void say(char *msg, size_t cap, const char *fmt, ...) {
    if (!msg || !cap) return;
    size_t len = strlen(msg);
    if (len >= cap - 1) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg + len, cap - len, fmt, ap);
    va_end(ap);
}

static void run_detached(const char *path, char *const argv[]) {
    pid_t pid = 0;
    if (posix_spawn(&pid, path, NULL, NULL, argv, environ) != 0) return;
    int st = 0;
    waitpid(pid, &st, 0);
}

static bool any_off(void) {
    for (int i = 0; kInjectors[i]; i++) {
        char off[512];
        snprintf(off, sizeof off, "%s.off", kInjectors[i]);
        if (access(off, F_OK) == 0) return true;
    }
    return false;
}

static bool any_on(void) {
    for (int i = 0; kInjectors[i]; i++)
        if (access(kInjectors[i], F_OK) == 0) return true;
    return false;
}

const char *gtr_tweak_injector(void) {
    for (int i = 0; kInjectors[i]; i++) {
        if (access(kInjectors[i], F_OK) == 0) return kInjectors[i];
        char off[512];
        snprintf(off, sizeof off, "%s.off", kInjectors[i]);
        if (access(off, F_OK) == 0) return kInjectors[i];
    }
    return NULL;
}

int gtr_tweak_state(void) {
    if (any_off()) return 2;
    if (any_on()) return 1;
    return 0;
}

bool gtr_tweaks_apply(bool enable, char *msg, size_t cap) {
    int state = gtr_tweak_state();
    if (state == 0) {
        say(msg, cap, "tweaks: no injector found on this rootfs\n");
        return false;
    }
    if (enable && state == 1) {
        say(msg, cap, "tweaks: already enabled\n");
        return true;
    }
    if (!enable && state == 2) {
        say(msg, cap, "tweaks: already disabled\n");
        return true;
    }

    int moved = 0;
    for (int i = 0; kInjectors[i]; i++) {
        char from[512], to[600];
        snprintf(from, sizeof from, "%s", kInjectors[i]);
        snprintf(to, sizeof to, "%s%s", kInjectors[i], enable ? "" : ".off");
        if (enable) {
            snprintf(from, sizeof from, "%s.off", kInjectors[i]);
            snprintf(to, sizeof to, "%s", kInjectors[i]);
        }
        if (access(from, F_OK) != 0) continue;
        if (rename(from, to) == 0) {
            say(msg, cap, "tweaks: %s %s\n", enable ? "restored" : "moved aside", kInjectors[i]);
            moved++;
        } else {
            say(msg, cap, "tweaks: %s failed (%s)\n", kInjectors[i], strerror(errno));
        }
    }

    if (enable) {
        unlink(kTweakFlag);
        unlink(kSafeFlag);
    } else {
        mkdir("/var/lib/gat0r", 0755);
        FILE *f = fopen(kTweakFlag, "w");
        if (f) { fputs("disabled\n", f); fclose(f); }
    }
    say(msg, cap, "tweaks: %d injector file(s) %s, state now %d\n",
        moved, enable ? "restored" : "disabled", gtr_tweak_state());
    return moved > 0;
}

void gtr_tweaks_respring(void) {
    if (access("/usr/bin/ldrestart", X_OK) == 0) {
        char *argv[] = { "/usr/bin/ldrestart", NULL };
        run_detached("/usr/bin/ldrestart", argv);
        return;
    }
    if (access("/usr/bin/killall", X_OK) == 0) {
        char *argv[] = { "/usr/bin/killall", "-9", "SpringBoard", NULL };
        run_detached("/usr/bin/killall", argv);
    }
}

bool gtr_safe_mode_active(void) {
    return access(kSafeFlag, F_OK) == 0;
}

bool gtr_safe_mode_enter(char *msg, size_t cap) {
    mkdir("/var/lib/gat0r", 0755);
    FILE *f = fopen(kSafeFlag, "w");
    if (f) { fputs("safe\n", f); fclose(f); }
    say(msg, cap, "safe mode: on\n");
    return gtr_tweaks_apply(false, msg, cap);
}

bool gtr_safe_mode_exit(char *msg, size_t cap) {
    unlink(kSafeFlag);
    say(msg, cap, "safe mode: off\n");
    return gtr_tweaks_apply(true, msg, cap);
}
