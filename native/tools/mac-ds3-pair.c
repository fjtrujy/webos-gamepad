/* gamepad-ds3-pair-mac: pair a USB-connected DualShock 3 (or a compatible
 * pad that enumerates as HID 054c:0268 on macOS) with a Bluetooth host,
 * such as an LG TV, by writing the F5 host-address feature report.
 *
 *   gamepad-ds3-pair-mac                         inspect only (no write)
 *   gamepad-ds3-pair-mac AA:BB:CC:DD:EE:FF --confirm
 *
 * Uses the shared gp_ds3_prepare/gp_ds3_commit transaction: identity and
 * current host are re-read before the write, a durable private backup of
 * the previous host is required, exactly one write is sent and the result
 * is verified by readback. Never retries automatically. */
#include "gamepad/ds3.h"
#include "gamepad/ds3_backup.h"
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDManager.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    IOHIDManagerRef manager;
    IOHIDDeviceRef device;
    long location;
    int backup_dir;
} pair_context;

static long property(IOHIDDeviceRef device, CFStringRef key)
{
    CFTypeRef value = IOHIDDeviceGetProperty(device, key);
    long out = -1;
    if (value && CFGetTypeID(value) == CFNumberGetTypeID() &&
        !CFNumberGetValue((CFNumberRef)value, kCFNumberLongType, &out)) out = -1;
    return out;
}

static bool is_usb(IOHIDDeviceRef device)
{
    CFTypeRef value = IOHIDDeviceGetProperty(device, CFSTR(kIOHIDTransportKey));
    return value && CFGetTypeID(value) == CFStringGetTypeID() &&
        CFStringCompare((CFStringRef)value, CFSTR("USB"), 0) == kCFCompareEqualTo;
}

/* Exactly one USB 054c:0268 game controller; returns it retained. */
static IOHIDDeviceRef find_one(IOHIDManagerRef manager, int *matches)
{
    CFSetRef devices = IOHIDManagerCopyDevices(manager);
    IOHIDDeviceRef found = NULL;
    *matches = 0;
    if (!devices) return NULL;
    CFIndex count = CFSetGetCount(devices);
    const void **list = count > 0 && count <= 128 ? calloc((size_t)count, sizeof(*list)) : NULL;
    if (list) {
        CFSetGetValues(devices, list);
        for (CFIndex i = 0; i < count; ++i) {
            IOHIDDeviceRef d = (IOHIDDeviceRef)list[i];
            if (property(d, CFSTR(kIOHIDVendorIDKey)) != 0x054c ||
                property(d, CFSTR(kIOHIDProductIDKey)) != 0x0268 || !is_usb(d)) continue;
            if (!IOHIDDeviceConformsTo(d, 1, 4) && !IOHIDDeviceConformsTo(d, 1, 5)) continue;
            found = d; ++*matches;
        }
        free(list);
    }
    if (*matches != 1) found = NULL;
    if (found) CFRetain(found);
    CFRelease(devices);
    return found;
}

static bool check_usb(void *context)
{
    pair_context *c = context;
    int matches = 0;
    IOHIDDeviceRef now = find_one(c->manager, &matches);
    bool same = now && CFEqual(now, c->device) && property(now, CFSTR(kIOHIDLocationIDKey)) == c->location;
    if (now) CFRelease(now);
    return same;
}

/* IOKit numbered feature reports are report-ID-inclusive, matching the
 * hidraw representation used by the shared decoder. */
static int get_feature(void *context, uint8_t report_id, uint8_t *data, size_t size)
{
    pair_context *c = context;
    CFIndex length = (CFIndex)size;
    memset(data, 0, size);
    data[0] = report_id;
    IOReturn ret = IOHIDDeviceGetReport(c->device, kIOHIDReportTypeFeature, report_id, data, &length);
    if (ret != kIOReturnSuccess || length <= 0 || (size_t)length > size) return -1;
    return (int)length;
}

static int set_feature(void *context, const uint8_t *data, size_t size)
{
    pair_context *c = context;
    if (!size || data[0] != 0xf5) return -1;
    IOReturn ret = IOHIDDeviceSetReport(c->device, kIOHIDReportTypeFeature, data[0], data, (CFIndex)size);
    return ret == kIOReturnSuccess ? (int)size : -1;
}

static bool save_backup(void *context, const gp_ds3_pair_plan *plan)
{
    return gp_ds3_backup_save(((pair_context *)context)->backup_dir, plan);
}

static bool parse_address(const char *s, gp_bt_address *out)
{
    unsigned b[6];
    char tail;
    if (!s || strlen(s) != 17 ||
        sscanf(s, "%2x:%2x:%2x:%2x:%2x:%2x%c", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5], &tail) != 6) return false;
    for (int i = 0; i < 6; ++i) out->bytes[i] = (uint8_t)b[i];
    return gp_bt_address_valid(out);
}

