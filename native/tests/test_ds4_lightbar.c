#define _DARWIN_C_SOURCE
#define _XOPEN_SOURCE 700
#include "gamepad/ds4_lightbar.h"
#include "gamepad/capabilities.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
static char root[]="/tmp/wgp-ds4-rgb-XXXXXX";
static void path(char *p,const char *s){CHECK(snprintf(p,1024,"%s%s",root,s)<1024);}
static void dir(const char *s){char p[1024];path(p,s);CHECK(mkdir(p,0700)==0);}
static void file(const char *s,const char *value){char p[1024];FILE *f;path(p,s);f=fopen(p,"w");CHECK(f&&fputs(value,f)>=0&&fclose(f)==0);}
static void link_to(const char *s,const char *target){char p[1024],t[1024];path(p,s);path(t,target);CHECK(symlink(t,p)==0);}
static void remove_file(const char *s){char p[1024];path(p,s);CHECK(unlink(p)==0);}
static void remove_dir(const char *s){char p[1024];path(p,s);CHECK(rmdir(p)==0);}
static const char parent[]="/devices/0005:054C:05C4.0002";
static const char *names[]={"red","green","blue","global"};
static void led_path(char *out,unsigned i,const char *attr){CHECK(snprintf(out,512,"%s/leds/0005:054C:05C4.0002:%s%s",parent,names[i],attr)<512);}
static void class_path(char *out,unsigned i){CHECK(snprintf(out,512,"/class/leds/0005:054C:05C4.0002:%s",names[i])<512);}
int main(void)
{
    gp_device d={.bus=5,.vendor=0x054c,.product=0x05c4,.sysfs="/devices/0005:054C:05C4.0002/input/input8"};
    gp_ds4_lightbar result;unsigned i;char a[512],b[512];
    const char *values[]={"32\n","64\n","128\n","1\n"};
    CHECK(mkdtemp(root));dir("/devices");dir(parent);dir("/devices/0005:054C:05C4.0002/leds");
    dir("/class");dir("/class/leds");dir("/bus");dir("/bus/hid");dir("/bus/hid/drivers");dir("/bus/hid/drivers/sony");dir("/bus/hid/drivers/generic");
    link_to("/devices/0005:054C:05C4.0002/driver","/bus/hid/drivers/sony");
    for(i=0;i<4;i++){
        led_path(a,i,"");dir(a);class_path(b,i);link_to(b,a);
        led_path(a,i,"/max_brightness");file(a,i<3?"255\n":"1\n");
        led_path(a,i,"/brightness");file(a,values[i]);
    }
    CHECK(gp_read_ds4_lightbar(root,&d,&result)==GP_SNAPSHOT_OK&&result.mapped&&result.enabled&&result.red==32&&result.green==64&&result.blue==128);
    {gp_capabilities caps;char json[512];FILE *out=tmpfile();CHECK(out);
     CHECK(gp_read_capabilities(root,&d,&caps)==GP_SNAPSHOT_OK&&caps.leds==4&&caps.lightbar.mapped&&!caps.player_leds.mapped);
     CHECK(gp_capabilities_json(out,&caps));rewind(out);CHECK(fgets(json,sizeof json,out));fclose(out);
     CHECK(strstr(json,"\"lightbar\":{\"red\":32,\"green\":64,\"blue\":128,\"enabled\":true}")&&strstr(json,"\"writeEnabled\":false"));}
    led_path(a,3,"/brightness");file(a,"0\n");CHECK(gp_read_ds4_lightbar(root,&d,&result)==GP_SNAPSHOT_OK&&!result.enabled&&result.blue==128);file(a,"1\n");
    d.product=0x0ce6;CHECK(gp_read_ds4_lightbar(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED&&!result.mapped);d.product=0x05c4;
    d.bus=3;CHECK(gp_read_ds4_lightbar(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED);d.bus=5;
    class_path(b,3);remove_file(b);CHECK(gp_read_ds4_lightbar(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED&&!result.mapped);
    led_path(a,2,"");link_to(b,a);CHECK(gp_read_ds4_lightbar(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED&&!result.mapped);
    remove_file(b);led_path(a,3,"");link_to(b,a);
    led_path(a,0,"/max_brightness");file(a,"1\n");CHECK(gp_read_ds4_lightbar(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED);file(a,"255\n");
    led_path(a,1,"/brightness");file(a,"256\n");CHECK(gp_read_ds4_lightbar(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED);remove_file(a);
    led_path(b,2,"/brightness");link_to(a,b);CHECK(gp_read_ds4_lightbar(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED);remove_file(a);file(a,"64\n");
    remove_file("/devices/0005:054C:05C4.0002/driver");link_to("/devices/0005:054C:05C4.0002/driver","/bus/hid/drivers/generic");
    CHECK(gp_read_ds4_lightbar(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED);
    remove_file("/devices/0005:054C:05C4.0002/driver");
    for(i=0;i<4;i++){class_path(b,i);remove_file(b);led_path(a,i,"/brightness");remove_file(a);led_path(a,i,"/max_brightness");remove_file(a);led_path(a,i,"");remove_dir(a);}
    remove_dir("/devices/0005:054C:05C4.0002/leds");remove_dir(parent);remove_dir("/devices");remove_dir("/class/leds");remove_dir("/class");
    remove_dir("/bus/hid/drivers/generic");remove_dir("/bus/hid/drivers/sony");remove_dir("/bus/hid/drivers");remove_dir("/bus/hid");remove_dir("/bus");CHECK(rmdir(root)==0);
    puts("DS4 lightbar: exact legacy Sony channels, ranges, global enable and ownership verified");return 0;
}
