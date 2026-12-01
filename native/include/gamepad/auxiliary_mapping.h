#ifndef GAMEPAD_AUXILIARY_MAPPING_H
#define GAMEPAD_AUXILIARY_MAPPING_H
#include "gamepad/auxiliary_stream.h"

/* Range normalization only, not calibration, orientation, gravity removal
 * or conversion to physical units. Motion clamps to the reported limits.
 * Touch coordinates preserve the driver's axes and origin.
 * No allocation or floating-point math; invalid input clears output. */
typedef struct {
    unsigned available;
    int16_t axes[GP_MOTION_AXES]; /* -32767..32767, nominal range midpoint */
} gp_normalized_motion;

typedef struct {
    unsigned slots,active; /* active bit per slot */
    bool clicked;
    uint16_t x[GP_TOUCH_SLOTS],y[GP_TOUCH_SLOTS]; /* 0..65535 */
} gp_normalized_touch;
bool gp_normalize_motion(const gp_motion_state *,gp_normalized_motion *);
bool gp_normalize_touch(const gp_touch_state *,gp_normalized_touch *);
#endif
