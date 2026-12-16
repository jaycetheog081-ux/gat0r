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

/* Why the last extraction failed (e.g. xz not supported). */
const char *gtr_tar_error(void);
int  gtr_install_package(const char *debpath);

/* Boot logo: replaces whatever apple-logo files exist, backing up originals
 * under /var/lib/gat0r so restore can revert them. Returns files replaced. */
int  gtr_apply_bootlogo(const char *png, char *msg, size_t cap);

/* Deletes exactly what the bootstrap manifest lists and restores the original
 * boot logos. Nothing outside the manifest is touched. */
bool gtr_restore_rootfs(char *msg, size_t cap);

/* Installs package managers by name: "sileo,zebra,cydia,melder". Each is
 * skipped when dpkg -s reports it present, otherwise apt-get installs it. */
int  gtr_install_pms(const char *csv, char *msg, size_t cap);
int  gtr_install_tweak_runtime(char *msg, size_t cap);

/* Sets the password for a local user (root / mobile) by rewriting the hash
 * field in /etc/master.passwd. Original kept at /var/lib/gat0r/passwd.bak. */
bool gtr_set_password(const char *user, const char *password, char *msg, size_t cap);

/* Jailbroken marker: one small file, present == jailbroken. */
bool gtr_state_read(const char *path);
void gtr_state_write(const char *path, bool jailed);

#endif
