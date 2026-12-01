#define _XOPEN_SOURCE 700
#include "gamepad/ds3_usb.h"
#include "ds3_usb_probe.h"
#include <string.h>

#ifdef GAMEPAD_HAVE_HIDRAW
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/hidraw.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

typedef struct {
    int fd;
    char node[GP_HANDLER_SIZE];
    char parent[PATH_MAX];
} usb_context;

static bool linked_parent(const char *node, const char *parent)
{
    char path[128], resolved[PATH_MAX];
    if (!gp_hidraw_name(node))
        return false;
    if (snprintf(path, sizeof(path), "/sys/class/hidraw/%.*s/device",
                 GP_HANDLER_SIZE - 1, node) >= (int)sizeof(path))
        return false;
    return realpath(path, resolved) && strcmp(resolved, parent) == 0;
}

static bool sony_driver(const char *parent)
{
    char path[PATH_MAX], resolved[PATH_MAX];
    const char *base;
    if (snprintf(path, sizeof(path), "%s/driver", parent) >= (int)sizeof(path) ||
        !realpath(path, resolved))
        return false;
    base = strrchr(resolved, '/');
    return base && (strcmp(base + 1, "sony") == 0 || strcmp(base + 1, "hid-sony") == 0);
}

static bool same_node(const usb_context *ctx)
{
    char path[128], extra;
    struct stat status;
    unsigned maj, min;
    FILE *file;
    int fields;
    if (!linked_parent(ctx->node, ctx->parent) || !sony_driver(ctx->parent) ||
        fstat(ctx->fd, &status) < 0 || !S_ISCHR(status.st_mode))
        return false;
    snprintf(path, sizeof(path), "/sys/class/hidraw/%s/dev", ctx->node);
    file = fopen(path, "r");
    if (!file)
        return false;
    fields = fscanf(file, "%u:%u %c", &maj, &min, &extra);
    fclose(file);
    return fields == 2 && maj == major(status.st_rdev) && min == minor(status.st_rdev);
}

static bool check_usb(void *context)
{
    usb_context *ctx = context;
    struct hidraw_devinfo raw;
    return same_node(ctx) && ioctl(ctx->fd, HIDIOCGRAWINFO, &raw) == 0 &&
        raw.bustype == 3 && (uint16_t)raw.vendor == 0x054c && (uint16_t)raw.product == 0x0268;
}

static int get_feature(void *context, uint8_t id, uint8_t *data, size_t size)
{
    usb_context *ctx = context;
    if (!data || !((id == 0xf2 && size == GP_DS3_F2_LENGTH) ||
                    (id == 0xf5 && size == GP_DS3_F5_LENGTH)) || !check_usb(ctx))
        return -1;
    data[0] = id;
    return ioctl(ctx->fd, HIDIOCGFEATURE(size), data);
}

static gp_snapshot_result open_usb(const gp_device *device, usb_context *ctx)
{
    char parent[GP_SYSFS_SIZE], path[PATH_MAX], expected[PATH_MAX];
    DIR *dir;
    struct dirent *entry;
    unsigned visited = 0, matches = 0;
    if (!gp_ds3_usb_parent(device, parent, sizeof(parent)))
        return GP_SNAPSHOT_UNSUPPORTED;
    snprintf(expected, sizeof(expected), "/sys%s", parent);
    if (!realpath(expected, ctx->parent) || strcmp(expected, ctx->parent) != 0)
        return GP_SNAPSHOT_GONE;
    if (!sony_driver(ctx->parent))
        return GP_SNAPSHOT_UNSUPPORTED;
    dir = opendir("/sys/class/hidraw");
    if (!dir)
        return errno == EACCES ? GP_SNAPSHOT_PERMISSION : GP_SNAPSHOT_UNSUPPORTED;
    while ((entry = readdir(dir)) != NULL) {
        if (++visited > 256) { matches = 2; break; }
        if (!linked_parent(entry->d_name, ctx->parent))
            continue;
        if (++matches != 1)
            break;
        memcpy(ctx->node, entry->d_name, strlen(entry->d_name) + 1);
    }
    closedir(dir);
    if (matches != 1)
        return GP_SNAPSHOT_UNSUPPORTED;
    snprintf(path, sizeof(path), "/dev/%s", ctx->node);
    ctx->fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (ctx->fd < 0)
        return errno == EACCES || errno == EPERM ? GP_SNAPSHOT_PERMISSION : GP_SNAPSHOT_GONE;
    return GP_SNAPSHOT_OK;
}

