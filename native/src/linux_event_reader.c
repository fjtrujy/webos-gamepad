#define _XOPEN_SOURCE 700
#include "event_reader_internal.h"
#include "gamepad/feedback.h"
#include <stdlib.h>
#include <string.h>

#ifdef GAMEPAD_HAVE_EVDEV
#include "linux_snapshot_internal.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

struct gp_linux_event_reader {
    int fd;
    gp_device device;
    gp_event_stream stream;
};

static bool fresh_candidate(const gp_device *selected)
{
    gp_device *devices = calloc(GP_MAX_DEVICES, sizeof(*devices));
    FILE *file;
    size_t count = 0, i, matches = 0;
    if (!devices) return false;
    file = fopen("/proc/bus/input/devices", "r");
    if (file) {
        if (gp_inventory_read(file, sizeof(unsigned long) * CHAR_BIT, devices, GP_MAX_DEVICES, &count) == GP_OK)
            for (i = 0; i < count; ++i)
                if (gp_device_matches(selected, &devices[i])) ++matches;
        fclose(file);
    }
    free(devices);
    return matches == 1;
}

static bool valid_event(const char *event)
{
    size_t i;
    if (strncmp(event, "event", 5) || !event[5]) return false;
    for (i = 5; i < GP_HANDLER_SIZE; ++i) {
        if (!event[i]) return true;
        if (event[i] < '0' || event[i] > '9') return false;
    }
    return false;
}

static bool same_node(const gp_linux_event_reader *r)
{
    char path[128], expected[GP_SYSFS_SIZE + 5], resolved[PATH_MAX], extra;
    struct stat status;
    unsigned maj, min;
    int fields;
    FILE *file;
    if (fstat(r->fd, &status) < 0 || !S_ISCHR(status.st_mode)) return false;
    snprintf(path, sizeof(path), "/sys/class/input/%s/device", r->device.event);
    snprintf(expected, sizeof(expected), "/sys%s", r->device.sysfs);
    if (!realpath(path, resolved) || strcmp(resolved, expected)) return false;
    snprintf(path, sizeof(path), "/sys/class/input/%s/dev", r->device.event);
    file = fopen(path, "r");
    if (!file) return false;
    fields = fscanf(file, "%u:%u %c", &maj, &min, &extra);
    fclose(file);
    return fields == 2 && maj == major(status.st_rdev) && min == minor(status.st_rdev);
}

static int control(void *context, unsigned long request, void *argument)
{
    gp_linux_event_reader *r = context;
    return ioctl(r->fd, request, argument);
}

static gp_snapshot_result resnapshot(void *context, gp_snapshot *out)
{
    gp_linux_event_reader *r = context;
    if (!same_node(r)) return GP_SNAPSHOT_GONE;
    return gp_linux_read_state(control, r, &r->device, out);
}

