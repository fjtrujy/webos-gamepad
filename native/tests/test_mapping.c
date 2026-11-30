#include "gamepad/mapping.h"
#include "gamepad/events.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
int main(void)
{
    gp_snapshot s = {0};
    gp_mapping m = {0};
    gp_mapped_state out;
    gp_event_stream players[4];
    unsigned i, n;
    CHECK(gp_snapshot_add_button(&s, 304, true));
    CHECK(gp_snapshot_add_button(&s, 305, false));
    CHECK(gp_snapshot_add_axis(&s, 0, 100, 0, 255, 0));
    CHECK(gp_snapshot_add_axis(&s, 2, 0, INT32_MIN, INT32_MAX, 0));
    m.buttons[0] = (gp_button_binding){304, GP_SOUTH};
    m.buttons[1] = (gp_button_binding){305, GP_EAST};
    m.button_count = 2;
    m.axes[0] = (gp_axis_binding){0, GP_LEFT_X, GP_AXIS_CENTERED, 20, false, 0, 255, 100};
    m.axes[1] = (gp_axis_binding){2, GP_LEFT_TRIGGER, GP_AXIS_UNIPOLAR, 0, false, INT32_MIN, INT32_MAX, 0};
    m.axis_count = 2;
    CHECK(gp_map_snapshot(&m, &s, &out));
    CHECK(out.buttons_available == 3 && out.buttons_pressed == 1 && out.axes[GP_LEFT_X] == 0);
    CHECK(out.axes[GP_LEFT_TRIGGER] == 16384);
    s.axes[0].value = 80;
    CHECK(gp_map_snapshot(&m, &s, &out) && out.axes[GP_LEFT_X] == 0);
    s.axes[0].value = 150;
    CHECK(gp_map_snapshot(&m, &s, &out) && out.axes[GP_LEFT_X] == 5021);
    s.axes[0].value = 999;
    CHECK(gp_map_snapshot(&m, &s, &out) && out.axes[GP_LEFT_X] == 32767);
    m.axes[0].inverted = true;
    CHECK(gp_map_snapshot(&m, &s, &out) && out.axes[GP_LEFT_X] == -32767);
    s.axes[1].value = INT32_MIN;
    CHECK(gp_map_snapshot(&m, &s, &out) && out.axes[GP_LEFT_TRIGGER] == 0);
    m.axes[1].inverted = true;
    CHECK(gp_map_snapshot(&m, &s, &out) && out.axes[GP_LEFT_TRIGGER] == 32767);
    m.buttons[1].code = 304;
    CHECK(!gp_map_snapshot(&m, &s, &out) && out.buttons_pressed == 0 && out.axes_available == 0);
    m.buttons[1].code = 305;
    m.axes[0].maximum = 256;
    CHECK(!gp_map_snapshot(&m, &s, &out) && out.buttons_pressed == 0);
    m.axes[0].maximum = 255;
    m.axes[0].inverted = false;
    for (i = 0; i < 4; ++i) CHECK(gp_event_stream_init(&players[i], &s));
    for (n = 0; n < 100000; ++n)
        for (i = 0; i < 4; ++i) {
            bool pressed = ((n + i) & 1) != 0;
            gp_snapshot current;
            gp_event_stream_feed(&players[i], (gp_event){GP_EV_KEY,304,pressed});
            gp_event_stream_feed(&players[i], (gp_event){GP_EV_ABS,0,pressed ? 255 : 0});
            gp_event_stream_feed(&players[i], (gp_event){GP_EV_SYN,GP_SYN_REPORT,0});
            CHECK(gp_event_stream_snapshot(&players[i], &current));
            CHECK(gp_map_snapshot(&m, &current, &out));
            CHECK(out.buttons_pressed == (pressed ? 1u : 0u));
            CHECK(out.axes[GP_LEFT_X] == (pressed ? 32767 : -32767));
        }
    puts("Normalized mappings and 400,000 mapped multiplayer frames passed");
    return 0;
}
