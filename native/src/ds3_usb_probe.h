#ifndef GP_DS3_USB_PROBE_H
#define GP_DS3_USB_PROBE_H

#include "gamepad/snapshot.h"

/* Private opt-in diagnostic. The caller must explicitly select a fresh
 * USB Sony DS3 and acknowledge that GET_REPORT may activate reporting.
 * No raw address, F5 request, SET_REPORT, or pairing operation. */
typedef struct {
    bool attempted, valid_identity, same_instance;
    int length, error;
} gp_ds3_f2_result;

gp_snapshot_result gp_linux_ds3_f2_probe(const gp_device *, gp_ds3_f2_result *);
#endif