static int read_events(void *context, gp_event *out, size_t capacity)
{
    gp_linux_event_reader *r = context;
    struct input_event events[32];
    ssize_t bytes;
    size_t i, count;
    unsigned retries = 0;
    if (!capacity || capacity > 32) return -1;
    do { bytes = read(r->fd, events, capacity * sizeof(events[0])); }
    while (bytes < 0 && errno == EINTR && ++retries < 4);
    if (bytes < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return 0;
    if (bytes <= 0 || (size_t)bytes % sizeof(events[0])) return -1;
    count = (size_t)bytes / sizeof(events[0]);
    if (count > capacity) return -1;
    for (i = 0; i < count; ++i)
        out[i] = (gp_event){events[i].type, events[i].code, events[i].value};
    return (int)count;
}

gp_snapshot_result gp_linux_event_open(const gp_device *selected, gp_linux_event_reader **out)
{
    gp_linux_event_reader *r;
    gp_snapshot initial;
    gp_event ignored[32];
    gp_snapshot_result result = GP_SNAPSHOT_IO;
    char path[sizeof("/dev/input/") + GP_HANDLER_SIZE];
    unsigned batch;
    int n = -1;
    if (!out) return GP_SNAPSHOT_INVALID;
    *out = NULL;
    if (!selected || !valid_event(selected->event) || (selected->bus != 3 && selected->bus != 5) ||
        !memchr(selected->sysfs, 0, sizeof(selected->sysfs)) ||
        !memchr(selected->name, 0, sizeof(selected->name)) ||
        !memchr(selected->unique, 0, sizeof(selected->unique)) ||
        !memchr(selected->physical, 0, sizeof(selected->physical))) return GP_SNAPSHOT_INVALID;
    if (!fresh_candidate(selected)) return GP_SNAPSHOT_GONE;
    r = calloc(1, sizeof(*r));
    if (!r) return GP_SNAPSHOT_IO;
    r->device = *selected;
    snprintf(path, sizeof(path), "/dev/input/%s", selected->event);
    r->fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (r->fd < 0) {
        result = errno == EACCES || errno == EPERM ? GP_SNAPSHOT_PERMISSION : GP_SNAPSHOT_GONE;
        goto failed;
    }
    result = resnapshot(r, &initial);
    if (result != GP_SNAPSHOT_OK) goto failed;
    /* Establish a fresh baseline rather than replaying pre-baseline events.
     * If the queue cannot be drained within the bound, fail closed. */
    for (batch = 0; batch < 8; ++batch)
        if ((n = read_events(r, ignored, 32)) <= 0) break;
    if (n != 0) { result = GP_SNAPSHOT_IO; goto failed; }
    result = resnapshot(r, &initial);
    if (result != GP_SNAPSHOT_OK) goto failed;
    if (!fresh_candidate(selected)) { result = GP_SNAPSHOT_GONE; goto failed; }
    if (!gp_event_stream_init(&r->stream, &initial)) { result = GP_SNAPSHOT_IO; goto failed; }
    *out = r;
    return GP_SNAPSHOT_OK;
failed:
    gp_linux_event_close(r);
    return result;
}

int gp_linux_event_fd(const gp_linux_event_reader *r)
{
    return r && r->stream.valid ? r->fd : -1;
}

gp_snapshot_result gp_linux_event_pump(gp_linux_event_reader *r, gp_frame_fn callback, void *context)
{
    if (!r || !r->stream.valid) return GP_SNAPSHOT_INVALID;
    if (!same_node(r)) {
        gp_event_stream_disconnect(&r->stream);
        return GP_SNAPSHOT_GONE;
    }
    return gp_event_pump(&r->stream, read_events, resnapshot, r, callback, context);
}

bool gp_linux_event_snapshot(const gp_linux_event_reader *r, gp_snapshot *out)
{
    return r && gp_event_stream_snapshot(&r->stream, out);
}

gp_snapshot_result gp_linux_feedback(const gp_device *device, gp_feedback *out)
{
    gp_linux_event_reader *r = NULL;
    gp_snapshot_result result;
    gp_feedback fresh = {GP_RUMBLE_UNKNOWN, -1};
    if (!out) return GP_SNAPSHOT_INVALID;
    *out = fresh;
    result = gp_linux_event_open(device, &r);
    if (result != GP_SNAPSHOT_OK) return result;
    if (!same_node(r)) result = GP_SNAPSHOT_GONE;
    else result = gp_linux_read_feedback(control, r, &fresh);
    if (!same_node(r) || !fresh_candidate(device)) result = GP_SNAPSHOT_GONE;
    gp_linux_event_close(r);
    if (result == GP_SNAPSHOT_OK) *out = fresh;
    return result;
}

void gp_linux_event_close(gp_linux_event_reader *r)
{
    if (r) {
        if (r->fd >= 0) close(r->fd);
        free(r);
    }
}
#else
gp_snapshot_result gp_linux_event_open(const gp_device *selected, gp_linux_event_reader **out)
{
    (void)selected;
    if (out) *out = NULL;
    return GP_SNAPSHOT_UNSUPPORTED;
}
int gp_linux_event_fd(const gp_linux_event_reader *r) { (void)r; return -1; }
gp_snapshot_result gp_linux_event_pump(gp_linux_event_reader *r, gp_frame_fn callback, void *context)
{
    (void)r; (void)callback; (void)context; return GP_SNAPSHOT_UNSUPPORTED;
}
bool gp_linux_event_snapshot(const gp_linux_event_reader *r, gp_snapshot *out)
{
    (void)r; (void)out; return false;
}
void gp_linux_event_close(gp_linux_event_reader *r) { (void)r; }
gp_snapshot_result gp_linux_feedback(const gp_device *device, gp_feedback *out)
{
    (void)device;
    if (!out) return GP_SNAPSHOT_INVALID;
    *out = (gp_feedback){GP_RUMBLE_UNKNOWN, -1};
    return GP_SNAPSHOT_UNSUPPORTED;
}
#endif
