#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDManager.h>
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gamepad/ds3_input.h"

#define MAX_ELEMENTS 512
#define MAX_REPORT 4096
#define MAX_CONTROLS 256

typedef struct {
    uint64_t count, changes;
    long min, max, last;
} stats;
typedef struct {
    IOHIDElementCookie cookie;
    uint32_t page, usage, report;
    long logical_min, logical_max;
    uint64_t opaque_values;
    CFIndex opaque_length;
    stats values;
} element;
typedef struct {
    element elements[MAX_ELEMENTS];
    size_t count;
    uint64_t reports, report_errors, unknown_values, value_errors;
    size_t report_min, report_max;
    uint64_t report_ids[256];
    stats report_bytes[64];
    uint8_t report_buffer[MAX_REPORT];
    bool ds3_candidate;
    uint64_t ds3_reports;
    uint32_t ds3_pressed, ds3_changed, ds3_last;
    uint64_t start_ms, first_report_ms;
    bool removed;
} capture;

static uint64_t milliseconds(void);

static void record(stats *s, long v)
{
    if (!s->count) s->min = s->max = v;
    else {
        if (v != s->last) ++s->changes;
        if (v < s->min) s->min = v;
        if (v > s->max) s->max = v;
    }
    s->last = v;
    ++s->count;
}

static bool number(const char *text, int base, unsigned long max, unsigned long *out)
{
    char *end;
    if (!text[0] || text[0] == '-' || text[0] == '+' || isspace((unsigned char)text[0])) return false;
    errno = 0;
    *out = strtoul(text, &end, base);
    return !errno && !*end && *out <= max;
}

static long property(IOHIDDeviceRef d, CFStringRef key)
{
    CFTypeRef p = IOHIDDeviceGetProperty(d, key);
    long result = -1;
    if (p && CFGetTypeID(p) == CFNumberGetTypeID())
        if (!CFNumberGetValue((CFNumberRef)p, kCFNumberLongType, &result)) return -1;
    return result;
}

static bool is_usb(IOHIDDeviceRef d)
{
    CFTypeRef p = IOHIDDeviceGetProperty(d, CFSTR(kIOHIDTransportKey));
    return p && CFGetTypeID(p) == CFStringGetTypeID() && CFEqual(p, CFSTR("USB"));
}

static void value_callback(void *context, IOReturn result, void *sender, IOHIDValueRef value)
{
    capture *c = context;
    IOHIDElementCookie cookie;
    size_t i;
    (void)sender;
    if (result != kIOReturnSuccess || !value) { ++c->value_errors; return; }
    cookie = IOHIDElementGetCookie(IOHIDValueGetElement(value));
    for (i = 0; i < c->count; ++i) if (c->elements[i].cookie == cookie) {
        CFIndex length = IOHIDValueGetLength(value);
        if (length <= 0 || (size_t)length > sizeof(CFIndex)) {
            ++c->elements[i].opaque_values;
            c->elements[i].opaque_length = length;
            return;
        }
        record(&c->elements[i].values, IOHIDValueGetIntegerValue(value));
        return;
    }
    ++c->unknown_values;
}

static void report_callback(void *context, IOReturn result, void *sender, IOHIDReportType type,
                            uint32_t id, uint8_t *report, CFIndex length)
{
    capture *c = context;
    (void)sender;
    if (result != kIOReturnSuccess || type != kIOHIDReportTypeInput || length <= 0 ||
        length > MAX_REPORT || id > 255) { ++c->report_errors; return; }
    if (!c->reports || (size_t)length < c->report_min) c->report_min = (size_t)length;
    if (!c->reports) c->first_report_ms = milliseconds();
    if ((size_t)length > c->report_max) c->report_max = (size_t)length;
    ++c->reports;
    ++c->report_ids[id];
    if (c->ds3_candidate && id == 1) {
        gp_ds3_usb_input input;
        if (gp_ds3_decode_usb_input(report, (size_t)length, &input)) {
            if (c->ds3_reports) c->ds3_changed |= c->ds3_last ^ input.buttons;
            c->ds3_pressed |= input.buttons;
            c->ds3_last = input.buttons;
            ++c->ds3_reports;
        }
    }
    if (id == 1) for (CFIndex i = 0; i < length && i < 64; ++i)
        record(&c->report_bytes[i], report[i]);
}

