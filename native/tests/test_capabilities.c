#define _DARWIN_C_SOURCE
#define _XOPEN_SOURCE 700
#include "gamepad/capabilities.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
static char root[] = "/tmp/gamepad-capabilities-XXXXXX";
static void path(char *out, const char *suffix) { CHECK(snprintf(out, 512, "%s%s", root, suffix) < 512); }
static void directory(const char *suffix) { char p[512]; path(p, suffix); CHECK(mkdir(p, 0700) == 0); }
static void file(const char *suffix, const char *value) {
    char p[512]; FILE *f; path(p, suffix); f = fopen(p, "w"); CHECK(f);
    CHECK(fputs(value, f) >= 0 && fclose(f) == 0);
}
static void link_to(const char *suffix, const char *target) {
    char p[512], t[512]; path(p, suffix); path(t, target); CHECK(symlink(t, p) == 0);
}
static void remove_file(const char *suffix) { char p[512]; path(p, suffix); CHECK(unlink(p) == 0); }
static void remove_dir(const char *suffix) { char p[512]; path(p, suffix); CHECK(rmdir(p) == 0); }
int main(void)
{
    gp_device d = {0};
    gp_capabilities c;
    CHECK(mkdtemp(root));
    directory("/devices"); directory("/devices/pad"); directory("/devices/other");
    directory("/class"); directory("/class/power_supply"); directory("/class/leds");
    directory("/devices/pad/power_supply"); directory("/devices/pad/power_supply/bat");
    directory("/devices/pad/leds"); directory("/devices/pad/leds/led1");
    directory("/devices/other/power_supply"); directory("/devices/other/power_supply/bat");
    file("/devices/pad/power_supply/bat/type", "Battery\n");
    file("/devices/pad/power_supply/bat/capacity", "67\n");
    file("/devices/pad/power_supply/bat/status", "Charging\n");
    file("/devices/pad/leds/led1/max_brightness", "1\n");
    file("/devices/pad/leds/led1/brightness", "0\n");
    file("/devices/other/power_supply/bat/type", "Battery\n");
    file("/devices/other/power_supply/bat/capacity", "99\n");
    link_to("/class/power_supply/bat", "/devices/pad/power_supply/bat");
    link_to("/class/power_supply/other", "/devices/other/power_supply/bat");
    link_to("/class/leds/led1", "/devices/pad/leds/led1");
    d.bus = 5; strcpy(d.sysfs, "/devices/pad/input/input7");
    CHECK(gp_read_capabilities(root, &d, &c) == GP_SNAPSHOT_OK);
    CHECK(c.battery_present && c.capacity == 67 && c.charge == GP_CHARGE_CHARGING && c.leds == 1);
    file("/devices/pad/power_supply/bat/present", "0\n");
    CHECK(gp_read_capabilities(root, &d, &c) == GP_SNAPSHOT_OK && c.battery_present && c.capacity == -1 && c.charge == GP_CHARGE_UNKNOWN);
    file("/devices/pad/power_supply/bat/present", "1\n");
    file("/devices/pad/power_supply/bat/status", "Discharging\n");
    CHECK(gp_read_capabilities(root, &d, &c) == GP_SNAPSHOT_OK && c.capacity == 67 && c.charge == GP_CHARGE_DISCHARGING);
    file("/devices/pad/power_supply/bat/present", "2\n");
    CHECK(gp_read_capabilities(root, &d, &c) == GP_SNAPSHOT_OK && c.capacity == -1 && c.charge == GP_CHARGE_UNKNOWN);
    remove_file("/devices/pad/power_supply/bat/present");
    link_to("/devices/pad/power_supply/bat/present", "/devices/other/power_supply/bat/capacity");
    CHECK(gp_read_capabilities(root, &d, &c) == GP_SNAPSHOT_OK && c.capacity == -1 && c.charge == GP_CHARGE_UNKNOWN);
    remove_file("/devices/pad/power_supply/bat/present");
    file("/devices/pad/power_supply/bat/capacity", "101\n");
    CHECK(gp_read_capabilities(root, &d, &c) == GP_SNAPSHOT_OK && c.capacity == -1);
    remove_file("/devices/pad/power_supply/bat/capacity");
    link_to("/devices/pad/power_supply/bat/capacity", "/devices/other/power_supply/bat/capacity");
    CHECK(gp_read_capabilities(root, &d, &c) == GP_SNAPSHOT_OK && c.capacity == -1);
    link_to("/class/power_supply/duplicate", "/devices/pad/power_supply/bat");
    CHECK(gp_read_capabilities(root, &d, &c) == GP_SNAPSHOT_OK && c.capacity == -1 && c.charge == GP_CHARGE_UNKNOWN);
    remove_file("/class/power_supply/duplicate");
    remove_file("/class/power_supply/bat"); remove_file("/class/leds/led1");
    CHECK(gp_read_capabilities(root, &d, &c) == GP_SNAPSHOT_OK && !c.battery_present && c.capacity == -1 && c.leds == 0);
    strcpy(d.sysfs, "/devices/../pad/input/input7");
    CHECK(gp_read_capabilities(root, &d, &c) == GP_SNAPSHOT_UNSUPPORTED);
    remove_file("/class/power_supply/other");
    remove_file("/devices/pad/power_supply/bat/type"); remove_file("/devices/pad/power_supply/bat/capacity"); remove_file("/devices/pad/power_supply/bat/status");
    remove_file("/devices/pad/leds/led1/max_brightness"); remove_file("/devices/pad/leds/led1/brightness");
    remove_file("/devices/other/power_supply/bat/type"); remove_file("/devices/other/power_supply/bat/capacity");
    remove_dir("/devices/pad/power_supply/bat"); remove_dir("/devices/pad/power_supply");
    remove_dir("/devices/pad/leds/led1"); remove_dir("/devices/pad/leds");
    remove_dir("/devices/other/power_supply/bat"); remove_dir("/devices/other/power_supply");
    remove_dir("/devices/pad"); remove_dir("/devices/other"); remove_dir("/devices");
    remove_dir("/class/leds"); remove_dir("/class/power_supply"); remove_dir("/class");
    CHECK(rmdir(root) == 0);
    puts("Scoped capability fixture passed");
    return 0;
}
