#ifndef GP_LINUX_IDENTITY_H
#define GP_LINUX_IDENTITY_H
#include "gamepad/snapshot.h"
#ifdef GAMEPAD_HAVE_EVDEV
#include <sys/stat.h>
typedef struct {
    struct stat input,node;
} gp_linux_identity;
/* Trusted inventory and a read-only owned descriptor. Establish canonical
 * path and device-number agreement once, then compare pinned identities.
 * No open of another event device, grab, chmod or kernel configuration. */
bool gp_linux_fresh_candidate(const gp_device *);
bool gp_linux_identity_pin(const gp_device *,int fd,gp_linux_identity *);
bool gp_linux_identity_current(const gp_device *,int fd,const gp_linux_identity *);
/* Internal pure comparator for host tests. */
bool gp_linux_identity_stats(const gp_linux_identity *,const struct stat *input,
    const struct stat *class_input,const struct stat *node,const struct stat *fd);
#endif
#endif