static void removed(void *context, IOReturn result, void *sender)
{
    (void)result; (void)sender;
    ((capture *)context)->removed = true;
}

static bool elements(IOHIDDeviceRef d, capture *c)
{
    CFArrayRef a = IOHIDDeviceCopyMatchingElements(d, NULL, kIOHIDOptionsTypeNone);
    CFIndex i;
    if (!a) return false;
    for (i = 0; i < CFArrayGetCount(a); ++i) {
        IOHIDElementRef e = (IOHIDElementRef)CFArrayGetValueAtIndex(a, i);
        IOHIDElementType type = IOHIDElementGetType(e);
        if (type < kIOHIDElementTypeInput_Misc || type > kIOHIDElementTypeInput_ScanCodes) continue;
        if (c->count == MAX_ELEMENTS) { CFRelease(a); return false; }
        element *v = &c->elements[c->count++];
        v->cookie = IOHIDElementGetCookie(e);
        v->page = IOHIDElementGetUsagePage(e);
        v->usage = IOHIDElementGetUsage(e);
        v->report = IOHIDElementGetReportID(e);
        v->logical_min = IOHIDElementGetLogicalMin(e);
        v->logical_max = IOHIDElementGetLogicalMax(e);
    }
    CFRelease(a);
    return c->count != 0;
}

static void print_stats(const stats *s)
{
    printf("samples=%" PRIu64 " changes=%" PRIu64, s->count, s->changes);
    if (s->count) printf(" min=%ld max=%ld", s->min, s->max);
    putchar('\n');
}

