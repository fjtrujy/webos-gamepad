#include "linux_snapshot_internal.h"
#include <linux/input.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

typedef struct {
    gp_device device;
    bool remote;
    bool fail_axis;
    unsigned reads;
    bool ff, rumble, fail_ff, fail_count;
    unsigned feedback_reads;
} fixture;

static void set_bit(unsigned char *bits, unsigned code)
{
    bits[code / 8] |= 1u << (code % 8);
}

static int fake_ioctl(void *context, unsigned long request, void *argument)
{
    fixture *f = context;
    if (request == EVIOCGID) {
        struct input_id id = {f->device.bus, f->device.vendor, f->device.product, f->device.version};
        memcpy(argument, &id, sizeof(id));
    } else if (request == EVIOCGNAME(GP_NAME_SIZE + 1)) {
        strcpy(argument, f->device.name);
    } else if (request == EVIOCGUNIQ(GP_ID_SIZE + 1)) {
        strcpy(argument, f->device.unique);
    } else if (request == EVIOCGPHYS(GP_ID_SIZE + 1)) {
        strcpy(argument, f->device.physical);
    } else if (request == EVIOCGBIT(EV_KEY, (KEY_CNT + 7) / 8)) {
        set_bit(argument, KEY_A);
        set_bit(argument, BTN_SOUTH);
        set_bit(argument, BTN_DPAD_UP);
    } else if (request == EVIOCGBIT(EV_ABS, (ABS_CNT + 7) / 8)) {
        if (!f->remote) {
            set_bit(argument, ABS_X);
            set_bit(argument, ABS_Y);
        }
    } else if (request == EVIOCGKEY((KEY_CNT + 7) / 8)) {
        f->reads++;
        set_bit(argument, KEY_A);
        set_bit(argument, BTN_SOUTH);
    } else if (request == EVIOCGABS(ABS_X) || request == EVIOCGABS(ABS_Y)) {
        struct input_absinfo axis = {128, 0, 255, 0, 4, 0};
        if (f->fail_axis) { errno = ENODEV; return -1; }
        memcpy(argument, &axis, sizeof(axis));
    } else if (request == EVIOCGBIT(0, (EV_CNT + 7) / 8)) {
        ++f->feedback_reads;
        if (f->ff) set_bit(argument, EV_FF);
    } else if (request == EVIOCGBIT(EV_FF, (FF_CNT + 7) / 8)) {
        ++f->feedback_reads;
        if (f->fail_ff) return -1;
        if (f->rumble) set_bit(argument, FF_RUMBLE);
    } else if (request == EVIOCGEFFECTS) {
        ++f->feedback_reads;
        if (f->fail_count) return -1;
        *(int *)argument = 16;
    } else {
        fprintf(stderr, "Unexpected ioctl %lu\n", request);
        exit(1);
    }
    return 0;
}

int main(void)
{
    fixture f = {0};
    gp_device expected;
    gp_snapshot state;
    gp_feedback feedback;
    f.device.bus = 5; f.device.vendor = 0x054c; f.device.product = 0x0268;
    strcpy(f.device.name, "Fixture controller");
    strcpy(f.device.unique, "02:00:00:00:00:01");
    strcpy(f.device.physical, "fixture-bt");
    strcpy(f.device.sysfs, "/devices/fixture/input/input7");
    expected = f.device;
    CHECK(gp_linux_read_state(fake_ioctl, &f, &expected, &state) == GP_SNAPSHOT_OK);
    CHECK(f.reads == 1 && state.button_count == 2 && state.axis_count == 2);
    CHECK(state.buttons[0].code == BTN_SOUTH && state.buttons[0].pressed);
    CHECK(state.buttons[1].code == BTN_DPAD_UP && !state.buttons[1].pressed);
    CHECK(state.axes[0].value == 128 && state.axes[0].flat == 4);
    f.reads = 0;
    f.remote = true;
    CHECK(gp_linux_read_state(fake_ioctl, &f, &expected, &state) == GP_SNAPSHOT_UNSUPPORTED);
    CHECK(f.reads == 0);
    f.remote = false;
    strcpy(expected.physical, "changed-instance");
    CHECK(gp_linux_read_state(fake_ioctl, &f, &expected, &state) == GP_SNAPSHOT_GONE);
    CHECK(f.reads == 0);
    expected = f.device;
    expected.vendor++;
    CHECK(gp_linux_read_state(fake_ioctl, &f, &expected, &state) == GP_SNAPSHOT_GONE);
    CHECK(f.reads == 0);
    expected = f.device;
    f.fail_axis = true;
    CHECK(gp_linux_read_state(fake_ioctl, &f, &expected, &state) == GP_SNAPSHOT_IO);
    CHECK(gp_linux_read_feedback(fake_ioctl, &f, &feedback) == GP_SNAPSHOT_OK);
    CHECK(feedback.rumble == GP_RUMBLE_NOT_REPORTED && feedback.effects == 0 && f.feedback_reads == 1);
    f.ff = f.rumble = true;
    CHECK(gp_linux_read_feedback(fake_ioctl, &f, &feedback) == GP_SNAPSHOT_OK);
    CHECK(feedback.rumble == GP_RUMBLE_SUPPORTED && feedback.effects == 16);
    f.fail_count = true;
    CHECK(gp_linux_read_feedback(fake_ioctl, &f, &feedback) == GP_SNAPSHOT_OK);
    CHECK(feedback.rumble == GP_RUMBLE_SUPPORTED && feedback.effects == -1);
    f.fail_ff = true;
    CHECK(gp_linux_read_feedback(fake_ioctl, &f, &feedback) == GP_SNAPSHOT_IO);
    CHECK(feedback.rumble == GP_RUMBLE_UNKNOWN && feedback.effects == -1);
    f.fail_ff = f.rumble = f.fail_count = false;
    CHECK(gp_linux_read_feedback(fake_ioctl, &f, &feedback) == GP_SNAPSHOT_OK);
    CHECK(feedback.rumble == GP_RUMBLE_NOT_REPORTED && feedback.effects == 16);
    puts("Injected Linux snapshot tests passed");
    return 0;
}
