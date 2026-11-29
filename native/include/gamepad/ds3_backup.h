#ifndef GAMEPAD_DS3_BACKUP_H
#define GAMEPAD_DS3_BACKUP_H

#include "gamepad/ds3.h"

/* A versioned, fixed-length backup record. A zero previous host is valid.
 * The record describes the pre-write state, not the result of a write. */
#define GP_DS3_BACKUP_SIZE 26
bool gp_ds3_backup_encode(const gp_ds3_pair_plan *plan, uint8_t out[GP_DS3_BACKUP_SIZE]);
bool gp_ds3_backup_decode(const uint8_t *data, size_t size, gp_ds3_pair_plan *plan);

/* Persist one new record in an already opened, private, owner-only directory.
 * Returns success only after file and directory fsync. Does not overwrite
 * existing backups, follow symlinks, or perform a controller operation.
 * Not connected to the production service until hardware validation. */
bool gp_ds3_backup_save(int directory_fd, const gp_ds3_pair_plan *plan);

#endif
