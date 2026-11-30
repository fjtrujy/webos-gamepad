#ifndef GAMEPAD_DS3_H
#define GAMEPAD_DS3_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GP_DS3_F2_LENGTH 18
#define GP_DS3_F5_LENGTH 8
#define GP_DS3_ACTIVATION_LENGTH 5

/* All addresses use display/network byte order, not bdaddr_t order. */
typedef struct { uint8_t bytes[6]; } gp_bt_address;

typedef enum {
    GP_DS3_OK,
    GP_DS3_INVALID,
    GP_DS3_UNSUPPORTED,
    GP_DS3_READ_FAILED,
    GP_DS3_CHANGED,
    GP_DS3_CONFIRMATION_REQUIRED,
    GP_DS3_BACKUP_REQUIRED,
    GP_DS3_WRITE_UNCERTAIN,
    GP_DS3_VERIFY_FAILED
} gp_ds3_result;

typedef struct {
    gp_bt_address controller;
    gp_bt_address previous_host;
    gp_bt_address target_host;
    bool prepared;
} gp_ds3_pair_plan;

/* The hardware adapter must own one verified USB HID FD for each operation.
 * VID/PID alone is insufficient. check_usb must reject unsupported clones,
 * ambiguous selections and changed kernel instances. No production write
 * adapter is provided until target hardware tests establish this boundary. */
typedef struct {
    void *context;
    bool (*check_usb)(void *context);
    int (*get_feature)(void *context, uint8_t report_id, uint8_t *data, size_t size);
    int (*set_feature)(void *context, const uint8_t *data, size_t size);
    bool (*save_backup)(void *context, const gp_ds3_pair_plan *plan);
} gp_ds3_io;

bool gp_bt_address_valid(const gp_bt_address *address);
bool gp_ds3_decode_identity(const uint8_t *data, size_t size, gp_bt_address *address);
bool gp_ds3_decode_host(const uint8_t *data, size_t size, gp_bt_address *address);
bool gp_ds3_encode_host(const gp_bt_address *address, uint8_t data[GP_DS3_F5_LENGTH]);
void gp_ds3_activation(uint8_t data[GP_DS3_ACTIVATION_LENGTH]);
gp_ds3_result gp_ds3_prepare(const gp_ds3_io *io, const gp_bt_address *target,
                            gp_ds3_pair_plan *plan);
/* Read reported USB identity and saved host, without a write or backup.
 * GET_REPORT F2 may change the live USB reporting mode. */
gp_ds3_result gp_ds3_inspect(const gp_ds3_io *io, gp_bt_address *controller,
                             gp_bt_address *host);
/* A prepared plan is consumed on every confirmed attempt. Before any write
 * re-check controller identity and old host, and require a durable backup.
 * No blind retries or automatic rollback after ambiguous write outcomes. */
gp_ds3_result gp_ds3_commit(const gp_ds3_io *io, gp_ds3_pair_plan *plan, bool confirmed);

#endif
