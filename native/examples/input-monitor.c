#define _POSIX_C_SOURCE 200809L
#include "gamepad/event_reader.h"
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void frame(void *unused, gp_event_result kind, const gp_snapshot *state)
{
    (void)unused;
    if (kind == GP_EVENT_LOST) puts("{\"event\":\"lost\"}");
    else {
        if (kind == GP_EVENT_RESYNC_REQUIRED) puts("{\"event\":\"resynchronized\"}");
        gp_snapshot_json(stdout, state);
    }
}

static int64_t milliseconds(void)
{
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time)) return -1;
    return (int64_t)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

int main(int argc, char **argv)
{
    gp_device devices[GP_MAX_DEVICES];
    gp_linux_event_reader *reader = NULL;
    gp_snapshot state;
    size_t count = 0, i, matches = 0, selected = 0;
    FILE *inventory;
    struct pollfd fd;
    int64_t start, now;
    int result = 1;
    unsigned long seconds = 10;
    char *end;
    if (argc == 2 && !strcmp(argv[1], "--help")) {
        puts("Usage: gamepad-monitor eventN [seconds:1..60]\nRead-only selected controller; no grab or injection.");
        return 0;
    }
    if (argc < 2 || argc > 3) return 2;
    if (argc == 3) {
        errno = 0;
        seconds = strtoul(argv[2], &end, 10);
        if (errno || *end || seconds < 1 || seconds > 60) return 2;
    }
    inventory = fopen("/proc/bus/input/devices", "r");
    if (!inventory) return 1;
    if (gp_inventory_read(inventory, sizeof(unsigned long) * CHAR_BIT, devices, GP_MAX_DEVICES, &count) != GP_OK) {
        fclose(inventory); return 1;
    }
    fclose(inventory);
    for (i = 0; i < count; ++i)
        if (!strcmp(devices[i].event, argv[1])) { selected = i; ++matches; }
    if (matches != 1 || gp_linux_event_open(&devices[selected], &reader) != GP_SNAPSHOT_OK) {
        fputs("Selected controller not available\n", stderr); return 1;
    }
    fd.fd = gp_linux_event_fd(reader); fd.events = POLLIN; fd.revents = 0;
    if (!gp_linux_event_snapshot(reader, &state) || !gp_snapshot_json(stdout, &state)) goto done;
    start = milliseconds();
    if (start < 0) goto done;
    while ((now = milliseconds()) >= start && now - start < (int64_t)seconds * 1000) {
        int ready = poll(&fd, 1, 100);
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0 || (fd.revents & (POLLERR | POLLHUP | POLLNVAL))) goto done;
        if (gp_linux_event_pump(reader, frame, NULL) != GP_SNAPSHOT_OK || ferror(stdout)) goto done;
    }
    if (now >= start) result = 0;
done:
    gp_linux_event_close(reader);
    return result;
}