static void print_address(const char *label, const gp_bt_address *a)
{
    printf("%s %02x:%02x:%02x:%02x:%02x:%02x\n", label, a->bytes[0], a->bytes[1], a->bytes[2],
           a->bytes[3], a->bytes[4], a->bytes[5]);
}

static int open_backup_dir(void)
{
    const char *home = getenv("HOME");
    char path[1024];
    const char *parts[] = {"/Library", "/Library/Application Support", "/Library/Application Support/webos-gamepad",
                           "/Library/Application Support/webos-gamepad/ds3-backups"};
    if (!home || home[0] != '/') return -1;
    for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); ++i) {
        if (snprintf(path, sizeof(path), "%s%s", home, parts[i]) >= (int)sizeof(path)) return -1;
        if (mkdir(path, i >= 2 ? 0700 : 0755) && errno != EEXIST) return -1;
    }
    int fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    struct stat st;
    if (fd >= 0 && (fstat(fd, &st) || st.st_uid != getuid() || (st.st_mode & 0077))) { close(fd); fd = -1; }
    if (fd >= 0) printf("backup directory %s\n", path);
    return fd;
}

static const char *result_text(gp_ds3_result r)
{
    switch (r) {
    case GP_DS3_OK: return "ok";
    case GP_DS3_INVALID: return "invalid request";
    case GP_DS3_UNSUPPORTED: return "controller missing, ambiguous or replaced";
    case GP_DS3_READ_FAILED: return "feature report read failed (unsupported controller?)";
    case GP_DS3_CHANGED: return "controller identity or host changed; nothing written";
    case GP_DS3_CONFIRMATION_REQUIRED: return "confirmation required";
    case GP_DS3_BACKUP_REQUIRED: return "could not save backup; nothing written";
    case GP_DS3_WRITE_UNCERTAIN: return "write outcome uncertain; inspect again before retrying";
    case GP_DS3_VERIFY_FAILED: return "controller did not keep the new host";
    }
    return "unknown";
}

int main(int argc, char **argv)
{
    pair_context c = {0};
    gp_ds3_io io = {&c, check_usb, get_feature, set_feature, save_backup};
    gp_bt_address target, controller, host;
    gp_ds3_pair_plan plan;
    gp_ds3_result r;
    int matches = 0, status = 1;
    bool write = argc == 3 && !strcmp(argv[2], "--confirm");
    c.backup_dir = -1;
    if (!(argc == 1 || write) || (write && !parse_address(argv[1], &target))) {
        fputs("Usage: gamepad-ds3-pair-mac [HOST_BT_ADDRESS --confirm]\n"
              "Without arguments, show the USB DS3's Bluetooth address and paired host.\n", stderr);
        return 2;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    c.manager = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
    if (!c.manager) return 1;
    IOHIDManagerSetDeviceMatching(c.manager, NULL);
    c.device = find_one(c.manager, &matches);
    if (!c.device) { fprintf(stderr, "Expected one USB 054c:0268 controller, found %d\n", matches); goto done; }
    c.location = property(c.device, CFSTR(kIOHIDLocationIDKey));
    if (IOHIDDeviceOpen(c.device, kIOHIDOptionsTypeNone) != kIOReturnSuccess) { fputs("IOHIDDeviceOpen failed\n", stderr); goto done; }
    if (!write) {
        r = gp_ds3_inspect(&io, &controller, &host);
        if (r != GP_DS3_OK) { fprintf(stderr, "inspect: %s\n", result_text(r)); goto done; }
        print_address("controller", &controller);
        print_address("paired host", &host);
        status = 0; goto done;
    }
    c.backup_dir = open_backup_dir();
    if (c.backup_dir < 0) { fputs("cannot open private backup directory\n", stderr); goto done; }
    r = gp_ds3_prepare(&io, &target, &plan);
    if (r != GP_DS3_OK) { fprintf(stderr, "prepare: %s\n", result_text(r)); goto done; }
    print_address("controller", &plan.controller);
    print_address("previous host", &plan.previous_host);
    print_address("new host", &plan.target_host);
    r = gp_ds3_commit(&io, &plan, true);
    printf("pairing: %s\n", result_text(r));
    status = r == GP_DS3_OK ? 0 : 1;
done:
    if (c.backup_dir >= 0) close(c.backup_dir);
    if (c.device) { IOHIDDeviceClose(c.device, kIOHIDOptionsTypeNone); CFRelease(c.device); }
    CFRelease(c.manager);
    return status;
}
