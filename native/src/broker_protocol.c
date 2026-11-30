#include "broker_protocol.h"
#include <string.h>

static bool allowed(int argc,char **argv)
{
    if(argc==1)return true;
    if(argc==2)return !strcmp(argv[1],"--status");
    if(argc==14)return !strcmp(argv[1],"--xinput-activate")&&
        !strcmp(argv[12],"confirmed")&&!strcmp(argv[13],"actuated");
    if(argc!=11)return false;
    return !strcmp(argv[1],"--snapshot")||!strcmp(argv[1],"--observe")||
        !strcmp(argv[1],"--capabilities")||!strcmp(argv[1],"--xinput-inspect");
}
bool gp_broker_parse(char *data,size_t size,char **argv,int *argc)
{
    size_t i=0;
    int count=1;
    if(!data||!argv||!argc||size>GP_BROKER_MAX_REQUEST)return false;
    argv[0]=(char *)"gamepad-broker";
    while(i<size){
        char *end=memchr(data+i,0,size-i);
        if(!end||count>=GP_BROKER_MAX_ARGS)return false;
        argv[count++]=data+i;
        i=(size_t)(end-data)+1;
    }
    if(!allowed(count,argv))return false;
    *argc=count;return true;
}
bool gp_broker_encode(int argc,char **argv,char *data,size_t *size)
{
    int i;size_t n=0;
    if(!argv||!data||!size||argc<1||argc>GP_BROKER_MAX_ARGS||!allowed(argc,argv))return false;
    for(i=1;i<argc;i++){
        size_t length=strlen(argv[i])+1;
        if(length>GP_BROKER_MAX_REQUEST-n)return false;
        memcpy(data+n,argv[i],length);n+=length;
    }
    *size=n;return true;
}
