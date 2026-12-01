#ifndef GAMEPAD_CAPABILITIES_H
#define GAMEPAD_CAPABILITIES_H
#include "gamepad/snapshot.h"
#include "gamepad/feedback.h"
#include "gamepad/ds3_leds.h"
#include "gamepad/ds4_lightbar.h"
#include "gamepad/dualsense_leds.h"
#include "gamepad/auxiliary.h"

typedef enum {
    GP_CHARGE_UNKNOWN, GP_CHARGE_CHARGING, GP_CHARGE_DISCHARGING,
    GP_CHARGE_FULL, GP_CHARGE_NOT_CHARGING
} gp_charge_status;
typedef struct {
    uint32_t firmware, hardware;
    bool firmware_known, hardware_known;
} gp_playstation_versions;
typedef struct {
    int capacity; /* -1: unknown, never substitute 0 */
    gp_charge_status charge;
    unsigned leds; /* count of readable, instance-owned LED class entries */
    bool battery_present;
    gp_feedback feedback;
    gp_ds3_leds player_leds;
    gp_ds4_lightbar lightbar;
    gp_dualsense_leds dualsense_leds;
    gp_playstation_versions playstation_versions;
    gp_auxiliary_capabilities auxiliary;
} gp_capabilities;

/* Root parameter is for host fixtures only. CLI always uses /sys and a
 * freshly matched kernel input instance. Never exposed as an IPC argument. */
gp_snapshot_result gp_read_capabilities(const char *root, const gp_device *device,
                                        gp_capabilities *out);
bool gp_capabilities_json(FILE *out, const gp_capabilities *caps);
#endif
