#include "ds3_usb_probe.h"
#include "inventory_dispatch.h"
#include <string.h>

int main(int argc, char **argv)
{
    gp_device device;
    gp_ds3_f2_result probe = {0};
    gp_snapshot_result result;
    if (argc != 11 || strcmp(argv[1], "--confirmed-f2")) {
        fputs("Usage: gamepad-ds3-usb-f2 --confirmed-f2 EVENT BUS VID PID VERSION NAME UNIQUE PHYSICAL SYSFS\nOne F2 GET_REPORT, may change live reporting mode. No automatic retry.\n", stderr);
        return 2;
    }
    result = gp_inventory_select(argc, argv, &device);
    if (result == GP_SNAPSHOT_OK) result = gp_linux_ds3_f2_probe(&device, &probe);
    printf("{\"result\":%d,\"attempted\":%s,\"length\":%d,\"errno\":%d,\"validIdentity\":%s,\"sameInstance\":%s}\n",
        (int)result, probe.attempted ? "true" : "false", probe.length, probe.error,
        probe.valid_identity ? "true" : "false", probe.same_instance ? "true" : "false");
    return result == GP_SNAPSHOT_OK && probe.attempted && probe.valid_identity ? 0 : 1;
}
