#define _POSIX_C_SOURCE 200809L
#include "gamepad/snapshot.h"
#include <string.h>

#ifdef GAMEPAD_HAVE_EVDEV
#include "linux_snapshot_internal.h"
#include "linux_identity.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#define BYTES_FOR_BITS(n) (((n) + 7u) / 8u)

static bool bit(const unsigned char *bitmap, unsigned code)
{
    return (bitmap[code / 8u] & (1u << (code % 8u))) != 0;
}

gp_snapshot_result gp_linux_read_feedback(gp_ioctl_fn control, void *context, gp_feedback *out)
{
    unsigned char types[BYTES_FOR_BITS(EV_CNT)] = {0};
    unsigned char effects[BYTES_FOR_BITS(FF_CNT)] = {0};
    int count = -1;
    if (!out) return GP_SNAPSHOT_INVALID;
    *out = (gp_feedback){GP_RUMBLE_UNKNOWN, -1};
    if (!control) return GP_SNAPSHOT_INVALID;
    if (control(context, EVIOCGBIT(0, sizeof(types)), types) < 0)
        return GP_SNAPSHOT_IO;
    if (!bit(types, EV_FF)) {
        out->rumble = GP_RUMBLE_NOT_REPORTED;
        out->effects = 0;
        return GP_SNAPSHOT_OK;
    }
    if (control(context, EVIOCGBIT(EV_FF, sizeof(effects)), effects) < 0)
        return GP_SNAPSHOT_IO;
    out->rumble = bit(effects, FF_RUMBLE) ? GP_RUMBLE_SUPPORTED : GP_RUMBLE_NOT_REPORTED;
    if (control(context, EVIOCGEFFECTS, &count) >= 0 && count >= 0)
        out->effects = count;
    return GP_SNAPSHOT_OK;
}

static bool event_name_valid(const char *event)
{
    size_t i;
    if (strncmp(event, "event", 5) != 0 || !event[5])
        return false;
    for (i = 5; i < GP_HANDLER_SIZE; ++i) {
        if (!event[i])
            return true;
        if (event[i] < '0' || event[i] > '9')
            return false;
    }
    return false;
}

static gp_snapshot_result open_error(void)
{
    if (errno == EACCES || errno == EPERM)
        return GP_SNAPSHOT_PERMISSION;
    if (errno == ENOENT || errno == ENODEV || errno == ENXIO)
        return GP_SNAPSHOT_GONE;
    return GP_SNAPSHOT_IO;
}

gp_snapshot_result gp_linux_read_input_identity(gp_ioctl_fn control,void *context,const gp_device *device)
{
    struct input_id id={0};
    char name[GP_NAME_SIZE+1]={0},unique[GP_ID_SIZE+1]={0},physical[GP_ID_SIZE+1]={0};
    int rc;
    if(!control||!device||!memchr(device->name,0,sizeof device->name)||
       !memchr(device->unique,0,sizeof device->unique)||!memchr(device->physical,0,sizeof device->physical))return GP_SNAPSHOT_INVALID;
    if (control(context, EVIOCGID, &id) < 0)
        return GP_SNAPSHOT_GONE;
    if (id.bustype != device->bus || id.vendor != device->vendor ||
        id.product != device->product || id.version != device->version)
        return GP_SNAPSHOT_GONE;
    if (control(context, EVIOCGNAME(sizeof(name)), name) < 0)
        return GP_SNAPSHOT_GONE;
    name[sizeof(name) - 1] = '\0';
    if (strcmp(name, device->name) != 0)
        return GP_SNAPSHOT_GONE;
    rc = control(context, EVIOCGUNIQ(sizeof(unique)), unique);
    unique[sizeof(unique) - 1] = '\0';
    if (rc < 0 && (errno != ENOENT || device->unique[0]))
        return GP_SNAPSHOT_GONE;
    if (strcmp(unique, device->unique) != 0)
        return GP_SNAPSHOT_GONE;
    rc = control(context, EVIOCGPHYS(sizeof(physical)), physical);
    physical[sizeof(physical) - 1] = '\0';
    if (rc < 0 && (errno != ENOENT || device->physical[0]))
        return GP_SNAPSHOT_GONE;
    if (strcmp(physical, device->physical) != 0)
        return GP_SNAPSHOT_GONE;

    return GP_SNAPSHOT_OK;
}

