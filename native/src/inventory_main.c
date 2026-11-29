#include "gamepad/inventory.h"

#include <limits.h>

int main(void)
{
    gp_device devices[GP_MAX_DEVICES];
    size_t count;
    gp_result result;
    FILE *input = fopen("/proc/bus/input/devices", "r");
    if (!input) {
        fputs("Cannot open Linux input inventory\n", stderr);
        return 1;
    }
    result = gp_inventory_read(input, sizeof(unsigned long) * CHAR_BIT,
                               devices, GP_MAX_DEVICES, &count);
    fclose(input);
    if (result != GP_OK) {
        fprintf(stderr, "Input inventory failed (%d)\n", result);
        return 1;
    }
    return gp_inventory_json(stdout, devices, count) == GP_OK ? 0 : 1;
}
