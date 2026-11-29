#include "gamepad/inventory.h"

#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

static const char usb[] =
    "I: Bus=0003 Vendor=054c Product=0268 Version=0111\n"
    "N: Name=\"Sony Controller\"\n"
    "U: Uniq=\n"
    "P: Phys=usb-fixture/input0\n"
    "S: Sysfs=/devices/fixture/input/input7\n"
    "H: Handlers=event7 js0 \n"
    "B: KEY=100000000 0 0 0 0\n";

static const char pad32[] =
    "I: Bus=0003 Vendor=054c Product=0268 Version=0111\n"
    "N: Name=\"Sony Controller\"\n"
    "H: Handlers=event7 js0 \n"
    "B: KEY=1 0 0 0 0 0 0 0 0 0\n";

static gp_result parse(const char *text, unsigned bits, gp_device *devices,
                       size_t cap, size_t *count)
{
    FILE *file = tmpfile();
    gp_result result;
    CHECK(file);
    CHECK(fputs(text, file) >= 0);
    rewind(file);
    result = gp_inventory_read(file, bits, devices, cap, count);
    fclose(file);
    return result;
}

int main(void)
{
    gp_device devices[GP_MAX_DEVICES];
    size_t count;
    char mixed[4096];
    const char *remote =
        "I: Bus=0005 Vendor=0001 Product=0002 Version=0001\n"
        "N: Name=\"Magic Remote\"\n"
        "H: Handlers=event0 mouse0\n"
        "B: KEY=10000 0 0\n\n";
    const char *lge_rcu =
        "I: Bus=0003 Vendor=0001 Product=0001 Version=0004\n"
        "N: Name=\"LGE RCU\"\n"
        "H: Handlers=kbd event1\n"
        "B: EV=7\n"
        "B: KEY=ffffffff ffffffff ffffffff ffffffff ffffffff ffffffff ffffffff ffffffff ffffffff fffffffe\n";
    const char *event_only =
        "I: Bus=0003 Vendor=045e Product=028e Version=0001\n"
        "N: Name=\"Event-only controller\"\n"
        "H: Handlers=event4\n"
        "B: KEY=100000000 0 0 0 0\n"
        "B: ABS=3\n";
    const char *keyboard =
        "I: Bus=0003 Vendor=0001 Product=0002 Version=0001\n"
        "N: Name=\"Keyboard\"\n"
        "H: Handlers=kbd event1\n"
        "B: KEY=ffffffff ffffffff ffffffff\n\n";
    const char *bt =
        "I: Bus=0005 Vendor=054c Product=0268 Version=0001\n"
        "N: Name=\"Pad \"B\"\\test\"\n"
        "U: Uniq=02:00:00:00:00:01\n"
        "H: Handlers=event8 js1\n"
        "B: KEY=100000000 0 0 0 0\n";

    CHECK(parse(usb, 64, devices, GP_MAX_DEVICES, &count) == GP_OK);
    CHECK(count == 1 && devices[0].vendor == 0x054c && devices[0].product == 0x0268);
    CHECK(strcmp(devices[0].event, "event7") == 0);
    CHECK(strcmp(devices[0].joystick, "js0") == 0);
    CHECK(strcmp(devices[0].physical, "usb-fixture/input0") == 0);
    CHECK(strcmp(devices[0].sysfs, "/devices/fixture/input/input7") == 0);
    CHECK(parse(pad32, 32, devices, GP_MAX_DEVICES, &count) == GP_OK);
    CHECK(count == 1);
    CHECK(parse(remote, 64, devices, GP_MAX_DEVICES, &count) == GP_OK && count == 0);
    CHECK(parse(lge_rcu, 32, devices, GP_MAX_DEVICES, &count) == GP_OK && count == 0);
    CHECK(parse(event_only, 64, devices, GP_MAX_DEVICES, &count) == GP_OK && count == 1);
    CHECK(devices[0].joystick[0] == '\0');
    CHECK(parse("I: Bus=0003 Vendor=054c Product=0268 Version=0001\nH: Handlers=kbd mouse0 event2\nB: KEY=100000000 0 0 0 0\nB: ABS=3\n", 64,
                devices, GP_MAX_DEVICES, &count) == GP_OK && count == 0);
    CHECK(parse(keyboard, 32, devices, GP_MAX_DEVICES, &count) == GP_OK && count == 0);
    snprintf(mixed, sizeof(mixed), "%s%s%s\n%s", remote, keyboard, usb, bt);
    CHECK(parse(mixed, 64, devices, GP_MAX_DEVICES, &count) == GP_OK && count == 2);
    CHECK(devices[0].bus == 3 && devices[1].bus == 5);
    CHECK(strcmp(devices[1].unique, "02:00:00:00:00:01") == 0);
    CHECK(parse(mixed, 64, devices, 1, &count) == GP_CAPACITY_EXCEEDED);
    CHECK(parse("I: Bus=0003 Vendor=xyz Product=0268 Version=0001\nH: Handlers=event1\nB: KEY=100000000 0 0 0 0\n", 64,
                devices, GP_MAX_DEVICES, &count) == GP_OK && count == 0);
    CHECK(parse("I: Bus=0003 Vendor=054c Product=0268 Version=0001\nH: Handlers=event1/evil\nB: KEY=100000000 0 0 0 0\n", 64,
                devices, GP_MAX_DEVICES, &count) == GP_OK && count == 0);
    CHECK(parse("I: Bus=0003 Vendor=054c Product=0268 Version=0001\nH: Handlers=event1\nB: KEY=nothex\n", 64,
                devices, GP_MAX_DEVICES, &count) == GP_OK && count == 0);
    CHECK(parse("", 64, devices, GP_MAX_DEVICES, &count) == GP_OK && count == 0);
    CHECK(parse(usb, 16, devices, GP_MAX_DEVICES, &count) == GP_INVALID_ARGUMENT);

    CHECK(parse(bt, 64, devices, GP_MAX_DEVICES, &count) == GP_OK && count == 1);
    {
        FILE *out = tmpfile();
        char json[2048];
        CHECK(out);
        CHECK(gp_inventory_json(out, devices, count) == GP_OK);
        rewind(out);
        CHECK(fgets(json, sizeof(json), out));
        CHECK(strstr(json, "\"returnValue\":true"));
        CHECK(strstr(json, "Pad \\\"B\\\"\\\\test"));
        fclose(out);
    }
    {
        FILE *out = tmpfile();
        char json[2048];
        CHECK(out);
        strcpy(devices[0].name, "Mando espa\xc3\xb1ol \xff");
        CHECK(gp_inventory_json(out, devices, count) == GP_OK);
        rewind(out);
        CHECK(fgets(json, sizeof(json), out));
        CHECK(strstr(json, "Mando espa\xc3\xb1ol \\ufffd"));
        memset(devices[0].name, 'x', sizeof(devices[0].name));
        CHECK(gp_inventory_json(out, devices, count) == GP_INVALID_ARGUMENT);
        fclose(out);
    }
    puts("Inventory tests passed");
    return 0;
}
