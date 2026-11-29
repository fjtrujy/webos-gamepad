#include "gamepad/inventory.h"
#include <string.h>

int main(int argc, char **argv)
{
    unsigned bits;
    gp_device devices[GP_MAX_DEVICES];
    size_t count;
    if (argc != 2 || (strcmp(argv[1], "32") && strcmp(argv[1], "64"))) {
        fputs("Usage: inventory-fixture <32|64> < proc-input-fixture\n", stderr);
        return 2;
    }
    bits = strcmp(argv[1], "32") == 0 ? 32u : 64u;
    if (gp_inventory_read(stdin, bits, devices, GP_MAX_DEVICES, &count) != GP_OK)
        return 1;
    return gp_inventory_json(stdout, devices, count) == GP_OK ? 0 : 1;
}
