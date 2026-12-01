#ifndef GAMEPAD_SNAPSHOT_H
#define GAMEPAD_SNAPSHOT_H

#include "gamepad/inventory.h"
#include <stdbool.h>

#define GP_MAX_BUTTONS 36
#define GP_MAX_AXES 64

typedef struct {
    uint16_t code;
    bool pressed;
} gp_button;

typedef struct {
    uint16_t code;
    int32_t value, minimum, maximum, flat;
} gp_axis;

typedef struct {
    gp_button buttons[GP_MAX_BUTTONS];
    gp_axis axes[GP_MAX_AXES];
    size_t button_count, axis_count;
} gp_snapshot;

typedef enum {
    GP_SNAPSHOT_OK = 0,
    GP_SNAPSHOT_INVALID = 1,
    GP_SNAPSHOT_GONE = 2,
    GP_SNAPSHOT_PERMISSION = 3,
    GP_SNAPSHOT_UNSUPPORTED = 4,
    GP_SNAPSHOT_IO = 5
} gp_snapshot_result;

bool gp_gamepad_button(unsigned code);
bool gp_snapshot_add_button(gp_snapshot *state, unsigned code, bool pressed);
bool gp_snapshot_add_axis(gp_snapshot *state, unsigned code, int32_t value,
                          int32_t minimum, int32_t maximum, int32_t flat);
bool gp_snapshot_json(FILE *out, const gp_snapshot *state);

/* Open only a fresh, inventory-classified event device. The adapter verifies
 * the fd's identity and gamepad capabilities before sampling; no event read,
 * grab, write, permission change, or device configuration. */
gp_snapshot_result gp_linux_snapshot(const gp_device *device, gp_snapshot *state);
bool gp_device_matches(const gp_device *a, const gp_device *b);
/* Exactly one matching inventory row and no conflicting event/sysfs alias.
 * Output is unchanged on failure. */
bool gp_inventory_unique_match(const gp_device *,const gp_device *,size_t,gp_device *);

#endif
