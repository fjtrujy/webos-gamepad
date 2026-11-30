#include "gamepad/button_profile.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
int main(int argc, char **argv)
{
    char text[GP_BUTTON_PROFILE_MAX + 1], changed[GP_BUTTON_PROFILE_MAX + 1];
    FILE *f;
    size_t n, i;
    gp_controller_profile p;
    gp_device d = {0};
    gp_snapshot s = {0};
    gp_mapped_state state;
    CHECK(argc == 2);
    f = fopen(argv[1], "rb"); CHECK(f);
    n = fread(text, 1, sizeof(text), f); CHECK(!ferror(f)); fclose(f);
    CHECK(n <= GP_BUTTON_PROFILE_MAX && gp_controller_profile_parse(text, n, &p));
    CHECK(p.player == 2 && p.controls.mapping.axis_count == 2);
    d.bus = 5; d.vendor = 1356; d.product = 616; d.version = 1;
    strcpy(d.unique, "02:00:00:00:00:01");
    CHECK(gp_snapshot_add_button(&s, 304, true) && gp_snapshot_add_button(&s, 305, false));
    CHECK(gp_snapshot_add_axis(&s, 0, -32768, -32768, 32767, 0));
    CHECK(gp_snapshot_add_axis(&s, 2, 255, 0, 255, 0));
    CHECK(gp_controller_profile_map(&p, &d, &s, &state));
    CHECK(state.buttons_pressed == 1 && state.axes[GP_LEFT_X] == 32767 && state.axes[GP_LEFT_TRIGGER] == 32767);
    s.axes[1].maximum = 256;
    CHECK(!gp_controller_profile_map(&p, &d, &s, &state) && !state.buttons_pressed && !state.axes_available);
    for (i = 0; i < n; ++i) CHECK(!gp_controller_profile_parse(text, i, &p));
    memcpy(changed, text, n); changed[n] = 0;
    { char *player = strstr(changed, "P 2"); CHECK(player); player[2] = '5'; }
    CHECK(!gp_controller_profile_parse(changed, n, &p));
    memcpy(changed, text, n);
    { char *axis = strstr(changed, "A 4 2"); CHECK(axis); axis[2] = '0'; }
    CHECK(!gp_controller_profile_parse(changed, n, &p));
    memcpy(changed, text, n);
    { char *axis = strstr(changed, "A 4 2"); CHECK(axis); axis[4] = '0'; }
    CHECK(!gp_controller_profile_parse(changed, n, &p));
    memcpy(changed, text, n);
    { char *axis = strstr(changed, "-12 5 1"); CHECK(axis); axis[6] = '2'; }
    CHECK(!gp_controller_profile_parse(changed, n, &p));
    puts("Controller profile player, axis calibration and range validation passed");
    return 0;
}
