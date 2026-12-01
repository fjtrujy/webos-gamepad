#define _DARWIN_C_SOURCE
#define _XOPEN_SOURCE 700
#include "gamepad/ds3_leds.h"
#include "gamepad/capabilities.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
static char root[]="/tmp/wgp-ds3-leds-XXXXXX";
static void path(char *p,const char *s){CHECK(snprintf(p,1024,"%s%s",root,s)<1024);}
static void dir(const char *s){char p[1024];path(p,s);CHECK(mkdir(p,0700)==0);}
static void file(const char *s,const char *value){char p[1024];FILE *f;path(p,s);f=fopen(p,"w");CHECK(f&&fputs(value,f)>=0&&fclose(f)==0);}
static void link_to(const char *s,const char *target){char p[1024],t[1024];path(p,s);path(t,target);CHECK(symlink(t,p)==0);}
static void remove_file(const char *s){char p[1024];path(p,s);CHECK(unlink(p)==0);}
static void remove_dir(const char *s){char p[1024];path(p,s);CHECK(rmdir(p)==0);}
static const char parent[]="/devices/0003:054C:0268.0001";
static void led_path(char *out,unsigned i,const char *attr){CHECK(snprintf(out,512,"%s/leds/0003:054C:0268.0001::sony%u%s",parent,i,attr)<512);}
static void class_path(char *out,unsigned i){CHECK(snprintf(out,512,"/class/leds/0003:054C:0268.0001::sony%u",i)<512);}
int main(void)
{
    gp_device d={.bus=3,.vendor=0x054c,.product=0x0268,.sysfs="/devices/0003:054C:0268.0001/input/input8"};
    gp_ds3_leds result;unsigned i;char a[512],b[512];
    CHECK(mkdtemp(root));dir("/devices");dir(parent);dir("/devices/0003:054C:0268.0001/leds");
    dir("/class");dir("/class/leds");dir("/bus");dir("/bus/hid");dir("/bus/hid/drivers");dir("/bus/hid/drivers/sony");dir("/bus/hid/drivers/generic");
    link_to("/devices/0003:054C:0268.0001/driver","/bus/hid/drivers/sony");
    for(i=1;i<=4;i++){
        led_path(a,i,"");dir(a);class_path(b,i);link_to(b,a);
        led_path(a,i,"/max_brightness");file(a,"1\n");
        led_path(a,i,"/brightness");file(a,i==2||i==4?"1\n":"0\n");
    }
    CHECK(gp_read_ds3_leds(root,&d,&result)==GP_SNAPSHOT_OK&&result.mapped&&result.mask==10);
    {gp_capabilities caps;char json[512];FILE *out=tmpfile();CHECK(out);
     CHECK(gp_read_capabilities(root,&d,&caps)==GP_SNAPSHOT_OK&&caps.leds==4&&caps.player_leds.mapped&&caps.player_leds.mask==10);
     CHECK(gp_capabilities_json(out,&caps));rewind(out);CHECK(fgets(json,sizeof json,out));fclose(out);
     CHECK(strstr(json,"\"playerLedMask\":10")&&strstr(json,"\"writeEnabled\":false"));}
    d.product=0x05c4;CHECK(gp_read_ds3_leds(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED&&!result.mapped);d.product=0x0268;
    class_path(b,4);remove_file(b);CHECK(gp_read_ds3_leds(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED&&!result.mapped);
    led_path(a,3,"");link_to(b,a);CHECK(gp_read_ds3_leds(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED&&!result.mapped);
    remove_file(b);led_path(a,4,"");link_to(b,a);
    led_path(a,4,"/max_brightness");file(a,"255\n");CHECK(gp_read_ds3_leds(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED);file(a,"1\n");
    led_path(a,4,"/brightness");file(a,"2\n");CHECK(gp_read_ds3_leds(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED);remove_file(a);
    led_path(b,3,"/brightness");link_to(a,b);CHECK(gp_read_ds3_leds(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED);remove_file(a);file(a,"1\n");
    remove_file("/devices/0003:054C:0268.0001/driver");link_to("/devices/0003:054C:0268.0001/driver","/bus/hid/drivers/generic");
    CHECK(gp_read_ds3_leds(root,&d,&result)==GP_SNAPSHOT_UNSUPPORTED);
    remove_file("/devices/0003:054C:0268.0001/driver");
    for(i=1;i<=4;i++){class_path(b,i);remove_file(b);led_path(a,i,"/brightness");remove_file(a);led_path(a,i,"/max_brightness");remove_file(a);led_path(a,i,"");remove_dir(a);}
    remove_dir("/devices/0003:054C:0268.0001/leds");remove_dir(parent);remove_dir("/devices");remove_dir("/class/leds");remove_dir("/class");
    remove_dir("/bus/hid/drivers/generic");remove_dir("/bus/hid/drivers/sony");remove_dir("/bus/hid/drivers");remove_dir("/bus/hid");remove_dir("/bus");CHECK(rmdir(root)==0);
    puts("DS3 LED map: exact legacy Sony four-channel identity, brightness and cross-device rejection verified");return 0;
}
