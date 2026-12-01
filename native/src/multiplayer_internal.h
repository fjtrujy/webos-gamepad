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
typedef struct {
    void *context;
    gp_snapshot_result (*open)(void *,const gp_device *,gp_auxiliary_kind,void **);
    void (*close)(void *,void *);
    int (*fd)(void *,void *);
    bool (*snapshot)(void *,void *,gp_auxiliary_sample *);
    gp_snapshot_result (*pump)(void *,void *,gp_auxiliary_frame_fn,void *);
    bool (*primary_current)(void *,void *primary_reader);
} gp_multiplayer_aux_io;
gp_multiplayer *gp_multiplayer_create_with_aux_io(const gp_multiplayer_io *,const gp_multiplayer_aux_io *);
gp_multiplayer *gp_multiplayer_create_platform(const gp_multiplayer_aux_io *);
#endif
