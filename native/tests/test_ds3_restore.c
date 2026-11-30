#include "gamepad/ds3_backup.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
static const gp_bt_address controller = {{2,0,0,0,0,1}};
static const gp_bt_address original = {{2,0,0,0,0,2}};
static const gp_bt_address target = {{2,0,0,0,0,3}};
typedef struct {
    gp_bt_address controller, host;
    uint8_t records[2][GP_DS3_BACKUP_SIZE];
    unsigned backups, writes;
    bool connected, fail_backup, unplug_on_write;
} fixture;
static bool connected(void *ctx) { return ((fixture *)ctx)->connected; }
static int get(void *ctx, uint8_t id, uint8_t *data, size_t size)
{
    fixture *f = ctx;
    if (!f->connected) return -1;
    if (id == 0xf2 && size == GP_DS3_F2_LENGTH) memcpy(data + 4, f->controller.bytes, 6);
    else if (id == 0xf5 && size == GP_DS3_F5_LENGTH) memcpy(data + 2, f->host.bytes, 6);
    else return -1;
    return (int)size;
}
static bool save(void *ctx, const gp_ds3_pair_plan *plan)
{
    fixture *f = ctx;
    if (f->fail_backup || f->backups >= 2 ||
        memcmp(f->host.bytes, plan->previous_host.bytes, 6)) return false;
    if (!gp_ds3_backup_encode(plan, f->records[f->backups])) return false;
    ++f->backups;
    return true;
}
static int set(void *ctx, const uint8_t *data, size_t size)
{
    fixture *f = ctx;
    CHECK(f->connected && f->backups > f->writes && size == GP_DS3_F5_LENGTH);
    CHECK(data[0] == 0xf5 && data[1] == 1);
    memcpy(f->host.bytes, data + 2, 6);
    ++f->writes;
    if (f->unplug_on_write) { f->connected = false; return -1; }
    return (int)size;
}
static fixture fresh(void)
{
    fixture f = {0};
    f.controller = controller; f.host = original; f.connected = true;
    return f;
}
int main(void)
{
    fixture f = fresh();
    gp_ds3_io io = {&f, connected, get, set, save};
    gp_ds3_pair_plan plan, decoded;
    uint8_t record[GP_DS3_BACKUP_SIZE], blank[GP_DS3_BACKUP_SIZE];
    CHECK(gp_ds3_prepare(&io, &target, &plan) == GP_DS3_OK);
    CHECK(gp_ds3_commit(&io, &plan, false) == GP_DS3_CONFIRMATION_REQUIRED && !f.writes);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_OK && f.writes == 1 && f.backups == 1);
    memcpy(record, f.records[0], sizeof(record));
    CHECK(!memcmp(f.host.bytes, target.bytes, 6));
    CHECK(gp_ds3_prepare_restore(&io, record, sizeof(record), &plan) == GP_DS3_OK);
    CHECK(gp_ds3_commit(&io, &plan, false) == GP_DS3_CONFIRMATION_REQUIRED && f.writes == 1);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_OK && f.writes == 2 && f.backups == 2);
    CHECK(!memcmp(f.host.bytes, original.bytes, 6));
    CHECK(gp_ds3_backup_decode(f.records[1], GP_DS3_BACKUP_SIZE, &decoded));
    CHECK(!decoded.prepared && !memcmp(decoded.previous_host.bytes, target.bytes, 6));
    CHECK(!memcmp(decoded.target_host.bytes, original.bytes, 6));
    CHECK(gp_ds3_prepare_restore(&io, record, sizeof(record), &plan) == GP_DS3_OK);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_OK && f.writes == 2); /* already restored */

    f = fresh();
    f.unplug_on_write = true;
    CHECK(gp_ds3_prepare(&io, &target, &plan) == GP_DS3_OK);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_WRITE_UNCERTAIN && f.writes == 1);
    CHECK(gp_ds3_prepare_restore(&io, f.records[0], GP_DS3_BACKUP_SIZE, &plan) == GP_DS3_UNSUPPORTED);
    f.connected = true; f.unplug_on_write = false;
    CHECK(gp_ds3_prepare_restore(&io, f.records[0], GP_DS3_BACKUP_SIZE, &plan) == GP_DS3_OK);
    f.fail_backup = true;
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_BACKUP_REQUIRED && f.writes == 1);
    f.fail_backup = false;
    CHECK(gp_ds3_prepare_restore(&io, f.records[0], GP_DS3_BACKUP_SIZE, &plan) == GP_DS3_OK);
    f.host.bytes[5] = 9;
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_CHANGED && f.writes == 1);
    CHECK(gp_ds3_prepare_restore(&io, record, sizeof(record), &plan) == GP_DS3_CHANGED && !plan.prepared);
    f.host = target; f.controller.bytes[5] = 8;
    CHECK(gp_ds3_prepare_restore(&io, record, sizeof(record), &plan) == GP_DS3_CHANGED && !plan.prepared);
    record[5] ^= 1;
    CHECK(gp_ds3_prepare_restore(&io, record, sizeof(record), &plan) == GP_DS3_INVALID && !plan.prepared);
    f = fresh();
    memset(f.host.bytes, 0, 6);
    CHECK(gp_ds3_prepare(&io, &target, &plan) == GP_DS3_OK);
    CHECK(gp_ds3_backup_encode(&plan, blank));
    CHECK(gp_ds3_prepare_restore(&io, blank, sizeof(blank), &plan) == GP_DS3_INVALID && !f.writes);
    puts("Simulated DS3 pair/restore round-trip, uncertain write, changed host and backup safeguards passed");
    return 0;
}
