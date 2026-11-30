#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "gamepad/ds3_backup.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const uint8_t magic[4] = {'G', 'P', '3', 1};

/* CRC-32 detects incomplete/accidentally damaged records, not tampering. */
static uint32_t checksum(const uint8_t *data, size_t size)
{
    uint32_t crc = UINT32_MAX;
    size_t i;
    unsigned bit;
    for (i = 0; i < size; ++i) {
        crc ^= data[i];
        for (bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xedb88320) : 0u);
    }
    return ~crc;
}

bool gp_ds3_backup_encode(const gp_ds3_pair_plan *plan, uint8_t out[GP_DS3_BACKUP_SIZE])
{
    uint32_t crc;
    unsigned i;
    if (!plan || !out || !gp_bt_address_valid(&plan->controller) ||
        !gp_bt_address_valid(&plan->target_host) ||
        memcmp(plan->controller.bytes, plan->target_host.bytes, 6) == 0)
        return false;
    memcpy(out, magic, 4);
    memcpy(out + 4, plan->controller.bytes, 6);
    memcpy(out + 10, plan->previous_host.bytes, 6);
    memcpy(out + 16, plan->target_host.bytes, 6);
    crc = checksum(out, 22);
    for (i = 0; i < 4; ++i)
        out[22 + i] = (uint8_t)(crc >> (8u * i));
    return true;
}

bool gp_ds3_backup_decode(const uint8_t *data, size_t size, gp_ds3_pair_plan *plan)
{
    gp_ds3_pair_plan decoded = {0};
    uint8_t encoded[GP_DS3_BACKUP_SIZE];
    if (!data || !plan || size != GP_DS3_BACKUP_SIZE || memcmp(data, magic, 4))
        return false;
    memcpy(decoded.controller.bytes, data + 4, 6);
    memcpy(decoded.previous_host.bytes, data + 10, 6);
    memcpy(decoded.target_host.bytes, data + 16, 6);
    if (!gp_ds3_backup_encode(&decoded, encoded) || memcmp(encoded, data, size))
        return false;
    *plan = decoded; /* Decoding a backup never authorizes a new write. */
    return true;
}

gp_ds3_result gp_ds3_prepare_restore(const gp_ds3_io *io,
    const uint8_t *record, size_t size, gp_ds3_pair_plan *plan)
{
    gp_ds3_pair_plan saved, current;
    gp_ds3_result result;
    if (!plan) return GP_DS3_INVALID;
    memset(plan, 0, sizeof(*plan));
    if (!gp_ds3_backup_decode(record, size, &saved) ||
        !gp_bt_address_valid(&saved.previous_host) ||
        !memcmp(saved.previous_host.bytes, saved.controller.bytes, 6))
        return GP_DS3_INVALID;
    result = gp_ds3_prepare(io, &saved.previous_host, &current);
    if (result != GP_DS3_OK) return result;
    if (memcmp(current.controller.bytes, saved.controller.bytes, 6) ||
        (memcmp(current.previous_host.bytes, saved.target_host.bytes, 6) &&
         memcmp(current.previous_host.bytes, saved.previous_host.bytes, 6)))
        return GP_DS3_CHANGED;
    *plan = current;
    return GP_DS3_OK;
}

static bool write_all(int fd, const uint8_t *data, size_t size)
{
    while (size) {
        ssize_t result = write(fd, data, size);
        if (result < 0 && errno == EINTR)
            continue;
        if (result <= 0)
            return false;
        data += result;
        size -= (size_t)result;
    }
    return true;
}

bool gp_ds3_backup_save(int directory_fd, const gp_ds3_pair_plan *plan)
{
    uint8_t record[GP_DS3_BACKUP_SIZE];
    struct stat status;
    char name[64];
    unsigned i;
    size_t position = 4;
    int fd;
    bool ok;
    if (!gp_ds3_backup_encode(plan, record) || fstat(directory_fd, &status) < 0 ||
        !S_ISDIR(status.st_mode) || status.st_uid != geteuid() || (status.st_mode & 077))
        return false;
    memcpy(name, "ds3-", position);
    for (i = 4; i < 22; ++i) {
        static const char digits[] = "0123456789abcdef";
        name[position++] = digits[record[i] >> 4];
        name[position++] = digits[record[i] & 15u];
    }
    memcpy(name + position, ".bak", 5);
    fd = openat(directory_fd, name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0)
        return false; /* Preserve earlier records, even incomplete ones. */
    ok = write_all(fd, record, sizeof(record)) && fsync(fd) == 0;
    if (close(fd) < 0)
        ok = false;
    if (!ok)
        return false; /* Never authorize a write after a partial backup. */
    return fsync(directory_fd) == 0;
}
