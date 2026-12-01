#ifndef GAMEPAD_MAPPING_H
#define GAMEPAD_MAPPING_H
#include "gamepad/snapshot.h"

/* Stable logical action order matching the manager's button mapping editor. */
typedef enum {
    GP_SOUTH, GP_EAST, GP_WEST, GP_NORTH, GP_L1, GP_R1, GP_L2, GP_R2,
    GP_L3, GP_R3, GP_START, GP_SELECT, GP_UP, GP_DOWN, GP_LEFT, GP_RIGHT,
    GP_ACTION_COUNT
} gp_action;
typedef enum {
    GP_LEFT_X, GP_LEFT_Y, GP_RIGHT_X, GP_RIGHT_Y, GP_LEFT_TRIGGER, GP_RIGHT_TRIGGER,
    GP_LOGICAL_AXIS_COUNT
} gp_logical_axis;
/* Hat bindings produce digital actions, not additional analog outputs. */
enum { GP_DPAD_X=GP_LOGICAL_AXIS_COUNT, GP_DPAD_Y, GP_MAPPING_AXIS_COUNT };
typedef enum { GP_AXIS_CENTERED, GP_AXIS_UNIPOLAR, GP_AXIS_HAT } gp_axis_mode;

typedef struct { uint16_t code; uint8_t action; } gp_button_binding;
typedef struct {
    uint16_t code;
    uint8_t logical_axis;
    uint8_t mode;
    uint8_t deadzone_percent;
    bool inverted;
    int32_t minimum, maximum, center;
} gp_axis_binding;
typedef struct {
    gp_button_binding buttons[GP_ACTION_COUNT];
    gp_axis_binding axes[GP_MAPPING_AXIS_COUNT];
    size_t button_count, axis_count;
} gp_mapping;
typedef struct {
    uint32_t buttons_available, buttons_pressed;
    uint32_t axes_available;
    int16_t axes[GP_LOGICAL_AXIS_COUNT]; /* centered -32767..32767; trigger 0..32767 */
} gp_mapped_state;

/* No automatic guesses, allocations, global state or hardware changes.
 * The supplied bindings must match the actual snapshot capabilities.
 * On failure, clear output, never preserve stale pressed buttons. */
bool gp_map_snapshot(const gp_mapping *mapping, const gp_snapshot *snapshot, gp_mapped_state *out);
#endif
