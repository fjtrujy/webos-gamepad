/* gamepad-ds3-usb-pair: store a Bluetooth host address in a USB-connected
 * Sony DualShock 3 on Linux (sony driver + hidraw), e.g. on the TV itself.
 *
 *   gamepad-ds3-usb-pair --inspect HID_INSTANCE
 *   gamepad-ds3-usb-pair --pair HID_INSTANCE HOST_ADDRESS BACKUP_DIR
 *
 * HID_INSTANCE is a /sys/bus/hid/devices name such as 0003:054C:0268.0002.
 * BACKUP_DIR must be an existing directory owned by the caller, mode 0700.
 * Prints one JSON line; exit status 0 only for a verified result. */
#include "ds3_usb_pair.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool parse_address(const char *s, gp_bt_address *out)
{
    unsigned b[6];
    char tail;
    if (!s || strlen(s) != 17 ||
        sscanf(s, "%2x:%2x:%2x:%2x:%2x:%2x%c", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5], &tail) != 6)
        return false;
    for (int i = 0; i < 6; ++i) {
        if (s[i * 3 + 2] != (i == 5 ? '\0' : ':')) return false;
        out->bytes[i] = (uint8_t)b[i];
    }
    return gp_bt_address_valid(out);
}

static void address_text(const gp_bt_address *a, char out[18])
{
    snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x", a->bytes[0], a->bytes[1], a->bytes[2],
             a->bytes[3], a->bytes[4], a->bytes[5]);
}

static const char *result_name(gp_ds3_result r)
{
    static const char *const names[] = {"ok", "invalid", "unsupported", "read-failed", "changed",
        "confirmation-required", "backup-required", "write-uncertain", "verify-failed"};
    return (unsigned)r < sizeof(names) / sizeof(names[0]) ? names[r] : "unknown";
}

static int private_dir(const char *path)
{
    struct stat st;
    int fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd >= 0 && (fstat(fd, &st) || st.st_uid != geteuid() || (st.st_mode & 0077))) {
        close(fd);
        fd = -1;
    }
    return fd;
}

int main(int argc, char **argv)
{
    gp_ds3_usb_pair_info info = {{{0}}, {{0}}, false};
    gp_bt_address host = {{0}};
    gp_ds3_result result;
    char controller[18], previous[18], target[18] = "";
    int backup = -1;
    bool pair = argc == 5 && !strcmp(argv[1], "--pair");
    if (!(pair || (argc == 3 && !strcmp(argv[1], "--inspect"))) ||
        (pair && !parse_address(argv[3], &host))) {
        fputs("Usage: gamepad-ds3-usb-pair --inspect HID_INSTANCE\n"
              "       gamepad-ds3-usb-pair --pair HID_INSTANCE HOST_ADDRESS BACKUP_DIR\n", stderr);
        return 2;
    }
    if (pair && (backup = private_dir(argv[4])) < 0) {
        fprintf(stderr, "backup directory must exist, be owned by this user and mode 0700\n");
        return 2;
    }
    result = gp_linux_ds3_usb_pair(argv[2], pair ? &host : NULL, backup, pair, &info);
    if (backup >= 0) close(backup);
    address_text(&info.controller, controller);
    address_text(&info.previous_host, previous);
    if (pair) address_text(&host, target);
    printf("{\"result\":\"%s\",\"controller\":\"%s\",\"previousHost\":\"%s\",\"host\":\"%s\",\"written\":%s}\n",
           result_name(result), controller, previous, pair ? target : previous,
           info.written ? "true" : "false");
    return result == GP_DS3_OK ? 0 : 1;
}
