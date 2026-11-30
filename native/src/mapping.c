#include "gamepad/mapping.h"
#include <string.h>

static bool axis_value(const gp_axis_binding *b, const gp_axis *a, int16_t *out)
{
    int64_t value = a->value, delta, span, scaled;
    bool negative = false;
    if (b->mode > GP_AXIS_UNIPOLAR || b->deadzone_percent > 50 ||
        b->minimum != a->minimum || b->maximum != a->maximum ||
        b->minimum >= b->maximum || a->flat < 0)
        return false;
    if (value < b->minimum) value = b->minimum;
    if (value > b->maximum) value = b->maximum;
    if (b->mode == GP_AXIS_CENTERED) {
        if (b->center <= b->minimum || b->center >= b->maximum) return false;
        negative = value < b->center;
        delta = negative ? (int64_t)b->center - value : value - b->center;
        span = negative ? (int64_t)b->center - b->minimum : (int64_t)b->maximum - b->center;
        if (b->inverted) negative = !negative;
    } else {
        span = (int64_t)b->maximum - b->minimum;
        delta = b->inverted ? (int64_t)b->maximum - value : value - b->minimum;
    }
    /* Integer rescaled deadzone, round to nearest. Maximum intermediate
     * 2^32 * 100 * 32767 fits in int64_t, even for full int32 range. */
    delta = delta * 100 - span * b->deadzone_percent;
    span *= 100 - b->deadzone_percent;
    scaled = delta <= 0 ? 0 : (delta * 32767 + span / 2) / span;
    *out = (int16_t)(negative ? -scaled : scaled);
    return true;
}

bool gp_map_snapshot(const gp_mapping *m, const gp_snapshot *s, gp_mapped_state *out)
{
    gp_mapped_state result = {0};
    uint64_t axis_codes = 0;
    size_t i, j;
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!m || !s || m->button_count > GP_ACTION_COUNT || m->axis_count > GP_LOGICAL_AXIS_COUNT ||
        s->button_count > GP_MAX_BUTTONS || s->axis_count > GP_MAX_AXES) return false;
    for (i = 0; i < m->button_count; ++i) {
        const gp_button_binding *b = &m->buttons[i];
        uint32_t bit;
        size_t matches = 0;
        bool pressed = false;
        if (b->action >= GP_ACTION_COUNT || !gp_gamepad_button(b->code)) return false;
        bit = UINT32_C(1) << b->action;
        if (result.buttons_available & bit) return false;
        for (j = 0; j < i; ++j) if (m->buttons[j].code == b->code) return false;
        for (j = 0; j < s->button_count; ++j)
            if (s->buttons[j].code == b->code) { ++matches; pressed = s->buttons[j].pressed; }
        if (matches != 1) return false;
        result.buttons_available |= bit;
        if (pressed) result.buttons_pressed |= bit;
    }
    for (i = 0; i < m->axis_count; ++i) {
        const gp_axis_binding *b = &m->axes[i];
        uint32_t bit;
        uint64_t codebit;
        size_t matches = 0;
        const gp_axis *axis = NULL;
        if (b->logical_axis >= GP_LOGICAL_AXIS_COUNT || b->code >= GP_MAX_AXES) return false;
        if ((b->logical_axis >= GP_LEFT_TRIGGER) != (b->mode == GP_AXIS_UNIPOLAR)) return false;
        bit = UINT32_C(1) << b->logical_axis;
        codebit = UINT64_C(1) << b->code;
        if ((result.axes_available & bit) || (axis_codes & codebit)) return false;
        for (j = 0; j < s->axis_count; ++j)
            if (s->axes[j].code == b->code) { ++matches; axis = &s->axes[j]; }
        if (matches != 1 || !axis_value(b, axis, &result.axes[b->logical_axis])) return false;
        result.axes_available |= bit;
        axis_codes |= codebit;
    }
    *out = result;
    return true;
}
