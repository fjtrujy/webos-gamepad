#ifndef GAMEPAD_INVENTORY_H
#define GAMEPAD_INVENTORY_H

#include <stddef.h>
#include <stdio.h>
#include <stdint.h>

#define GP_MAX_DEVICES 64
#define GP_NAME_SIZE 128
#define GP_ID_SIZE 128
#define GP_SYSFS_SIZE 512
#define GP_HANDLER_SIZE 32

typedef struct {
    uint16_t bus;
    uint16_t vendor;
    uint16_t product;
    uint16_t version;
    char name[GP_NAME_SIZE];
    char unique[GP_ID_SIZE];
    char physical[GP_ID_SIZE];
    char sysfs[GP_SYSFS_SIZE];
    char event[GP_HANDLER_SIZE];
    char joystick[GP_HANDLER_SIZE];
} gp_device;

typedef enum {
    GP_OK = 0,
    GP_INVALID_ARGUMENT,
    GP_IO_ERROR,
    GP_CAPACITY_EXCEEDED
} gp_result;

/* Parse Linux procfs metadata without opening or reading input event devices.
 * word_bits is the kernel's unsigned-long width (32 or 64).
 * Candidates need gamepad keys plus a joystick handler, or paired ABS axes
 * without keyboard/mouse handlers. Broad remote key bitmaps are insufficient.
 * Malformed and non-gamepad records are skipped; overflow is an error. */
gp_result gp_inventory_read(FILE *input, unsigned word_bits,
                            gp_device *devices, size_t capacity, size_t *count);

/* Write one bounded JSON inventory response. */
gp_result gp_inventory_json(FILE *output, const gp_device *devices, size_t count);

#endif
