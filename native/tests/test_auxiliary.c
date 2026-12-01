#define _DARWIN_C_SOURCE
#define _XOPEN_SOURCE 700
#include "gamepad/capabilities.h"
#include "auxiliary_internal.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <inttypes.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
static char root[]="/tmp/wgp-auxiliary-XXXXXX";
static const char parent[]="/devices/0005:054C:05C4.0002";
static void path(char *p,const char *s){CHECK(snprintf(p,1024,"%s%s",root,s)<1024);}
static void dir(const char *s){char p[1024];path(p,s);CHECK(mkdir(p,0700)==0);}
static void file(const char *s,const char *value){char p[1024];FILE *f;path(p,s);f=fopen(p,"w");CHECK(f&&fputs(value,f)>=0&&fclose(f)==0);}
static void link_to(const char *s,const char *target){char p[1024],t[1024];path(p,s);path(t,target);CHECK(symlink(t,p)==0);}
static void rm(const char *s){char p[1024];path(p,s);CHECK(unlink(p)==0);}
static void rd(const char *s){char p[1024];path(p,s);CHECK(rmdir(p)==0);}
static void child(char *s,unsigned id,const char *suffix){CHECK(snprintf(s,512,"%s/input/input%u%s",parent,id,suffix)<512);}
static void attr(unsigned id,const char *suffix,const char *value){char s[512];child(s,id,suffix);file(s,value);}
static void axes(unsigned id,uint64_t mask){
    char buf[64];
    if(sizeof(unsigned long)==4&&mask>>32)snprintf(buf,sizeof buf,"%" PRIx32 " %" PRIx32 "\n",(uint32_t)(mask>>32),(uint32_t)mask);
    else snprintf(buf,sizeof buf,"%" PRIx64 "\n",mask);
    attr(id,"/capabilities/abs",buf);
}
static void make(unsigned id,const char *name,const char *props,uint64_t mask){
    char s[512];child(s,id,"");dir(s);child(s,id,"/id");dir(s);child(s,id,"/capabilities");dir(s);
    attr(id,"/id/bustype","0005\n");attr(id,"/id/vendor","054c\n");attr(id,"/id/product","05c4\n");attr(id,"/id/version","8001\n");
    attr(id,"/name",name);attr(id,"/properties",props);axes(id,mask);
}
static void remove_child(unsigned id){
    const char *files[]={"/id/bustype","/id/vendor","/id/product","/id/version","/name","/properties","/capabilities/abs"};
    char s[512];unsigned i;for(i=0;i<sizeof files/sizeof files[0];i++){child(s,id,files[i]);rm(s);}
    child(s,id,"/id");rd(s);child(s,id,"/capabilities");rd(s);child(s,id,"");rd(s);
}
int main(void){
    const uint64_t mt=(UINT64_C(1)<<47)|(UINT64_C(1)<<53)|(UINT64_C(1)<<54)|(UINT64_C(1)<<57);
    gp_device d={.bus=5,.vendor=0x054c,.product=0x05c4,.version=0x8001,.name="Wireless Controller",.sysfs="/devices/0005:054C:05C4.0002/input/input8"};
    gp_auxiliary_capabilities a;gp_auxiliary_selection selection;gp_capabilities c;char s[512],target[512],json[2048];FILE *out;
    CHECK(mkdtemp(root));dir("/devices");dir(parent);dir("/devices/0005:054C:05C4.0002/input");
    dir("/bus");dir("/bus/hid");dir("/bus/hid/drivers");dir("/bus/hid/drivers/playstation");dir("/bus/hid/drivers/sony");
    link_to("/devices/0005:054C:05C4.0002/driver","/bus/hid/drivers/playstation");
    make(8,"Wireless Controller\n","0\n",0x3003f);
    make(9,"Wireless Controller Motion Sensors\n","40\n",63);
    make(10,"Wireless Controller Touchpad\n","5\n",mt);
    CHECK(gp_read_auxiliary(root,&d,&a)==GP_SNAPSHOT_OK&&a.accelerometer&&a.gyroscope&&a.touchpad&&!a.integrated_touchpad);
    CHECK(gp_read_capabilities(root,&d,&c)==GP_SNAPSHOT_OK&&c.auxiliary.touchpad);
    out=tmpfile();CHECK(out&&gp_capabilities_json(out,&c));rewind(out);CHECK(fgets(json,sizeof json,out));fclose(out);
    CHECK(strstr(json,"\"auxiliary\":{\"accelerometer\":true,\"gyroscope\":true,\"touchpad\":\"separate\"}"));
    dir("/class");dir("/class/input");
    child(s,9,"/event19");dir(s);link_to("/class/input/event19",s);
    child(target,9,"");child(s,9,"/event19/device");link_to(s,target);
    attr(9,"/uniq","\n");attr(9,"/phys","\n");
    child(s,10,"/event20");dir(s);link_to("/class/input/event20",s);
    child(target,10,"");child(s,10,"/event20/device");link_to(s,target);
    attr(10,"/uniq","\n");attr(10,"/phys","\n");
    CHECK(gp_find_auxiliary(root,&d,&a,&selection)==GP_SNAPSHOT_OK&&selection.motion_found&&selection.touch_found);
    CHECK(!strcmp(selection.motion.event,"event19")&&!strcmp(selection.touch.event,"event20"));
    strcpy(d.unique,"02:00:00:00:00:01");CHECK(gp_find_auxiliary(root,&d,&a,&selection)==GP_SNAPSHOT_OK&&!selection.motion_found&&!selection.touch_found);d.unique[0]=0;
    child(s,9,"/event21");dir(s);
    CHECK(gp_find_auxiliary(root,&d,&a,&selection)==GP_SNAPSHOT_OK&&!selection.motion_found&&selection.touch_found);
    rd(s);
    rm("/class/input/event19");child(s,10,"/event20");link_to("/class/input/event19",s);
    CHECK(gp_find_auxiliary(root,&d,&a,&selection)==GP_SNAPSHOT_OK&&!selection.motion_found&&selection.touch_found);
    rm("/class/input/event19");rm("/class/input/event20");
    child(s,9,"/event19/device");rm(s);child(s,9,"/event19");rd(s);
    child(s,10,"/event20/device");rm(s);child(s,10,"/event20");rd(s);
    child(s,9,"/uniq");rm(s);child(s,9,"/phys");rm(s);child(s,10,"/uniq");rm(s);child(s,10,"/phys");rm(s);
    rd("/class/input");rd("/class");
    axes(9,7);CHECK(gp_read_auxiliary(root,&d,&a)==GP_SNAPSHOT_OK&&a.accelerometer&&!a.gyroscope&&a.touchpad);
    attr(9,"/capabilities/abs","zz\n");CHECK(gp_read_auxiliary(root,&d,&a)==GP_SNAPSHOT_OK&&!a.accelerometer&&!a.gyroscope&&a.touchpad);
    axes(9,63);attr(9,"/id/version","0001\n");CHECK(gp_read_auxiliary(root,&d,&a)==GP_SNAPSHOT_OK&&!a.accelerometer&&!a.gyroscope&&a.touchpad);
    attr(9,"/id/version","8001\n");make(11,"Wireless Controller Motion Sensors\n","40\n",63);
    CHECK(gp_read_auxiliary(root,&d,&a)==GP_SNAPSHOT_OK&&!a.accelerometer&&!a.gyroscope&&a.touchpad);
    remove_child(11);child(s,11,"");child(target,9,"");link_to(s,target);
    CHECK(gp_read_auxiliary(root,&d,&a)==GP_SNAPSHOT_OK&&a.accelerometer&&a.gyroscope);rm(s);
    attr(10,"/properties","0\n");CHECK(gp_read_auxiliary(root,&d,&a)==GP_SNAPSHOT_OK&&!a.touchpad&&a.accelerometer);
    attr(10,"/properties","5\n");child(s,10,"/capabilities/abs");rm(s);child(target,9,"/capabilities/abs");link_to(s,target);
    CHECK(gp_read_auxiliary(root,&d,&a)==GP_SNAPSHOT_OK&&!a.touchpad&&a.accelerometer);rm(s);axes(10,mt);
    rm("/devices/0005:054C:05C4.0002/driver");link_to("/devices/0005:054C:05C4.0002/driver","/bus/hid/drivers/sony");
    CHECK(gp_read_auxiliary(root,&d,&a)==GP_SNAPSHOT_UNSUPPORTED&&!a.touchpad);
    axes(8,mt|0x3003f);CHECK(gp_read_auxiliary(root,&d,&a)==GP_SNAPSHOT_OK&&a.touchpad&&a.integrated_touchpad&&!a.accelerometer&&!a.gyroscope);
    d.product=0x0268;CHECK(gp_read_auxiliary(root,&d,&a)==GP_SNAPSHOT_UNSUPPORTED&&!a.touchpad);d.product=0x05c4;
    for(unsigned i=8;i<=10;i++)remove_child(i);
    rm("/devices/0005:054C:05C4.0002/driver");rd("/devices/0005:054C:05C4.0002/input");rd(parent);rd("/devices");
    rd("/bus/hid/drivers/sony");rd("/bus/hid/drivers/playstation");rd("/bus/hid/drivers");rd("/bus/hid");rd("/bus");CHECK(rmdir(root)==0);
    puts("Auxiliary metadata: exact driver, identity, bitmaps, ambiguity and legacy integrated touchpad passed");return 0;
}
