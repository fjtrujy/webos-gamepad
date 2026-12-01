#define _DARWIN_C_SOURCE
#define _XOPEN_SOURCE 700
#include "gamepad/dualsense_leds.h"
#include "gamepad/capabilities.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
static char root[]="/tmp/wgp-ds5-leds-XXXXXX";
static void path(char *p,const char *s){CHECK(snprintf(p,1024,"%s%s",root,s)<1024);}
static void dir(const char *s){char p[1024];path(p,s);CHECK(mkdir(p,0700)==0);}
static void file(const char *s,const char *value){char p[1024];FILE *f;path(p,s);f=fopen(p,"w");CHECK(f&&fputs(value,f)>=0&&fclose(f)==0);}
static void link_to(const char *s,const char *target){char p[1024],t[1024];path(p,s);path(t,target);CHECK(symlink(t,p)==0);}
static void remove_file(const char *s){char p[1024];path(p,s);CHECK(unlink(p)==0);}
static void remove_dir(const char *s){char p[1024];path(p,s);CHECK(rmdir(p)==0);}
static const char parent[]="/devices/0005:054C:0CE6.0002";
static const char *names[]={"rgb:indicator","white:player-1","white:player-2","white:player-3","white:player-4","white:player-5"};
static void led_path(char *out,unsigned i,const char *attr){CHECK(snprintf(out,512,"%s/leds/input8:%s%s",parent,names[i],attr)<512);}
static void class_path(char *out,unsigned i){CHECK(snprintf(out,512,"/class/leds/input8:%s",names[i])<512);}
int main(void)
{
    gp_device d={.bus=5,.vendor=0x054c,.product=0x0ce6,.sysfs="/devices/0005:054C:0CE6.0002/input/input8"};
    gp_dualsense_leds result;unsigned i;char a[512],b[512];
    CHECK(mkdtemp(root));dir("/devices");dir(parent);dir("/devices/0005:054C:0CE6.0002/leds");
    dir("/devices/0005:054C:0CE6.0002/input");dir(d.sysfs);
    dir("/class");dir("/class/leds");dir("/bus");dir("/bus/hid");dir("/bus/hid/drivers");dir("/bus/hid/drivers/playstation");dir("/bus/hid/drivers/generic");
    link_to("/devices/0005:054C:0CE6.0002/driver","/bus/hid/drivers/playstation");
    file("/devices/0005:054C:0CE6.0002/firmware_version","0x00010203\n");
    file("/devices/0005:054C:0CE6.0002/hardware_version","0xffffffff\n");
    for(i=0;i<6;i++){
        led_path(a,i,"");dir(a);class_path(b,i);link_to(b,a);
        led_path(a,i,"/max_brightness");file(a,i?"1\n":"255\n");
        led_path(a,i,"/brightness");file(a,i?(i==3?"1\n":"0\n"):"192\n");
    }
    led_path(a,0,"/multi_index");file(a,"blue red green\n");
    led_path(a,0,"/multi_intensity");file(a,"128 16 32\n");
    CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_OK&&result.rgb_mapped&&result.players_mapped);
    CHECK(result.red==16&&result.green==32&&result.blue==128&&result.brightness==192&&result.player_mask==4);
    {gp_capabilities caps;char json[1024];FILE *out=tmpfile();CHECK(out);
     CHECK(gp_read_capabilities(root,&d,&caps)==GP_SNAPSHOT_OK&&caps.leds==6&&caps.dualsense_leds.rgb_mapped&&caps.dualsense_leds.players_mapped);
     CHECK(caps.playstation_versions.firmware_known&&caps.playstation_versions.firmware==0x10203&&caps.playstation_versions.hardware_known&&caps.playstation_versions.hardware==UINT32_MAX);
     CHECK(gp_capabilities_json(out,&caps));rewind(out);CHECK(fgets(json,sizeof json,out));fclose(out);
     CHECK(strstr(json,"\"dualsenseLeds\":{\"lightbar\":{\"red\":16,\"green\":32,\"blue\":128,\"brightness\":192},\"playerMask\":4}")&&strstr(json,"\"writeEnabled\":false")&&strstr(json,"\"playstationVersions\":{\"firmware\":\"0x00010203\",\"hardware\":\"0xffffffff\"}"));}
    {gp_capabilities caps;
     file("/devices/0005:054C:0CE6.0002/firmware_version","0x0001020G\n");
     CHECK(gp_read_capabilities(root,&d,&caps)==GP_SNAPSHOT_OK&&!caps.playstation_versions.firmware_known&&caps.playstation_versions.hardware_known);
     remove_file("/devices/0005:054C:0CE6.0002/firmware_version");
     link_to("/devices/0005:054C:0CE6.0002/firmware_version","/devices/0005:054C:0CE6.0002/hardware_version");
     CHECK(gp_read_capabilities(root,&d,&caps)==GP_SNAPSHOT_OK&&!caps.playstation_versions.firmware_known&&caps.playstation_versions.hardware_known);
     remove_file("/devices/0005:054C:0CE6.0002/firmware_version");
     file("/devices/0005:054C:0CE6.0002/firmware_version","0x00000000\n");}
    led_path(a,0,"/multi_index");file(a,"red red blue\n");
    CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_OK&&!result.rgb_mapped&&result.players_mapped);
    file(a,"red green blue white\n");CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_OK&&!result.rgb_mapped);
    file(a,"red green blue\n");
    led_path(a,0,"/multi_intensity");file(a,"0 1 256\n");CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_OK&&!result.rgb_mapped);
    file(a,"0 1\n");CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_OK&&!result.rgb_mapped);
    file(a,"0 1 2 3\n");CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_OK&&!result.rgb_mapped);
    file(a,"0 1 2\n");CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_OK&&result.rgb_mapped&&result.red==0&&result.green==1&&result.blue==2);
    class_path(b,5);remove_file(b);CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_OK&&result.rgb_mapped&&!result.players_mapped);
    led_path(a,4,"");link_to(b,a);CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_OK&&result.rgb_mapped&&!result.players_mapped);
    remove_file(b);led_path(a,5,"");link_to(b,a);
    strcpy(d.sysfs,"/devices/0005:054C:0CE6.0002/input/input9");dir(d.sysfs);
    CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED&&!result.rgb_mapped&&!result.players_mapped);
    remove_dir(d.sysfs);strcpy(d.sysfs,"/devices/0005:054C:0CE6.0002/input/input8");
    d.product=0x0268;CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED);d.product=0x0ce6;
    remove_file("/devices/0005:054C:0CE6.0002/driver");link_to("/devices/0005:054C:0CE6.0002/driver","/bus/hid/drivers/generic");
    CHECK(gp_read_dualsense_leds(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED);
    {gp_capabilities caps;CHECK(gp_read_capabilities(root,&d,&caps)==GP_SNAPSHOT_OK&&!caps.playstation_versions.firmware_known&&!caps.playstation_versions.hardware_known);}
    remove_file("/devices/0005:054C:0CE6.0002/driver");
    led_path(a,0,"/multi_index");remove_file(a);led_path(a,0,"/multi_intensity");remove_file(a);
    for(i=0;i<6;i++){class_path(b,i);remove_file(b);led_path(a,i,"/brightness");remove_file(a);led_path(a,i,"/max_brightness");remove_file(a);led_path(a,i,"");remove_dir(a);}
    remove_file("/devices/0005:054C:0CE6.0002/firmware_version");remove_file("/devices/0005:054C:0CE6.0002/hardware_version");
    remove_dir(d.sysfs);remove_dir("/devices/0005:054C:0CE6.0002/input");
    remove_dir("/devices/0005:054C:0CE6.0002/leds");remove_dir(parent);remove_dir("/devices");remove_dir("/class/leds");remove_dir("/class");
    remove_dir("/bus/hid/drivers/generic");remove_dir("/bus/hid/drivers/playstation");remove_dir("/bus/hid/drivers");remove_dir("/bus/hid");remove_dir("/bus");CHECK(rmdir(root)==0);
    puts("DualSense LEDs: exact modern driver, input ownership, color order, independent white pattern and malformed values verified");return 0;
}