gp_snapshot_result gp_linux_ds3_inspect(const gp_device *device, gp_ds3_usb_info *info)
{
    usb_context ctx = {-1, "", ""};
    gp_ds3_result result;
    gp_snapshot_result opened;
    gp_ds3_io io = { &ctx, check_usb, get_feature, NULL, NULL };
    if (!info) return GP_SNAPSHOT_INVALID;
    memset(info, 0, sizeof(*info));
    opened = open_usb(device, &ctx);
    if (opened != GP_SNAPSHOT_OK) return opened;
    result = gp_ds3_inspect(&io, &info->controller, &info->host);
    close(ctx.fd);
    if (result == GP_DS3_OK)
        return GP_SNAPSHOT_OK;
    memset(info, 0, sizeof(*info));
    return result == GP_DS3_CHANGED ? GP_SNAPSHOT_GONE :
        result == GP_DS3_UNSUPPORTED ? GP_SNAPSHOT_UNSUPPORTED : GP_SNAPSHOT_IO;
}

/* Compiled only into the explicit standalone diagnostic. No manager method,
 * normal inventory command, or automatic fallback invokes this operation. */
#ifdef GP_DS3_USB_F2_DIAGNOSTIC
#include "linux_identity.h"
static gp_snapshot_result probe_feature(const gp_device *device, gp_ds3_f2_result *out, bool host)
{
    usb_context ctx = {-1, "", ""};
    gp_snapshot_result result;
    gp_bt_address address;
    uint8_t report[GP_DS3_F2_LENGTH] = {0};
    size_t size=host?GP_DS3_F5_LENGTH:GP_DS3_F2_LENGTH;
    if (!out) return GP_SNAPSHOT_INVALID;
    memset(out, 0, sizeof(*out));
    if (!gp_linux_fresh_candidate(device)) return GP_SNAPSHOT_GONE;
    result = open_usb(device, &ctx);
    if (result != GP_SNAPSHOT_OK) return result;
    if (!check_usb(&ctx) || !gp_linux_fresh_candidate(device)) {
        close(ctx.fd); return GP_SNAPSHOT_GONE;
    }
    out->attempted = true;
    report[0]=host?0xf5:0xf2;
    errno = 0;
    out->length = ioctl(ctx.fd, HIDIOCGFEATURE(size), report);
    out->error = out->length < 0 ? errno : 0;
    out->valid_identity = out->length >= 0 && (size_t)out->length<=size &&
        (host?gp_ds3_decode_host(report,(size_t)out->length,&address):gp_ds3_decode_identity(report,(size_t)out->length,&address));
    out->same_instance = check_usb(&ctx) && gp_linux_fresh_candidate(device);
    close(ctx.fd);
    return out->same_instance ? GP_SNAPSHOT_OK : GP_SNAPSHOT_GONE;
}
gp_snapshot_result gp_linux_ds3_f2_probe(const gp_device *device,gp_ds3_f2_result *out)
{return probe_feature(device,out,false);}
gp_snapshot_result gp_linux_ds3_f5_probe(const gp_device *device,gp_ds3_f2_result *out)
{return probe_feature(device,out,true);}
#endif
#else
gp_snapshot_result gp_linux_ds3_inspect(const gp_device *device, gp_ds3_usb_info *info)
{
    (void)device;
    if (info) memset(info, 0, sizeof(*info));
    return GP_SNAPSHOT_UNSUPPORTED;
}
#endif