static uint64_t milliseconds(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return 0;
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

int main(int argc, char **argv)
{
    unsigned long vid, pid, seconds = 90;
    IOHIDManagerRef manager = NULL;
    IOHIDDeviceRef device = NULL;
    CFSetRef devices = NULL;
    const void **list = NULL;
    capture c = {0};
    stats buttons[MAX_CONTROLS] = {{0}}, axes[MAX_CONTROLS] = {{0}}, hats[MAX_CONTROLS] = {{0}};
    SDL_Joystick *joy = NULL;
    bool opened = false, sdl = false, scheduled = false, use_sdl = false, activate_f2 = false, activate_f5 = false;
    int status = 1, nb = 0, na = 0, nh = 0, i, index = -1, matches = 0;
    uint64_t start, now, deadline, next;
    if (argc == 2 && !strcmp(argv[1], "--help")) {
        puts("Usage: gamepad-mac-diagnostic VID PID [seconds:1..120] [--sdl | --ds3-usb-f2 | --ds3-usb-f5]\nHex IDs, exactly one USB joystick/gamepad; IOKit only by default. Optional SDL comparison uses library-managed input initialization. DS3-only feature reads may activate USB input; no feature or pairing host is written.");
        return 0;
    }
    if (argc == 5 && !strcmp(argv[4], "--sdl")) use_sdl = true;
    if (argc == 5 && !strcmp(argv[4], "--ds3-usb-f2")) activate_f2 = true;
    if (argc == 5 && !strcmp(argv[4], "--ds3-usb-f5")) activate_f5 = true;
    if (argc < 3 || argc > 5 || (argc == 5 && !use_sdl && !activate_f2 && !activate_f5) || !number(argv[1], 16, 65535, &vid) || !vid ||
        !number(argv[2], 16, 65535, &pid) || !pid ||
        (argc >= 4 && (!number(argv[3], 10, 120, &seconds) || !seconds))) return 2;
    if ((activate_f2 || activate_f5) && (vid != 0x054c || pid != 0x0268)) return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    manager = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
    if (!manager) goto done;
    int v = (int)vid, p = (int)pid;
    CFNumberRef vendor = CFNumberCreate(NULL, kCFNumberIntType, &v);
    CFNumberRef product = CFNumberCreate(NULL, kCFNumberIntType, &p);
    if (!vendor || !product) { if (vendor) CFRelease(vendor); if (product) CFRelease(product); goto done; }
    const void *keys[] = {CFSTR(kIOHIDVendorIDKey), CFSTR(kIOHIDProductIDKey), CFSTR(kIOHIDTransportKey)};
    const void *vals[] = {vendor, product, CFSTR("USB")};
    CFDictionaryRef matching = CFDictionaryCreate(NULL, keys, vals, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(vendor); CFRelease(product);
    if (!matching) goto done;
    IOHIDManagerSetDeviceMatching(manager, matching);
    CFRelease(matching);
    devices = IOHIDManagerCopyDevices(manager);
    if (!devices || CFSetGetCount(devices) <= 0 || CFSetGetCount(devices) > 128) goto done;
    CFIndex count = CFSetGetCount(devices);
    list = calloc((size_t)count, sizeof(*list));
    if (!list) goto done;
    CFSetGetValues(devices, list);
    for (CFIndex j = 0; j < count; ++j) {
        IOHIDDeviceRef d = (IOHIDDeviceRef)list[j];
        if (property(d, CFSTR(kIOHIDVendorIDKey)) != (long)vid || property(d, CFSTR(kIOHIDProductIDKey)) != (long)pid || !is_usb(d)) continue;
        if (!IOHIDDeviceConformsTo(d, 1, 4) && !IOHIDDeviceConformsTo(d, 1, 5)) continue;
        device = d; ++matches;
    }
    if (matches != 1) { fprintf(stderr, "Expected one matching USB game controller, found %d\n", matches); goto done; }
    printf("IOKit %04lx:%04lx location=%lx\n", vid, pid, property(device, CFSTR(kIOHIDLocationIDKey)));
    long report_size = property(device, CFSTR(kIOHIDMaxInputReportSizeKey));
    c.ds3_candidate = vid == 0x054c && pid == 0x0268 && report_size == GP_DS3_USB_INPUT_LENGTH;
    if (report_size <= 0 || report_size > MAX_REPORT || !elements(device, &c)) { fputs("Unsupported report or element count\n", stderr); goto done; }
    IOReturn ret = IOHIDDeviceOpen(device, kIOHIDOptionsTypeNone);
    if (ret != kIOReturnSuccess) { fprintf(stderr, "IOHIDDeviceOpen: 0x%08x\n", (unsigned)ret); goto done; }
    opened = true;
    c.start_ms = milliseconds();
    if (!c.start_ms) goto done;
    IOHIDDeviceRegisterRemovalCallback(device, removed, &c);
    IOHIDDeviceRegisterInputValueCallback(device, value_callback, &c);
    IOHIDDeviceRegisterInputReportCallback(device, c.report_buffer, report_size, report_callback, &c);
    IOHIDDeviceScheduleWithRunLoop(device, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    scheduled = true;
    printf("IOKit input elements=%zu max_report=%ld\n", c.count, report_size);
    if (activate_f2 || activate_f5) {
        /* GET_REPORT F2/F5 can move a DS3 into USB operational mode.
         * Never set feature reports, print the identity bytes, or auto-retry.
         * A successful query does not prove that input will follow. */
        uint8_t feature[18] = {0};
        CFIndex capacity = activate_f5 ? 9 : sizeof(feature);
        CFIndex length = capacity;
        uint32_t report_id = activate_f5 ? 0xf5 : 0xf2;
        if (report_size != 49) {
            fputs("Unexpected DS3 input report size; refusing feature query\n", stderr);
            goto done;
        }
        ret = IOHIDDeviceGetReport(device, kIOHIDReportTypeFeature, report_id, feature, &length);
        printf("DS3 USB %02X GET_REPORT result=0x%08x length=%ld\n", report_id, (unsigned)ret, (long)length);
        if (ret != kIOReturnSuccess || length <= 0 || length > capacity) goto done;
    }
    if (use_sdl) {
        SDL_SetMainReady();
        SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI, "0", SDL_HINT_OVERRIDE);
        SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_IOKIT, "1", SDL_HINT_OVERRIDE);
        SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_MFI, "0", SDL_HINT_OVERRIDE);
        SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1", SDL_HINT_OVERRIDE);
    }
    if (use_sdl && SDL_Init(SDL_INIT_JOYSTICK) == 0) {
        sdl = true; matches = 0;
        for (i = 0; i < SDL_NumJoysticks(); ++i) {
            if (SDL_JoystickGetDeviceVendor(i) == vid && SDL_JoystickGetDeviceProduct(i) == pid) { index = i; ++matches; }
        }
        if (matches == 1) joy = SDL_JoystickOpen(index);
        if (joy) {
            nb = SDL_JoystickNumButtons(joy); na = SDL_JoystickNumAxes(joy); nh = SDL_JoystickNumHats(joy);
            if (nb < 0 || na < 0 || nh < 0 || nb > MAX_CONTROLS || na > MAX_CONTROLS || nh > MAX_CONTROLS) goto done;
            printf("SDL buttons=%d axes=%d hats=%d mapped=%d\n", nb, na, nh, SDL_IsGameController(index));
        } else printf("SDL unavailable: matching devices=%d error=%s\n", matches, SDL_GetError());
    } else if (use_sdl) printf("SDL init unavailable: %s\n", SDL_GetError());
    start = milliseconds();
    if (!start) goto done;
    deadline = start + seconds * 1000;
    next = start + 10000;
    printf("CAPTURE READY: %lu seconds\n", seconds);
    while (!c.removed && (now = milliseconds()) >= start && now < deadline) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, false);
        if (joy) {
            SDL_JoystickUpdate();
            if (!SDL_JoystickGetAttached(joy)) break;
            for (i = 0; i < nb; ++i) record(&buttons[i], SDL_JoystickGetButton(joy, i));
            for (i = 0; i < na; ++i) record(&axes[i], SDL_JoystickGetAxis(joy, i));
            for (i = 0; i < nh; ++i) record(&hats[i], SDL_JoystickGetHat(joy, i));
        }
        if (milliseconds() >= next) { printf("progress reports=%" PRIu64 "\n", c.reports); next += 10000; }
    }
    now = milliseconds();
    printf("RESULT elapsed_ms=%" PRIu64 " reports=%" PRIu64 " length=%zu..%zu report_errors=%" PRIu64 " value_errors=%" PRIu64 " unknown_values=%" PRIu64 " removed=%d\n", now >= start ? now - start : 0, c.reports, c.report_min, c.report_max, c.report_errors, c.value_errors, c.unknown_values, c.removed);
    if (c.reports && c.first_report_ms >= c.start_ms)
        printf("first_report_since_open_ms=%" PRIu64 "\n", c.first_report_ms - c.start_ms);
    if (c.ds3_candidate) printf("DS3 candidate layout reports=%" PRIu64 " pressed_mask=%05" PRIx32 " changed_mask=%05" PRIx32 "\n", c.ds3_reports, c.ds3_pressed, c.ds3_changed);
    for (i = 0; i < 256; ++i) if (c.report_ids[i]) printf("report id=%d count=%" PRIu64 "\n", i, c.report_ids[i]);
    for (i = 0; i < 64; ++i) if (c.report_bytes[i].count) {
        printf("report 1 byte %d ", i); print_stats(&c.report_bytes[i]);
    }
    for (size_t j = 0; j < c.count; ++j) {
        element *e = &c.elements[j];
        printf("HID page=%x usage=%x report=%u cookie=%u logical=%ld..%ld ", e->page, e->usage, e->report, (unsigned)e->cookie, e->logical_min, e->logical_max);
        print_stats(&e->values);
        if (e->opaque_values) printf("HID opaque cookie=%u count=%" PRIu64 " last_length=%ld\n", (unsigned)e->cookie, e->opaque_values, (long)e->opaque_length);
    }
    for (i = 0; i < nb; ++i) { printf("SDL button %d ", i); print_stats(&buttons[i]); }
    for (i = 0; i < na; ++i) { printf("SDL axis %d ", i); print_stats(&axes[i]); }
    for (i = 0; i < nh; ++i) { printf("SDL hat %d ", i); print_stats(&hats[i]); }
    status = !c.removed && now >= deadline && c.reports && !c.report_errors && !c.value_errors &&
        (!use_sdl || (joy && SDL_JoystickGetAttached(joy))) ? 0 : 1;
done:
    if (joy) SDL_JoystickClose(joy);
    if (sdl) SDL_Quit();
    if (scheduled) IOHIDDeviceUnscheduleFromRunLoop(device, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    if (opened) IOHIDDeviceClose(device, kIOHIDOptionsTypeNone);
    free(list);
    if (devices) CFRelease(devices);
    if (manager) CFRelease(manager);
    return status;
}
