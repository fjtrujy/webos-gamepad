#include "gamepad/snapshot.h"
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

int main(void)
{
    gp_snapshot state = {0};
    gp_device first = {0}, second;
    FILE *file;
    char json[2048];
    CHECK(gp_snapshot_add_button(&state, 0x130, true));
    CHECK(!gp_snapshot_add_button(&state, 0x130, false));
    CHECK(!gp_snapshot_add_button(&state, 30, true));
    CHECK(gp_snapshot_add_button(&state, 0x220, false));
    CHECK(gp_snapshot_add_axis(&state, 0, INT32_MIN, INT32_MIN, INT32_MAX, 0));
    CHECK(!gp_snapshot_add_axis(&state, 0, 0, 0, 1, 0));
    CHECK(!gp_snapshot_add_axis(&state, 1, 0, 1, 1, 0));
    CHECK(!gp_snapshot_add_axis(&state, 64, 0, 0, 1, 0));
    CHECK(!gp_snapshot_add_axis(&state, 1, 0, 0, 1, -1));
    CHECK(gp_snapshot_add_axis(&state, 1, 128, 0, 255, 4));
    file = tmpfile();
    CHECK(file);
    CHECK(gp_snapshot_json(file, &state));
    rewind(file);
    CHECK(fgets(json, sizeof(json), file));
    CHECK(strstr(json, "\"code\":304,\"pressed\":true"));
    CHECK(strstr(json, "\"value\":-2147483648"));
    CHECK(strstr(json, "\"maximum\":2147483647"));
    fclose(file);
    first.bus = 5; first.vendor = 0x054c; first.product = 0x0268;
    strcpy(first.name, "Fixture controller");
    strcpy(first.unique, "02:00:00:00:00:01");
    strcpy(first.event, "event7");
    strcpy(first.sysfs, "/devices/fixture/input/input7");
    second = first;
    CHECK(gp_device_matches(&first, &second));
    strcpy(second.unique, "02:00:00:00:00:02");
    CHECK(!gp_device_matches(&first, &second));
    second = first;
    strcpy(second.sysfs, "/devices/fixture/input/input8");
    CHECK(!gp_device_matches(&first, &second));
    second = first;
    strcpy(second.event, "event8");
    CHECK(!gp_device_matches(&first, &second));
    {
        gp_device rows[2],out;
        rows[0]=first;rows[1]=second;
        CHECK(!gp_inventory_unique_match(&first,rows,2,NULL)); /* same sysfs, another event */
        rows[1]=first;CHECK(!gp_inventory_unique_match(&first,rows,2,NULL)); /* duplicate */
        strcpy(rows[1].sysfs,"/devices/reused/input/input8");
        CHECK(!gp_inventory_unique_match(&first,rows,2,NULL)); /* same event */
        strcpy(rows[1].event,"event8");
        CHECK(gp_inventory_unique_match(&first,rows,2,&out)&&gp_device_matches(&out,&first));
        CHECK(!gp_inventory_unique_match(&first,rows+1,1,&out)&&gp_device_matches(&out,&first));
        CHECK(!gp_inventory_unique_match(&first,rows,GP_MAX_DEVICES+1,NULL));
    }
    puts("Snapshot tests passed");
    return 0;
}
