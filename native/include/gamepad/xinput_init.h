#ifndef GAMEPAD_XINPUT_INIT_H
#define GAMEPAD_XINPUT_INIT_H

#include "gamepad/inventory.h"
#include <stdbool.h>

#define GP_XINPUT_DESCRIPTOR_LENGTH 66
#define GP_XINPUT_INIT_LENGTH 20

typedef enum {
    GP_XINPUT_INIT_OK, GP_XINPUT_INIT_UNSUPPORTED, GP_XINPUT_INIT_CHANGED,
    GP_XINPUT_INIT_CONFIRMATION_REQUIRED, GP_XINPUT_INIT_ALREADY_ATTEMPTED,
    GP_XINPUT_INIT_UNCERTAIN
} gp_xinput_init_result;

/* A fingerprint is a narrow compatibility candidate, not authentication. */
bool gp_xinput_clone_fingerprint(const gp_device *device, const char *manufacturer,
    const char *product, const char *driver, const uint8_t *descriptor, size_t size);

typedef struct {
    void *context;
    /* Must check fresh selection, the full fingerprint and owned FDs. */
    bool (*check)(void *context);
    /* Fixed vendor/interface IN query only; no arbitrary request API. */
    int (*query)(void *context, uint8_t data[GP_XINPUT_INIT_LENGTH]);
} gp_xinput_init_io;

typedef struct { bool attempted; } gp_xinput_init_attempt;

/* Caller owns a zero-initialized attempt for one verified USB instance.
 * Consume it before I/O, including ambiguous results. Success means only
 * a complete control transfer, not verified physical input. No retry. */
gp_xinput_init_result gp_xinput_initialize(const gp_xinput_init_io *io,
    gp_xinput_init_attempt *attempt, bool confirmed);

#endif
