#include "gamepad/ds3_usb.h"
#include <string.h>

bool gp_hidraw_name(const char *name)
{
    const char *p;
    if (!name || strncmp(name, "hidraw", 6) != 0 || !name[6])
        return false;
    for (p = name + 6; *p; ++p)
        if (*p < '0' || *p > '9' || p - name >= GP_HANDLER_SIZE - 1)
            return false;
    return true;
}

bool gp_ds3_usb_parent(const gp_device *device, char *out, size_t capacity)
{
    const char *suffix, *p, *hid;
    size_t length;
    if (!device || !out || device->bus != 3 || device->vendor != 0x054c ||
        device->product != 0x0268 || !memchr(device->sysfs, 0, sizeof(device->sysfs)) ||
        strncmp(device->sysfs, "/devices/", 9) != 0 ||
        strstr(device->sysfs, "/../") || strstr(device->sysfs, "/./") || strstr(device->sysfs, "//"))
        return false;
    suffix = strstr(device->sysfs, "/input/input");
    if (!suffix || !suffix[12])
        return false;
    for (p = suffix + 12; *p; ++p)
        if (*p < '0' || *p > '9')
            return false;
    hid = suffix;
    while (hid > device->sysfs && hid[-1] != '/')
        --hid;
    /* Linux HID instance name: bus:vendor:product.instance. */
    if (suffix - hid < 16 || strncmp(hid, "0003:054C:0268.", 15) != 0)
        return false;
    for (p = hid + 15; p < suffix; ++p)
        if (!((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'F') ||
              (*p >= 'a' && *p <= 'f')))
            return false;
    length = (size_t)(suffix - device->sysfs);
    if (length >= capacity)
        return false;
    memcpy(out, device->sysfs, length);
    out[length] = '\0';
    return true;
}

static void print_address(FILE *out, const gp_bt_address *address)
{
    size_t i;
    for (i = 0; i < 6; ++i)
        fprintf(out, "%s%02X", i ? ":" : "", (unsigned)address->bytes[i]);
}

bool gp_ds3_usb_json(FILE *out, const gp_ds3_usb_info *info)
{
    if (!out || !info || !gp_bt_address_valid(&info->controller))
        return false;
    fputs("{\"returnValue\":true,\"controllerAddress\":\"", out);
    print_address(out, &info->controller);
    fputs("\",\"previousHost\":\"", out);
    print_address(out, &info->host);
    fputs("\",\"writeEnabled\":false}\n", out);
    return !ferror(out);
}
