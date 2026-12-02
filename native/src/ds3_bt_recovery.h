#ifndef GP_DS3_BT_RECOVERY_H
#define GP_DS3_BT_RECOVERY_H

#include "gamepad/ds3.h"
#include "gamepad/inventory.h"
#include "gamepad/snapshot.h"
#include "gamepad/capture.h"

#define GP_DS3_BT_INSTANCE_SIZE 24
#define GP_DS3_BT_MAX 8
#define GP_DS3_BT_CONSENT_MS 30000

typedef enum {
    GP_DS3_BT_UNBOUND, GP_DS3_BT_GENERIC, GP_DS3_BT_SONY, GP_DS3_BT_OTHER
} gp_ds3_bt_driver;

typedef struct {
    char instance[GP_DS3_BT_INSTANCE_SIZE];
    gp_bt_address physical, unique;
    uint64_t filesystem, inode;
    gp_ds3_bt_driver driver;
} gp_ds3_bt_candidate;

/* Private, retail MTK UHID recovery contract. Not a public SDK or IPC API.
 * The physical address is in display order; the raw unique field is kept
 * separately because the tested LG stack reports it in reversed order. */
bool gp_ds3_bt_instance(const char *name);
bool gp_ds3_bt_parse(FILE *uevent, const char *instance, gp_ds3_bt_driver driver,
    uint64_t filesystem, uint64_t inode, gp_ds3_bt_candidate *out);
bool gp_ds3_bt_same(const gp_ds3_bt_candidate *a, const gp_ds3_bt_candidate *b);
/* Select a unique physical identity. Unbound selection always requires a
 * sole candidate; activation of an already generic-bound device need not. */
bool gp_ds3_bt_select(const gp_ds3_bt_candidate *, size_t, const gp_bt_address *,
    bool exclusive, gp_ds3_bt_candidate *);
gp_result gp_linux_ds3_bt_scan(gp_ds3_bt_candidate *out, size_t capacity, size_t *count);
/* Minimal manager diagnostic: no inode, paths, raw unique address or
 * command data crosses the boundary. Never advertises write support. */
bool gp_ds3_bt_status_json(FILE *, const gp_ds3_bt_candidate *, size_t count);
bool gp_ds3_bt_status_json_ex(FILE *, const gp_ds3_bt_candidate *, size_t count,
    const gp_ds3_bt_candidate *recovery_target);
bool gp_ds3_bt_address_parse(const char *, gp_bt_address *);
/* Private fixture seam. The live wrapper always uses /sys; never expose
 * the root argument to clients or IPC. */
gp_result gp_linux_ds3_bt_scan_at(const char *sysfs, gp_ds3_bt_candidate *out,
    size_t capacity, size_t *count);
/* Private adapter, not exposed to the broker/client or SDK. The caller
 * must have consumed the model-wide attempt and authorized the exact
 * selected instance. The fixed write's success is not binding proof;
 * confirm() independently checks the post-write driver. */
bool gp_linux_ds3_bt_bind_generic(const gp_ds3_bt_candidate *selected);
bool gp_linux_ds3_bt_bind_at(const char *sysfs, const gp_ds3_bt_candidate *selected);
/* Resolve only the exact legacy MTK primary input beneath the pinned HID
 * parent. Never match the reversed raw unique field to Bluetooth2. */
bool gp_ds3_bt_match_input(const gp_ds3_bt_candidate *, const gp_device *,
    size_t count, gp_device *out);
bool gp_ds3_bt_press_evidence(const gp_capture_player *, bool *pressed);
/* Independent 500 ms read-only capture, no event injection or grab.
 * Compatible with verify_press; context is unused. False means uncertain,
 * not a proven absence of button input. No IPC exposure. */
bool gp_linux_ds3_bt_verify_press(void *, const gp_ds3_bt_candidate *, bool *pressed);

typedef enum {
    GP_DS3_BT_IDLE, GP_DS3_BT_PREPARED, GP_DS3_BT_CANCELLED,
    GP_DS3_BT_CHANGED, GP_DS3_BT_ATTEMPT_DENIED, GP_DS3_BT_BIND_UNCERTAIN, GP_DS3_BT_ACTIVATION_UNCERTAIN,
    GP_DS3_BT_AWAIT_INPUT, GP_DS3_BT_INPUT_UNVERIFIED, GP_DS3_BT_READY
} gp_ds3_bt_stage;

typedef struct {
    gp_ds3_bt_candidate selected;
    gp_ds3_bt_stage stage;
    int64_t prepared_ms, activated_ms;
    bool activation_only, bind_attempted, activation_attempted;
} gp_ds3_bt_recovery;

/* Injected, trusted operations only; live use belongs to the separately
 * authorized DS3 broker. scan must return every matching Bluetooth HID
 * instance, or fail closed; connected must match the sole connected HID
 * profile for this physical address. Each mutation adapter must recheck
 * the pinned instance itself immediately before the operation. The dynamic
 * ID is transport/model scoped until reboot, NOT per-controller. */
typedef struct {
    void *context;
    gp_result (*scan)(void *, gp_ds3_bt_candidate *, size_t, size_t *);
    bool (*connected)(void *, const gp_bt_address *);
    bool (*active)(void *);
    int64_t (*clock_ms)(void *);
    /* Reserve the exact instance before activation, plus the boot-wide
     * registration attempt if unbound. Never release either on failure. */
    bool (*reserve_attempt)(void *, const gp_ds3_bt_candidate *);
    bool (*bind_generic)(void *, const gp_ds3_bt_candidate *);
    bool (*activate)(void *, const gp_ds3_bt_candidate *, const uint8_t *, size_t);
    /* A fresh, loss-aware event window on an independently pinned evdev
     * instance under this HID parent. Only a real new press qualifies.
     * Return false on loss, identity change or read error. No caller counts. */
    bool (*verify_press)(void *, const gp_ds3_bt_candidate *, bool *pressed);
} gp_ds3_bt_io;

/* Zero-initialize one transaction. Terminal states are not reusable.
 * The trusted reserve_attempt adapter must survive broker restarts. A
 * generic-bound instance can receive only the scoped activation report. */
gp_ds3_bt_stage gp_ds3_bt_prepare(gp_ds3_bt_recovery *, const gp_ds3_bt_io *,
    const gp_bt_address *selected);
gp_ds3_bt_stage gp_ds3_bt_confirm(gp_ds3_bt_recovery *, const gp_ds3_bt_io *,
    bool confirmed, bool scope_acknowledged);
gp_ds3_bt_stage gp_ds3_bt_verify(gp_ds3_bt_recovery *, const gp_ds3_bt_io *);

#endif
