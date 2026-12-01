#include "broker_protocol.h"
#include <string.h>

static bool token(const char *s){size_t i;if(strlen(s)!=32)return false;for(i=0;i<32;i++)if(!strchr("0123456789abcdef",s[i]))return false;return true;}
static bool bounded(const char *s,unsigned max){unsigned v=0;if(!*s)return false;while(*s){unsigned d=(unsigned)(*s++-'0');if(d>9||v>max/10u||(v==max/10u&&d>max%10u))return false;v=v*10+d;}return true;}

static bool allowed(int argc,char **argv)
{
    if(argc==1)return true;
    if(argc==2)return !strcmp(argv[1],"--status")||!strcmp(argv[1],"--feedback-start")||!strcmp(argv[1],"--ds3-bt-scan");
    if(argc>=3&&!strncmp(argv[1],"--ds3-bt-",9)){
        if(!strcmp(argv[1],"--ds3-bt-prepare")){
            size_t i,n;
            if(argc!=4||strlen(argv[2])!=17)return false;
            for(i=0;i<17;i++)if(i%3==2?argv[2][i]!=':':!((argv[2][i]>='0'&&argv[2][i]<='9')||(argv[2][i]>='A'&&argv[2][i]<='F')))return false;
            n=strlen(argv[3]);if(n<19||n>23||strncmp(argv[3],"0005:054C:0268.",15))return false;
            for(i=15;i<n;i++)if(!((argv[3][i]>='0'&&argv[3][i]<='9')||(argv[3][i]>='a'&&argv[3][i]<='f')||(argv[3][i]>='A'&&argv[3][i]<='F')))return false;
            return true;
        }
        if(!token(argv[2]))return false;
        if(argc==3)return !strcmp(argv[1],"--ds3-bt-verify")||!strcmp(argv[1],"--ds3-bt-cancel");
        return argc==5&&!strcmp(argv[1],"--ds3-bt-confirm")&&!strcmp(argv[3],"confirmed")&&!strcmp(argv[4],"scope-acknowledged");
    }
    if(argc>=3&&!strncmp(argv[1],"--feedback-pilot-",17)){
        if(argc==4&&!strcmp(argv[1],"--feedback-pilot-prepare"))return
            (!strcmp(argv[2],"rumble")&&!strcmp(argv[3],"0"))||
            (!strcmp(argv[2],"led")&&strlen(argv[3])==1&&argv[3][0]>='1'&&argv[3][0]<='4');
        if(!token(argv[2]))return false;
        if(argc==3)return !strcmp(argv[1],"--feedback-pilot-status")||!strcmp(argv[1],"--feedback-pilot-cancel");
        return argc==4&&(!strcmp(argv[1],"--feedback-pilot-arm")||!strcmp(argv[1],"--feedback-pilot-fire"))&&!strcmp(argv[3],"confirmed");
    }
    if(argc>=3&&!strncmp(argv[1],"--feedback-",11)){
        if(!token(argv[2]))return false;
        if(argc==3)return !strcmp(argv[1],"--feedback-read")||!strcmp(argv[1],"--feedback-stop");
        if(strlen(argv[3])!=1||argv[3][0]<'1'||argv[3][0]>'4')return false;
        if(argc==4)return !strcmp(argv[1],"--feedback-disconnect");
        if(argc==6)return !strcmp(argv[1],"--feedback-player")&&bounded(argv[4],4)&&!strcmp(argv[5],"confirmed");
        return argc==8&&!strcmp(argv[1],"--feedback-pulse")&&bounded(argv[4],100)&&bounded(argv[5],100)&&bounded(argv[6],2000)&&!strcmp(argv[7],"confirmed");
    }
    if(argc==3&&(!strcmp(argv[1],"--capture-read")||!strcmp(argv[1],"--capture-read-compact")||!strcmp(argv[1],"--capture-stop"))){
        size_t i;
        if(strlen(argv[2])!=32)return false;
        for(i=0;i<32;i++)if(!((argv[2][i]>='0'&&argv[2][i]<='9')||(argv[2][i]>='a'&&argv[2][i]<='f')))return false;
        return true;
    }
    if(argc>=12&&argc<=42&&(argc-2)%10==0&&(!strcmp(argv[1],"--capture-window")||!strcmp(argv[1],"--capture-start"))){
        unsigned seen=0;
        int i;
        for(i=2;i<argc;i+=10){
            unsigned slot;
            if(strlen(argv[i])!=1||argv[i][0]<'1'||argv[i][0]>'4')return false;
            slot=1u<<(unsigned)(argv[i][0]-'1');
            if(seen&slot)return false;
            seen|=slot;
        }
        return true;
    }
    if(argc==14)return !strcmp(argv[1],"--xinput-activate")&&
        !strcmp(argv[12],"confirmed")&&!strcmp(argv[13],"actuated");
    if(argc!=11)return false;
    return !strcmp(argv[1],"--snapshot")||!strcmp(argv[1],"--observe")||
        !strcmp(argv[1],"--capabilities")||!strcmp(argv[1],"--observe-motion")||!strcmp(argv[1],"--observe-touch")||!strcmp(argv[1],"--xinput-inspect");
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
