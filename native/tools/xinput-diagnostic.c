#include "gamepad/xinput_session.h"
#include <limits.h>
#include <string.h>
#include <stdlib.h>

int main(int argc,char **argv)
{
    gp_device *items,selected={0};
    gp_xinput_session_info info;
    gp_xinput_init_result activation;
    gp_snapshot_result result;
    FILE *f;
    size_t count=0,i,matches=0;
    bool confirmed;
    if(argc==2&&!strcmp(argv[1],"--help")){
        puts("Usage: gamepad-xinput-diagnostic eventN [--initialize-once]\n"
             "Default: inspect matching USB fingerprint without activation.\n"
             "Explicit flag: one vendor IN query; may change live input mode. No automatic retry.");
        return 0;
    }
    if(argc<2||argc>3||(argc==3&&strcmp(argv[2],"--initialize-once")))return 2;
    confirmed=argc==3;
    items=calloc(GP_MAX_DEVICES,sizeof *items);
    if(!items)return 1;
    f=fopen("/proc/bus/input/devices","r");
    if(f){
        if(gp_inventory_read(f,sizeof(unsigned long)*CHAR_BIT,items,GP_MAX_DEVICES,&count)==GP_OK)
            for(i=0;i<count;i++)if(!strcmp(items[i].event,argv[1])){selected=items[i];++matches;}
        fclose(f);
    }
    free(items);
    if(matches!=1){puts("Unsupported or changed controller; no request");return 1;}
    result=gp_linux_xinput_inspect(&selected,&info);
    if(result!=GP_SNAPSHOT_OK){printf("Inspection failed (%d); no request\n",(int)result);return 1;}
    if(info.attempted){puts("Attempt already consumed; no request");return 1;}
    if(!confirmed){puts("Fingerprint matches; no request sent. Physical input must be tested separately.");return 0;}
    result=gp_linux_xinput_activate(&selected,info.instance,&activation);
    if(result!=GP_SNAPSHOT_OK){printf("Activation failed (%d); no retry\n",(int)result);return 1;}
    printf("result=%d; physical input not verified\n",(int)activation);
    return activation==GP_XINPUT_INIT_OK?0:1;
}
