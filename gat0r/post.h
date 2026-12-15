// language: C, file: post.h, target: iOS 11, clang
#ifndef GTR_POST_H
#define GTR_POST_H

#include <stdbool.h>
#include <stdint.h>

/* One run of the post-exploitation stages, in order:
 *   remount  — try to make / writable
 *   bootstrap — extract <dir>/bootstrap.tar over /
 *   package  — install the first .deb found in <dir> with dpkg
 *
 * Each stage reports its own outcome. A failure stops the chain there; the
 * message buffer explains which one and why.
 */
typedef struct {
    bool remount;      /* / is writable */
    bool bootstrap;    /* bootstrap.tar extracted */
    bool package;      /* package manager installed */
    char message[2048];
} GTRPostResult;

GTRPostResult gtr_post_stage(const char *dir);

/* Swift cannot take a pointer to a fixed C array; this hands out the buffer. */
const char *gtr_post_text(const GTRPostResult *r);

/* Individual stages, exposed for the UI and for testing. */
bool gtr_remount_rootfs(void);
bool gtr_extract_tar(const char *tarpath, const char *dest);
int  gtr_install_package(const char *debpath);

#endif
