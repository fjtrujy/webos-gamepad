#include "gamepad/snapshot.h"
#include <inttypes.h>
#include <string.h>

bool gp_gamepad_button(unsigned code)
{
    return (code >= 0x120u && code <= 0x13fu) ||
           (code >= 0x220u && code <= 0x223u);
}

bool gp_snapshot_add_button(gp_snapshot *state, unsigned code, bool pressed)
{
    size_t i;
    if (!state || !gp_gamepad_button(code) || state->button_count >= GP_MAX_BUTTONS)
        return false;
    for (i = 0; i < state->button_count; ++i)
        if (state->buttons[i].code == code)
            return false;
    state->buttons[state->button_count++] = (gp_button){(uint16_t)code, pressed};
    return true;
}

bool gp_snapshot_add_axis(gp_snapshot *state, unsigned code, int32_t value,
                          int32_t minimum, int32_t maximum, int32_t flat)
{
    size_t i;
    if (!state || code >= GP_MAX_AXES || minimum >= maximum || flat < 0 ||
        state->axis_count >= GP_MAX_AXES)
        return false;
    for (i = 0; i < state->axis_count; ++i)
        if (state->axes[i].code == code)
            return false;
    state->axes[state->axis_count++] = (gp_axis){(uint16_t)code, value, minimum, maximum, flat};
    return true;
}

bool gp_snapshot_json(FILE *out, const gp_snapshot *state)
{
    size_t i;
    if (!out || !state || state->button_count > GP_MAX_BUTTONS || state->axis_count > GP_MAX_AXES)
        return false;
    fputs("{\"returnValue\":true,\"buttons\":[", out);
    for (i = 0; i < state->button_count; ++i) {
        const gp_button *button = &state->buttons[i];
        fprintf(out, "%s{\"code\":%u,\"pressed\":%s}", i ? "," : "",
                (unsigned)button->code, button->pressed ? "true" : "false");
    }
    fputs("],\"axes\":[", out);
    for (i = 0; i < state->axis_count; ++i) {
        const gp_axis *axis = &state->axes[i];
        fprintf(out, "%s{\"code\":%u,\"value\":%" PRId32 ",\"minimum\":%" PRId32
                ",\"maximum\":%" PRId32 ",\"flat\":%" PRId32 "}", i ? "," : "",
                (unsigned)axis->code, axis->value, axis->minimum, axis->maximum, axis->flat);
    }
    fputs("]}\n", out);
    return !ferror(out);
}

bool gp_device_matches(const gp_device *a, const gp_device *b)
{
    return a && b && a->bus == b->bus && a->vendor == b->vendor &&
           a->product == b->product && a->version == b->version &&
           strncmp(a->name, b->name, sizeof(a->name)) == 0 &&
           strncmp(a->unique, b->unique, sizeof(a->unique)) == 0 &&
           strncmp(a->physical, b->physical, sizeof(a->physical)) == 0 &&
           strncmp(a->sysfs, b->sysfs, sizeof(a->sysfs)) == 0 &&
           strncmp(a->event, b->event, sizeof(a->event)) == 0;
}

bool gp_inventory_unique_match(const gp_device *wanted,const gp_device *devices,size_t count,gp_device *out)
{
    const gp_device *match=NULL;size_t i;
    if(!wanted||!devices||count>GP_MAX_DEVICES||!wanted->event[0]||!wanted->sysfs[0]||
       !memchr(wanted->event,0,sizeof wanted->event)||!memchr(wanted->sysfs,0,sizeof wanted->sysfs))return false;
    for(i=0;i<count;i++){
        const gp_device *d=&devices[i];
        if(!strncmp(wanted->event,d->event,sizeof d->event)||!strncmp(wanted->sysfs,d->sysfs,sizeof d->sysfs)){
            if(match||!gp_device_matches(wanted,d))return false;
            match=d;
        }
    }
    if(!match)return false;
    if(out)*out=*match;
    return true;
}
