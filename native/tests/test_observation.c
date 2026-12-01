#include "gamepad/observation.h"
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
int main(void)
{
    gp_snapshot s = {0};
    gp_observation o;
    FILE *f;
    CHECK(gp_snapshot_add_button(&s, 304, false));
    CHECK(gp_snapshot_add_axis(&s, 0, 0, -128, 127, 0));
    CHECK(gp_observation_init(&o, &s));
    s.buttons[0].pressed = true; gp_observation_frame(&o, GP_EVENT_FRAME, &s);
    s.buttons[0].pressed = false; gp_observation_frame(&o, GP_EVENT_FRAME, &s);
    gp_observation_frame(&o, GP_EVENT_FRAME, &s);
    CHECK(o.frames == 3 && o.changed_frames == 2 && o.button_transitions == 2 && !o.state.buttons[0].pressed);
    gp_observation_frame(&o, GP_EVENT_LOST, NULL);
    CHECK(!o.valid && o.lost == 1);
    s.buttons[0].pressed = true; gp_observation_frame(&o, GP_EVENT_RESYNC_REQUIRED, &s);
    CHECK(o.valid && o.button_transitions == 2 && o.state.buttons[0].pressed);
    s.axes[0].value = 127; gp_observation_frame(&o, GP_EVENT_FRAME, &s);
    CHECK(o.frames == 4 && o.changed_frames == 3 && o.button_transitions == 2);
    f = tmpfile(); CHECK(f && gp_observation_json(f, &o)); fclose(f);
    gp_observation_frame(&o, GP_EVENT_LOST, NULL);
    f = tmpfile(); CHECK(f && !gp_observation_json(f, &o)); fclose(f);
    /* A loss can be followed by multiple drop markers and one rebaseline. */
    gp_observation_frame(&o, GP_EVENT_LOST, NULL);
    gp_observation_frame(&o, GP_EVENT_RESYNC_REQUIRED, &s);
    CHECK(o.valid && o.lost == 3 && !o.failed);
    s.buttons[0].pressed = false;
    s.axes[0].flat = 1;
    gp_observation_frame(&o, GP_EVENT_FRAME, &s);
    CHECK(o.failed && !o.valid && o.button_transitions == 2 && o.frames == 4);
    s.axes[0].flat = 0;
    gp_observation_frame(&o, GP_EVENT_LOST, NULL);
    gp_observation_frame(&o, GP_EVENT_RESYNC_REQUIRED, &s);
    CHECK(o.failed && !o.valid);
    CHECK(gp_observation_init(&o, &s));
    gp_observation_frame(&o, GP_EVENT_RESYNC_REQUIRED, &s);
    CHECK(o.failed && !o.valid);
    CHECK(gp_observation_init(&o, &s));
    gp_observation_frame(&o, GP_EVENT_LOST, NULL);
    gp_observation_frame(&o, GP_EVENT_FRAME, &s);
    CHECK(o.failed && !o.valid);
    CHECK(gp_observation_init(&o, &s));
    for (unsigned i = 0; i < 1024; ++i) gp_observation_frame(&o, GP_EVENT_FRAME, &s);
    CHECK(o.valid && o.frames == 1024);
    gp_observation_frame(&o, GP_EVENT_FRAME, &s);
    CHECK(o.failed && o.frames == 1024 && !o.valid);
    puts("Event observation counts brief transitions, excludes resync and rejects unresolved loss");
    return 0;
}
