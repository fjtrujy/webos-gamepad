#ifndef GP_DS3_BT_WEBOS_H
#define GP_DS3_BT_WEBOS_H

#include "ds3_bt_recovery.h"

/* Private opt-in retail adapter. The caller owns the deadline and must
 * explicitly authorize a single selected instance. No caller-supplied
 * Luna URI, report bytes, filesystem path or shell command. */
typedef struct {
    int64_t deadline_ms;
    bool cancelled;
    bool operator_transport; /* explicitly selected root operator transport */
    bool reserved;
    bool bind_attempted, activation_attempted;
    gp_ds3_bt_candidate reserved_for;
    const char *failure; /* static diagnostic stage; no raw payload */
    int luna_error;
    bool (*authorized)(void *);
    void *authorization_context;
} gp_ds3_bt_webos;

int64_t gp_ds3_bt_webos_clock(void *context);
gp_ds3_bt_io gp_ds3_bt_webos_io(gp_ds3_bt_webos *context);

#endif
