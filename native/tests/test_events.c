#include "gamepad/events.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
static gp_event_result feed(gp_event_stream *s, unsigned type, unsigned code, int value)
{
    return gp_event_stream_feed(s, (gp_event){(uint16_t)type, (uint16_t)code, value});
}
int main(void)
{
    gp_snapshot initial = {0}, out, fresh;
    gp_event_stream players[4];
    unsigned i, n;
    CHECK(gp_snapshot_add_button(&initial, 0x130, false));
    CHECK(gp_snapshot_add_axis(&initial, 0, 0, -32768, 32767, 0));
    for (i = 0; i < 4; ++i) CHECK(gp_event_stream_init(&players[i], &initial));
    CHECK(feed(&players[0], GP_EV_KEY, 0x130, 1) == GP_EVENT_PENDING);
    CHECK(gp_event_stream_snapshot(&players[0], &out) && !out.buttons[0].pressed);
    CHECK(feed(&players[0], GP_EV_KEY, 30, 1) == GP_EVENT_IGNORED);
    CHECK(feed(&players[0], GP_EV_KEY, 0x130, 2) == GP_EVENT_IGNORED);
    CHECK(feed(&players[0], GP_EV_ABS, 0, 300) == GP_EVENT_PENDING);
    CHECK(feed(&players[0], GP_EV_SYN, GP_SYN_REPORT, 0) == GP_EVENT_FRAME);
    CHECK(gp_event_stream_snapshot(&players[0], &out) && out.buttons[0].pressed && out.axes[0].value == 300);
    CHECK(gp_event_stream_snapshot(&players[1], &out) && !out.buttons[0].pressed);
    CHECK(feed(&players[0], GP_EV_KEY, 0x130, 0) == GP_EVENT_PENDING);
    CHECK(feed(&players[0], GP_EV_SYN, GP_SYN_DROPPED, 0) == GP_EVENT_LOST);
    CHECK(!gp_event_stream_snapshot(&players[0], &out));
    CHECK(!gp_event_stream_resync(&players[0], &initial));
    CHECK(feed(&players[0], GP_EV_ABS, 0, 999) == GP_EVENT_IGNORED);
    CHECK(feed(&players[0], GP_EV_SYN, GP_SYN_REPORT, 0) == GP_EVENT_RESYNC_REQUIRED);
    CHECK(!gp_event_stream_snapshot(&players[0], &out));
    CHECK(gp_event_stream_resync(&players[0], &initial));
    CHECK(gp_event_stream_snapshot(&players[0], &out) && !out.buttons[0].pressed && out.axes[0].value == 0);
    /* One million interleaved frames; no allocation or cross-player state. */
    for (n = 0; n < 250000; ++n)
        for (i = 0; i < 4; ++i) {
            int value = (int)(n % 1000) + (int)i * 1000;
            CHECK(feed(&players[i], GP_EV_ABS, 0, value) == GP_EVENT_PENDING);
            CHECK(feed(&players[i], GP_EV_KEY, 0x130, (int)((n + i) & 1)) == GP_EVENT_PENDING);
            CHECK(feed(&players[i], GP_EV_SYN, GP_SYN_REPORT, 0) == GP_EVENT_FRAME);
            CHECK(gp_event_stream_snapshot(&players[i], &out) && out.axes[0].value == value &&
                out.buttons[0].pressed == (((n + i) & 1) != 0));
        }
    CHECK(players[0].frames == 250001 && players[0].lost == 1);
    CHECK(players[3].frames == 250000 && players[3].lost == 0);
    feed(&players[2], GP_EV_SYN, GP_SYN_DROPPED, 0);
    feed(&players[2], GP_EV_SYN, GP_SYN_REPORT, 0);
    fresh = initial; fresh.axes[0].maximum++;
    CHECK(!gp_event_stream_resync(&players[2], &fresh));
    CHECK(!gp_event_stream_snapshot(&players[2], &out));
    gp_event_stream_disconnect(&players[1]);
    CHECK(!gp_event_stream_snapshot(&players[1], &out));
    CHECK(gp_event_stream_init(&players[1], &initial));
    CHECK(gp_event_stream_snapshot(&players[1], &out) && !out.buttons[0].pressed && out.axes[0].value == 0);
    fresh = initial; fresh.button_count = GP_MAX_BUTTONS + 1;
    CHECK(!gp_event_stream_init(&players[1], &fresh));
    puts("Event framing, loss recovery and 1,000,000 multiplayer frames passed");
    return 0;
}
