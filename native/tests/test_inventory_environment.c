#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include "inventory_dispatch.h"
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(x) do { if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);return 1;} }while(0)
int main(void)
{
    char root[]="/tmp/wgp-input-environment-XXXXXX",events[128],sysfs[128];
    FILE *f;
    CHECK(mkdtemp(root));
    CHECK(snprintf(events,sizeof events,"%s/events",root)<(int)sizeof events);
    CHECK(snprintf(sysfs,sizeof sysfs,"%s/sysfs",root)<(int)sizeof sysfs);
    CHECK(!gp_inventory_input_paths_available(events,sysfs));
    CHECK(!mkdir(events,0700));
    CHECK(!gp_inventory_input_paths_available(events,sysfs));
    f=fopen(sysfs,"w");CHECK(f&&!fclose(f));
    CHECK(!gp_inventory_input_paths_available(events,sysfs));
    CHECK(!unlink(sysfs)&&!mkdir(sysfs,0700));
    CHECK(gp_inventory_input_paths_available(events,sysfs));
    CHECK(!rmdir(events));
    CHECK(!gp_inventory_input_paths_available(events,sysfs));
    CHECK(!rmdir(sysfs)&&!rmdir(root));
    puts("Input environment distinguishes missing kernel paths from available directories");
    return 0;
}
