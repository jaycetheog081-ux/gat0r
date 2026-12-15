// language: C, file: post.h, target: iOS 11, clang
#ifndef GTR_POST_H
#define GTR_POST_H

#include <stdbool.h>
#include <stdint.h>

/* One run of the post-exploitation stages, in order:
 *   remount   — make / writable
 *   bootstrap — extract <dir>/bootstrap.tar over /
 *   debs      — dpkg -i every *.deb in <dir>, alphabetical
 *   manifest  — apt-get -y install each line of <dir>/packages.txt
 *   refresh   — uicache -a, ldrestart
 *
 * A failure stops the chain; `message` names the stage and the errno.
 */
typedef struct {
    bool remount;
    bool bootstrap;
    bool packages;
    char message[4096];
} GTRPostResult;

GTRPostResult gtr_post_stage(const char *dir);

/* Swift cannot take a pointer into a fixed C array; this hands out the buffer. */
const char *gtr_post_text(const GTRPostResult *r);

/* Individual stages. */
bool gtr_remount_rootfs(void);
bool gtr_extract_tar(const char *tarpath, const char *dest);
int  gtr_install_package(const char *debpath);

#endif
