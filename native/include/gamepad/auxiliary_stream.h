#ifndef GAMEPAD_AUXILIARY_STREAM_H
#define GAMEPAD_AUXILIARY_STREAM_H
#include "gamepad/events.h"

/* Portable decoders for separately verified, instance-owned input devices.
 * No device opening, ioctl, gesture recognition or physical unit conversion.
 * Caller must discard a stream on disconnect; never reuse an old baseline. */
typedef enum {
    GP_AUX_CLOSED=0, GP_AUX_READY, GP_AUX_DROPPING, GP_AUX_RESYNC
} gp_aux_phase;
typedef struct {
    gp_aux_phase phase;
    uint64_t frames, lost; /* saturating */
} gp_aux_sync;

enum { GP_MOTION_AXES=6, GP_MOTION_ACCEL_MASK=7, GP_MOTION_GYRO_MASK=56 };
typedef struct {
    int32_t value,minimum,maximum,resolution; /* driver units; 0 resolution unknown */
} gp_motion_axis;
typedef struct {
    unsigned mask; /* complete XYZ and/or RX/RY/RZ groups */
    gp_motion_axis axes[GP_MOTION_AXES];
} gp_motion_state;
typedef struct {
    gp_aux_sync sync;
    gp_motion_state current,pending;
} gp_motion_stream;

bool gp_motion_init(gp_motion_stream *,const gp_motion_state *);
gp_event_result gp_motion_feed(gp_motion_stream *,gp_event);
bool gp_motion_snapshot(const gp_motion_stream *,gp_motion_state *);
bool gp_motion_resync(gp_motion_stream *,const gp_motion_state *);
void gp_motion_disconnect(gp_motion_stream *);

enum { GP_TOUCH_SLOTS=2, GP_TOUCH_SLOT=47, GP_TOUCH_X=53, GP_TOUCH_Y=54,
       GP_TOUCH_TRACKING=57, GP_TOUCH_CLICK=272 };
typedef struct {
    int32_t tracking_id; /* -1 inactive; otherwise nonnegative */
    int32_t x,y;
    bool x_known,y_known;
} gp_touch_contact;
typedef struct {
    unsigned slots,selected;
    int32_t xmin,xmax,ymin,ymax;
    bool clicked;
    gp_touch_contact contacts[GP_TOUCH_SLOTS];
} gp_touch_state;
typedef struct {
    gp_aux_sync sync;
    gp_touch_state current,pending;
} gp_touch_stream;

/* Linux MT protocol B. Inactive slots may retain known positions; a
 * new tracking ID can reuse them when the kernel suppresses unchanged
 * coordinates. Active contacts require both coordinates, unique IDs,
 * and valid ranges at each complete SYN_REPORT. */
bool gp_touch_init(gp_touch_stream *,const gp_touch_state *);
gp_event_result gp_touch_feed(gp_touch_stream *,gp_event);
bool gp_touch_snapshot(const gp_touch_stream *,gp_touch_state *);
bool gp_touch_resync(gp_touch_stream *,const gp_touch_state *);
void gp_touch_disconnect(gp_touch_stream *);
#endif
