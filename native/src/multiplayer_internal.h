#ifndef GAMEPAD_MULTIPLAYER_INTERNAL_H
#define GAMEPAD_MULTIPLAYER_INTERNAL_H
#include "gamepad/multiplayer.h"
typedef struct {
    void *context;
    gp_snapshot_result (*open)(void *, const gp_device *, void **);
    void (*close)(void *, void *);
    int (*fd)(void *, void *);
    bool (*snapshot)(void *, void *, gp_snapshot *);
    gp_snapshot_result (*pump)(void *, void *, gp_frame_fn, void *);
} gp_multiplayer_io;
gp_multiplayer *gp_multiplayer_create_with_io(const gp_multiplayer_io *io);
#endif
