#include "gamepad/ds3.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

static const gp_bt_address controller = {{2, 0, 0, 0, 0, 1}};
static const gp_bt_address old_host = {{2, 0, 0, 0, 0, 2}};
static const gp_bt_address new_host = {{2, 0, 0, 0, 0, 3}};
typedef struct {
    gp_bt_address controller, host;
    bool supported, backup_ok, ignore_write, disconnect_on_write, swap_on_backup;
    bool change_host_on_backup, fail_write, disconnect_after_f2, malformed_f5, wrong_f5_prefix;
    unsigned reads, writes, backups;
} fixture;

static fixture fresh(void)
{
    fixture f = {0};
    f.controller = controller; f.host = old_host;
    f.supported = true; f.backup_ok = true;
    return f;
}

static bool supported(void *context) { return ((fixture *)context)->supported; }
static int get(void *context, uint8_t id, uint8_t *data, size_t size)
{
    fixture *f = context;
    f->reads++;
    CHECK(data[0] == id);
    if (id == 0xf2 && size == GP_DS3_F2_LENGTH) {
        memcpy(data + 4, f->controller.bytes, 6);
        if (f->disconnect_after_f2) f->supported = false;
    } else if (id == 0xf5 && size == GP_DS3_F5_LENGTH) {
        memcpy(data + 2, f->host.bytes, 6);
        if (f->malformed_f5) return (int)size - 1;
        if (f->wrong_f5_prefix) data[0] = 0;
    } else
        return -1;
    return (int)size;
}

static int set(void *context, const uint8_t *data, size_t size)
{
    fixture *f = context;
    f->writes++;
    CHECK(f->backups == 1 && size == GP_DS3_F5_LENGTH && data[0] == 0xf5 && data[1] == 1);
    if (!f->ignore_write)
        memcpy(f->host.bytes, data + 2, 6);
    if (f->disconnect_on_write)
        f->supported = false;
    return f->fail_write ? -1 : (int)size;
}

static bool backup(void *context, const gp_ds3_pair_plan *plan)
{
    fixture *f = context;
    f->backups++;
    CHECK(memcmp(plan->previous_host.bytes, f->host.bytes, 6) == 0);
    if (f->swap_on_backup)
        f->controller.bytes[5]++;
    if (f->change_host_on_backup)
        f->host.bytes[5]++;
    return f->backup_ok;
}

int main(void)
{
    fixture f = fresh();
    gp_ds3_io io = {&f, supported, get, set, backup};
    gp_ds3_pair_plan plan;
    gp_bt_address decoded, invalid = {{0}};
    uint8_t report[GP_DS3_F2_LENGTH] = {0xf2};
    uint8_t feature[GP_DS3_F5_LENGTH], activation[GP_DS3_ACTIVATION_LENGTH];
    memcpy(report + 4, controller.bytes, 6);
    CHECK(gp_ds3_decode_identity(report, sizeof(report), &decoded));
    CHECK(memcmp(decoded.bytes, controller.bytes, 6) == 0);
    CHECK(!gp_ds3_decode_identity(report, 9, &decoded));
    CHECK(!gp_ds3_encode_host(&invalid, feature));
    CHECK(gp_ds3_encode_host(&new_host, feature));
    CHECK(feature[0] == 0xf5 && feature[1] == 1);
    CHECK(gp_ds3_decode_host(feature, sizeof(feature), &decoded));
    CHECK(memcmp(decoded.bytes, new_host.bytes, 6) == 0);
    {
        /* Raw device payload as returned by hidraw/IOKit GET_REPORT F5. */
        const uint8_t raw[GP_DS3_F5_LENGTH] = {0x01, 0x00, 0x1d, 0x0e, 0xc0, 0xc1, 0x19, 0x00};
        const uint8_t expected[6] = {0x1d, 0x0e, 0xc0, 0xc1, 0x19, 0x00};
        CHECK(gp_ds3_decode_host(raw, sizeof(raw), &decoded));
        CHECK(memcmp(decoded.bytes, expected, 6) == 0);
        CHECK(!gp_ds3_decode_host(raw, 7, &decoded));
        CHECK(!gp_ds3_decode_host(raw, 9, &decoded));
    }
    gp_ds3_activation(activation);
    CHECK(activation[0] == 0xf4 && activation[1] == 0x42 && activation[2] == 3 &&
          activation[3] == 0 && activation[4] == 0);
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_OK);
    CHECK(f.writes == 0 && f.backups == 0);
    CHECK(gp_ds3_commit(&io, &plan, false) == GP_DS3_CONFIRMATION_REQUIRED);
    CHECK(f.writes == 0);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_OK);
    CHECK(f.writes == 1 && f.backups == 1 && !plan.prepared);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_INVALID);
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_OK);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_OK && f.writes == 1);

    f = fresh(); f.backup_ok = false;
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_OK);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_BACKUP_REQUIRED && f.writes == 0);
    f = fresh();
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_OK);
    f.controller.bytes[5]++;
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_CHANGED && f.writes == 0);
    f = fresh(); f.swap_on_backup = true;
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_OK);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_CHANGED && f.writes == 0);
    f = fresh(); f.ignore_write = true;
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_OK);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_VERIFY_FAILED && f.writes == 1);
    f = fresh(); f.disconnect_on_write = true;
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_OK);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_WRITE_UNCERTAIN && f.writes == 1);
    f = fresh(); f.supported = false;
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_UNSUPPORTED && f.reads == 0);
    f = fresh(); f.disconnect_after_f2 = true;
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_CHANGED && f.reads == 1 && f.writes == 0);
    f = fresh(); f.malformed_f5 = true;
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_READ_FAILED && !plan.prepared);
    /* Real devices return the F5 payload without the report ID prefix
     * (hidraw and IOKit); the host is still read from offset 2. */
    f = fresh(); f.wrong_f5_prefix = true;
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_OK && plan.prepared);
    CHECK(f.reads == 2 && f.writes == 0 && f.backups == 0);
    f = fresh(); f.change_host_on_backup = true;
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_OK);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_CHANGED && f.writes == 0);
    f = fresh(); f.fail_write = true;
    CHECK(gp_ds3_prepare(&io, &new_host, &plan) == GP_DS3_OK);
    CHECK(gp_ds3_commit(&io, &plan, true) == GP_DS3_OK && f.writes == 1);
    f = fresh();
    CHECK(gp_ds3_prepare(&io, &controller, &plan) == GP_DS3_INVALID && !plan.prepared && f.writes == 0);
    puts("DS3 report and pairing transaction tests passed");
    return 0;
}
