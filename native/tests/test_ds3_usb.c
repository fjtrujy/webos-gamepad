#include "gamepad/ds3_usb.h"
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

int main(void)
{
    gp_device d = {0};
    char parent[GP_SYSFS_SIZE], json[256];
    gp_ds3_usb_info info = {{{2, 0, 0, 0, 0, 1}}, {{0}}};
    FILE *file;
    d.bus = 3; d.vendor = 0x054c; d.product = 0x0268;
    strcpy(d.sysfs, "/devices/usb1/1-1/0003:054C:0268.0001/input/input7");
    CHECK(gp_ds3_usb_parent(&d, parent, sizeof(parent)));
    CHECK(strcmp(parent, "/devices/usb1/1-1/0003:054C:0268.0001") == 0);
    CHECK(!gp_ds3_usb_parent(&d, parent, 10));
    d.bus = 5;
    CHECK(!gp_ds3_usb_parent(&d, parent, sizeof(parent)));
    d.bus = 3;
    strcpy(d.sysfs, "/devices/../0003:054C:0268.0001/input/input7");
    CHECK(!gp_ds3_usb_parent(&d, parent, sizeof(parent)));
    strcpy(d.sysfs, "/devices/usb1/0003:054C:0268.0001/input/input7/other");
    CHECK(!gp_ds3_usb_parent(&d, parent, sizeof(parent)));
    strcpy(d.sysfs, "/devices/usb1/0003:045E:028E.0001/input/input7");
    CHECK(!gp_ds3_usb_parent(&d, parent, sizeof(parent)));
    CHECK(gp_hidraw_name("hidraw7"));
    CHECK(!gp_hidraw_name("hidraw7/evil"));
    CHECK(!gp_hidraw_name("hidraw"));
    CHECK(!gp_hidraw_name("../hidraw0"));
    file = tmpfile();
    CHECK(file && gp_ds3_usb_json(file, &info));
    rewind(file);
    CHECK(fgets(json, sizeof(json), file));
    CHECK(strstr(json, "\"controllerAddress\":\"02:00:00:00:00:01\""));
    CHECK(strstr(json, "\"previousHost\":\"00:00:00:00:00:00\""));
    CHECK(strstr(json, "\"writeEnabled\":false"));
    fclose(file);
    puts("DS3 USB candidate tests passed");
    return 0;
}
