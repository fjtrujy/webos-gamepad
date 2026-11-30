#include "gamepad/button_profile.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
int main(int argc, char **argv)
{
    char text[GP_BUTTON_PROFILE_MAX + 1], changed[GP_BUTTON_PROFILE_MAX + 1];
    FILE *f;
    size_t n, i;
    gp_button_profile p;
    gp_device d = {0};
    gp_snapshot s = {0};
    gp_mapped_state state;
    CHECK(argc == 2);
    f = fopen(argv[1], "rb"); CHECK(f);
    n = fread(text, 1, sizeof(text), f); CHECK(!ferror(f)); fclose(f);
    CHECK(n <= GP_BUTTON_PROFILE_MAX && gp_button_profile_parse(text, n, &p));
    d.bus = 5; d.vendor = 1356; d.product = 616; d.version = 1;
    strcpy(d.unique, "02:00:00:00:00:01");
    CHECK(gp_snapshot_add_button(&s, 305, false) && gp_snapshot_add_button(&s, 304, true));
    CHECK(gp_button_profile_map(&p, &d, &s, &state) && state.buttons_available == 3 && state.buttons_pressed == 1);
    d.version++;
    CHECK(!gp_button_profile_map(&p, &d, &s, &state) && state.buttons_available == 0);
    d.version--;
    d.unique[16] = '2';
    CHECK(!gp_button_profile_map(&p, &d, &s, &state));
    d.unique[16] = '1';
    s.buttons[0].code = 306;
    CHECK(!gp_button_profile_map(&p, &d, &s, &state));
    for (i = 0; i < n; ++i) CHECK(!gp_button_profile_parse(text, i, &p));
    memcpy(changed, text, n); changed[n] = '\n';
    CHECK(!gp_button_profile_parse(changed, n + 1, &p));
    changed[n] = 0;
    /* duplicate physical assignment */
    { char *second = strstr(changed, "1 305"); CHECK(second); second[4] = '4'; }
    CHECK(!gp_button_profile_parse(changed, n, &p));
    CHECK(!gp_button_profile_parse("WGP-BUTTONS-2\n", 14, &p));
    puts("Native button profile interchange fixture passed");
    return 0;
}