gp_snapshot_result gp_linux_read_state(gp_ioctl_fn control,void *context,const gp_device *device,gp_snapshot *state)
{
    unsigned char keys[BYTES_FOR_BITS(KEY_CNT)]={0},axes[BYTES_FOR_BITS(ABS_CNT)]={0},pressed[BYTES_FOR_BITS(KEY_CNT)]={0};
    unsigned code;
    bool gamepad=false,axis_pair;
    gp_snapshot_result rc;
    if(!control||!device||!state)return GP_SNAPSHOT_INVALID;
    memset(state,0,sizeof *state);
    rc=gp_linux_read_input_identity(control,context,device);
    if(rc!=GP_SNAPSHOT_OK)return rc;
    if (control(context, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0 ||
        control(context, EVIOCGBIT(EV_ABS, sizeof(axes)), axes) < 0)
        return GP_SNAPSHOT_IO;
    for (code = 0x120; code <= 0x13f; ++code)
        if (bit(keys, code))
            gamepad = true;
    axis_pair = (bit(axes, ABS_X) && bit(axes, ABS_Y)) ||
                (bit(axes, ABS_RX) && bit(axes, ABS_RY)) ||
                (bit(axes, ABS_HAT0X) && bit(axes, ABS_HAT0Y));
    if (!gamepad || (!axis_pair && !device->joystick[0]))
        return GP_SNAPSHOT_UNSUPPORTED;
    if (control(context, EVIOCGKEY(sizeof(pressed)), pressed) < 0)
        return GP_SNAPSHOT_IO;
    for (code = 0x120; code <= 0x223; ++code)
        if (gp_gamepad_button(code) && bit(keys, code))
            if (!gp_snapshot_add_button(state, code, bit(pressed, code)))
                return GP_SNAPSHOT_IO;
    for (code = 0; code < ABS_CNT && code < GP_MAX_AXES; ++code) {
        struct input_absinfo info;
        if (!bit(axes, code))
            continue;
        if (control(context, EVIOCGABS(code), &info) < 0)
            return GP_SNAPSHOT_IO;
        if (info.minimum >= info.maximum || info.flat < 0)
            continue; /* broken or constant axis, not a usable control */
        if (!gp_snapshot_add_axis(state, code, info.value, info.minimum, info.maximum, info.flat))
            return GP_SNAPSHOT_IO;
    }
    return GP_SNAPSHOT_OK;
}

static int real_ioctl(void *context, unsigned long request, void *argument)
{
    return ioctl(*(const int *)context, request, argument);
}

gp_snapshot_result gp_linux_snapshot(const gp_device *device, gp_snapshot *state)
{
    char path[sizeof("/dev/input/") + GP_HANDLER_SIZE];
    gp_snapshot_result result;
    gp_linux_identity identity;
    gp_device selected;
    int fd;
    if (!device || !state || !event_name_valid(device->event) ||
        (device->bus != 3 && device->bus != 5) || !device->sysfs[0])
        return GP_SNAPSHOT_INVALID;
    memset(state, 0, sizeof(*state));
    selected=*device;
    if(!gp_linux_fresh_candidate(&selected))return GP_SNAPSHOT_GONE;
    snprintf(path, sizeof(path), "/dev/input/%s", device->event);
    fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
        return open_error();
    if (!gp_linux_identity_pin(&selected,fd,&identity))
        result = GP_SNAPSHOT_GONE;
    else
        result = gp_linux_read_state(real_ioctl, &fd, &selected, state);
    if(result==GP_SNAPSHOT_OK&&(!gp_linux_identity_current(&selected,fd,&identity)||!gp_linux_fresh_candidate(&selected)))result=GP_SNAPSHOT_GONE;
    close(fd);
    if (result != GP_SNAPSHOT_OK)
        memset(state, 0, sizeof(*state));
    return result;
}

#else
gp_snapshot_result gp_linux_snapshot(const gp_device *device, gp_snapshot *state)
{
    (void)device;
    if (state)
        memset(state, 0, sizeof(*state));
    return GP_SNAPSHOT_UNSUPPORTED;
}
#endif
