#include "broker_protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);} }while(0)
int main(void)
{
    char buffer[GP_BROKER_MAX_REQUEST],*decoded[GP_BROKER_MAX_ARGS];
    char *args[]={"broker","--observe","event6","3","1118","654","272","Controller","","usb","/devices/test"};
    size_t size;int count,i;
    CHECK(gp_broker_encode(1,args,buffer,&size)&&!size);
    CHECK(gp_broker_parse(buffer,size,decoded,&count)&&count==1);
    {char *status[]={"broker","--status"};
     CHECK(gp_broker_encode(2,status,buffer,&size));CHECK(gp_broker_parse(buffer,size,decoded,&count)&&count==2);}
    {char *status[]={"broker","--ds3-bt-scan","unexpected"};
     CHECK(gp_broker_encode(2,status,buffer,&size)&&gp_broker_parse(buffer,size,decoded,&count)&&count==2);
     CHECK(!gp_broker_encode(3,status,buffer,&size));
     status[1]="--ds3-bt-bind";CHECK(!gp_broker_encode(2,status,buffer,&size));
     status[1]="--ds3-bt-activate";CHECK(!gp_broker_encode(2,status,buffer,&size));}
    {char *recovery[]={"broker","--ds3-bt-prepare","02:11:22:33:44:55","0005:054C:0268.0002","scope-acknowledged"};
     CHECK(gp_broker_encode(4,recovery,buffer,&size)&&gp_broker_parse(buffer,size,decoded,&count)&&count==4);
     recovery[3]="0003:054C:0268.0002";CHECK(!gp_broker_encode(4,recovery,buffer,&size));
     recovery[3]="0005:054C:0268.0002/";CHECK(!gp_broker_encode(4,recovery,buffer,&size));
     recovery[1]="--ds3-bt-confirm";recovery[2]="0123456789abcdef0123456789abcdef";recovery[3]="confirmed";
     CHECK(gp_broker_encode(5,recovery,buffer,&size));CHECK(!gp_broker_encode(4,recovery,buffer,&size));
     recovery[4]="false";CHECK(!gp_broker_encode(5,recovery,buffer,&size));
     recovery[1]="--ds3-bt-verify";CHECK(gp_broker_encode(3,recovery,buffer,&size));
     recovery[1]="--ds3-bt-cancel";CHECK(gp_broker_encode(3,recovery,buffer,&size));}
    CHECK(gp_broker_encode(11,args,buffer,&size));
    CHECK(gp_broker_parse(buffer,size,decoded,&count)&&count==11);
    for(i=1;i<count;i++)CHECK(!strcmp(decoded[i],args[i]));
    CHECK(!gp_broker_parse(buffer,size-1,decoded,&count));
    CHECK(!gp_broker_parse(buffer,sizeof buffer+1,decoded,&count));
    CHECK(!gp_broker_encode(10,args,buffer,&size));
    args[1]="--xinput-activate";CHECK(!gp_broker_encode(11,args,buffer,&size));
    args[1]="--ds3-inspect";CHECK(!gp_broker_encode(11,args,buffer,&size));
    args[1]="--xinput-inspect";CHECK(gp_broker_encode(11,args,buffer,&size));
    {char *recovery[]={"broker","--xinput-activate","event6","3","1118","654","272","Controller","","usb","/devices/test","token","confirmed","actuated"};
     CHECK(gp_broker_encode(14,recovery,buffer,&size));CHECK(gp_broker_parse(buffer,size,decoded,&count)&&count==14);
     recovery[13]="false";CHECK(!gp_broker_encode(14,recovery,buffer,&size));}
    args[1]="--snapshot";CHECK(gp_broker_encode(11,args,buffer,&size));
    args[1]="--capabilities";CHECK(gp_broker_encode(11,args,buffer,&size));
    args[1]="--observe-motion";CHECK(gp_broker_encode(11,args,buffer,&size));CHECK(!gp_broker_encode(10,args,buffer,&size));
    args[1]="--observe-touch";CHECK(gp_broker_encode(11,args,buffer,&size));CHECK(!gp_broker_encode(10,args,buffer,&size));
    {char *capture[42]={"broker","--capture-window"};
     char *slots[]={"1","2","3","4"};
     for(i=0;i<4;i++){capture[2+i*10]=slots[i];for(int j=0;j<9;j++)capture[3+i*10+j]=args[2+j];}
     for(i=1;i<=4;i++){CHECK(gp_broker_encode(2+i*10,capture,buffer,&size));CHECK(gp_broker_parse(buffer,size,decoded,&count)&&count==2+i*10);}
     capture[12]="1";CHECK(!gp_broker_encode(22,capture,buffer,&size));
     capture[12]="5";CHECK(!gp_broker_encode(22,capture,buffer,&size));
     CHECK(!gp_broker_encode(13,capture,buffer,&size));}
    {char *stream[]={"broker","--capture-read","0123456789abcdef0123456789abcdef"};
     CHECK(gp_broker_encode(3,stream,buffer,&size)&&gp_broker_parse(buffer,size,decoded,&count)&&count==3);
     stream[1]="--capture-stop";CHECK(gp_broker_encode(3,stream,buffer,&size));
     stream[2]="invalid";CHECK(!gp_broker_encode(3,stream,buffer,&size));}
    {char *stream[]={"broker","--capture-read-compact","0123456789abcdef0123456789abcdef"};
     CHECK(gp_broker_encode(3,stream,buffer,&size)&&gp_broker_parse(buffer,size,decoded,&count)&&count==3);
     stream[2]="invalid";CHECK(!gp_broker_encode(3,stream,buffer,&size));}
    {char *pulse[]={"broker","--feedback-pulse","0123456789abcdef0123456789abcdef","1","50","25","500","confirmed"};
     CHECK(gp_broker_encode(8,pulse,buffer,&size)&&gp_broker_parse(buffer,size,decoded,&count)&&count==8);
     pulse[7]="false";CHECK(!gp_broker_encode(8,pulse,buffer,&size));pulse[7]="confirmed";
     pulse[4]="101";CHECK(!gp_broker_encode(8,pulse,buffer,&size));pulse[4]="50";
     pulse[3]="5";CHECK(!gp_broker_encode(8,pulse,buffer,&size));}
    {char *pilot[]={"broker","--feedback-physical-fire","0123456789abcdef0123456789abcdef","confirmed"};
     CHECK(!gp_broker_encode(4,pilot,buffer,&size));
     pilot[1]="--feedback-physical-arm";CHECK(!gp_broker_encode(4,pilot,buffer,&size));
     pilot[1]="--feedback-physical-prepare";CHECK(!gp_broker_encode(2,pilot,buffer,&size));}
    {char *pilot[]={"broker","--feedback-pilot-prepare","led","2"};
     CHECK(gp_broker_encode(4,pilot,buffer,&size)&&gp_broker_parse(buffer,size,decoded,&count)&&count==4);
     pilot[3]="0";CHECK(!gp_broker_encode(4,pilot,buffer,&size));
     pilot[2]="rumble";CHECK(gp_broker_encode(4,pilot,buffer,&size));
     pilot[3]="1";CHECK(!gp_broker_encode(4,pilot,buffer,&size));
     pilot[1]="--feedback-pilot-fire";pilot[2]="0123456789abcdef0123456789abcdef";pilot[3]="confirmed";
     CHECK(gp_broker_encode(4,pilot,buffer,&size));
     pilot[3]="false";CHECK(!gp_broker_encode(4,pilot,buffer,&size));
     pilot[1]="--feedback-pilot-status";CHECK(gp_broker_encode(3,pilot,buffer,&size));}
    memset(buffer,0,sizeof buffer);CHECK(!gp_broker_parse(buffer,sizeof buffer,decoded,&count));
    puts("Broker protocol: fixed passive allowlist and bounded frames passed");
    return 0;
}
