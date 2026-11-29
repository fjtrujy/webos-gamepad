#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "gamepad/ds3_backup.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

int main(void)
{
    gp_ds3_pair_plan plan = {{{2,0,0,0,0,1}}, {{0}}, {{2,0,0,0,0,3}}, true};
    gp_ds3_pair_plan decoded = {0};
    uint8_t record[GP_DS3_BACKUP_SIZE], readback[GP_DS3_BACKUP_SIZE + 1];
    char dir[] = "/tmp/webos-gamepad-backup-XXXXXX";
    const char name[] = "ds3-020000000001000000000000020000000003.bak";
    struct stat status;
    int dfd, fd;
    size_t i;
    CHECK(gp_ds3_backup_encode(&plan, record));
    CHECK(gp_ds3_backup_decode(record, sizeof(record), &decoded));
    CHECK(memcmp(plan.controller.bytes, decoded.controller.bytes, 6) == 0);
    CHECK(memcmp(plan.previous_host.bytes, decoded.previous_host.bytes, 6) == 0);
    CHECK(memcmp(plan.target_host.bytes, decoded.target_host.bytes, 6) == 0);
    CHECK(!decoded.prepared);
    for (i = 0; i < sizeof(record); ++i) {
        record[i] ^= 1;
        CHECK(!gp_ds3_backup_decode(record, sizeof(record), &decoded));
        record[i] ^= 1;
        CHECK(!gp_ds3_backup_decode(record, i, &decoded));
    }
    CHECK(mkdtemp(dir));
    dfd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    CHECK(dfd >= 0);
    CHECK(fchmod(dfd, 0755) == 0);
    CHECK(!gp_ds3_backup_save(dfd, &plan));
    CHECK(fchmod(dfd, 0700) == 0);
    CHECK(symlinkat("/dev/null", dfd, name) == 0);
    CHECK(!gp_ds3_backup_save(dfd, &plan));
    CHECK(unlinkat(dfd, name, 0) == 0);
    CHECK(gp_ds3_backup_save(dfd, &plan));
    CHECK(!gp_ds3_backup_save(dfd, &plan));
    fd = openat(dfd, name, O_RDONLY | O_NOFOLLOW);
    CHECK(fd >= 0 && fstat(fd, &status) == 0);
    CHECK(S_ISREG(status.st_mode) && (status.st_mode & 077) == 0);
    CHECK(read(fd, readback, sizeof(readback)) == GP_DS3_BACKUP_SIZE);
    CHECK(memcmp(record, readback, sizeof(record)) == 0);
    CHECK(close(fd) == 0);
    CHECK(unlinkat(dfd, name, 0) == 0);
    CHECK(close(dfd) == 0 && rmdir(dir) == 0);
    puts("DS3 backup format and durable storage tests passed");
    return 0;
}
