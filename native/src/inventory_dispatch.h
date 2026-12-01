#ifndef GP_INVENTORY_DISPATCH_H
#define GP_INVENTORY_DISPATCH_H
#include <stdio.h>
#include "gamepad/snapshot.h"
int gp_inventory_dispatch(FILE *out, int argc, char **argv);
/* Parse only fixed identity arguments and reselect from trusted inventory. */
gp_snapshot_result gp_inventory_select(int argc,char **argv, gp_device *selected);
/* Private fixture seam. The live dispatcher uses only fixed kernel paths. */
bool gp_inventory_input_paths_available(const char *events,const char *sysfs);
#endif
