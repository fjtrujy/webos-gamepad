#define _DEFAULT_SOURCE
#include "linux_auxiliary_internal.h"
#include <errno.h>
#include <linux/input.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
#define BYTES(n) (((n)+7u)/8u)
typedef struct {
    gp_device d;
    bool touch,bad_id,wrong_property,gamepad,partial,fail,unstable,duplicate;
    unsigned slots,reads,identity_calls,unexpected;
} fixture;
static void set(void *ptr,unsigned n){((unsigned char *)ptr)[n/8]|=1u<<(n%8);}
static int control(void *ctx,unsigned long request,void *arg)
{
    fixture *f=ctx;
    if(request==EVIOCGID){
        struct input_id *id=arg;++f->identity_calls;
        *id=(struct input_id){f->d.bus,f->d.vendor,f->d.product,f->d.version};
        if(f->bad_id)id->product=1;
        return 0;
    }
    if(request==EVIOCGNAME(GP_NAME_SIZE+1)){strcpy(arg,f->d.name);return 0;}
    if(request==EVIOCGUNIQ(GP_ID_SIZE+1)){strcpy(arg,f->d.unique);return 0;}
    if(request==EVIOCGPHYS(GP_ID_SIZE+1)){strcpy(arg,f->d.physical);return 0;}
    if(request==EVIOCGPROP(BYTES(INPUT_PROP_CNT))){
        set(arg,f->wrong_property?(f->touch?INPUT_PROP_ACCELEROMETER:INPUT_PROP_BUTTONPAD):(f->touch?INPUT_PROP_BUTTONPAD:INPUT_PROP_ACCELEROMETER));return 0;
    }
    if(request==EVIOCGBIT(0,BYTES(EV_CNT))){set(arg,EV_ABS);if(f->touch)set(arg,EV_KEY);return 0;}
    if(request==EVIOCGBIT(EV_KEY,BYTES(KEY_CNT))){if(f->touch)set(arg,BTN_LEFT);if(f->gamepad)set(arg,304);return 0;}
    if(request==EVIOCGBIT(EV_ABS,BYTES(ABS_CNT))){
        if(f->touch){set(arg,ABS_MT_SLOT);set(arg,ABS_MT_POSITION_X);set(arg,ABS_MT_POSITION_Y);set(arg,ABS_MT_TRACKING_ID);}
        else for(unsigned i=0;i<(f->partial?4:6);i++)set(arg,i);
        return 0;
    }
    if(request==EVIOCGKEY(BYTES(KEY_CNT))){set(arg,BTN_LEFT);return 0;}
    if(f->touch){
        struct input_absinfo *a=arg;
        if(request==EVIOCGABS(ABS_MT_SLOT)){*a=(struct input_absinfo){.value=0,.minimum=0,.maximum=(int)f->slots-1};return 0;}
        if(request==EVIOCGABS(ABS_MT_POSITION_X)){*a=(struct input_absinfo){.minimum=0,.maximum=1919};return 0;}
        if(request==EVIOCGABS(ABS_MT_POSITION_Y)){*a=(struct input_absinfo){.minimum=0,.maximum=1079};return 0;}
        if(request==EVIOCGMTSLOTS((f->slots+1)*sizeof(int32_t))){
            int32_t *data=arg;unsigned i;
            if(f->fail)return -1;
            if(data[0]==ABS_MT_TRACKING_ID)++f->reads;
            for(i=0;i<f->slots;i++){
                if(data[0]==ABS_MT_TRACKING_ID)data[i+1]=f->duplicate?10:10+(int32_t)i;
                else if(data[0]==ABS_MT_POSITION_X)data[i+1]=100+(int32_t)i+(f->unstable?(int32_t)f->reads:0);
                else if(data[0]==ABS_MT_POSITION_Y)data[i+1]=200+(int32_t)i;
                else {++f->unexpected;return -1;}
            }
            return 0;
        }
    }else{
        for(unsigned i=0;i<6;i++)if(request==EVIOCGABS(i)){
            struct input_absinfo *a=arg;
            if(f->fail&&i==2)return -1;
            *a=(struct input_absinfo){.value=(int32_t)i-3,.minimum=-32768,.maximum=32767,.resolution=8192};
            return 0;
        }
    }
    ++f->unexpected;return -1;
}
int main(void)
{
    fixture f={.d={.bus=5,.vendor=1356,.product=0x0ce6,.version=0x8001,.name="Fixture Motion Sensors",.unique="02:00:00:00:00:01"},.slots=2};
    gp_motion_state m;gp_touch_state t;
    CHECK(gp_linux_read_motion(control,&f,&f.d,&m)==GP_SNAPSHOT_OK&&m.mask==63&&m.axes[0].value==-3&&m.axes[5].resolution==8192&&f.identity_calls==2);
    f.partial=true;CHECK(gp_linux_read_motion(control,&f,&f.d,&m)==GP_SNAPSHOT_OK&&m.mask==7&&!m.axes[3].resolution);
    f.partial=false;f.fail=true;CHECK(gp_linux_read_motion(control,&f,&f.d,&m)==GP_SNAPSHOT_IO&&!m.mask);
    f.fail=false;f.gamepad=true;CHECK(gp_linux_read_motion(control,&f,&f.d,&m)==GP_SNAPSHOT_UNSUPPORTED&&!m.mask);
    f.gamepad=false;f.wrong_property=true;CHECK(gp_linux_read_motion(control,&f,&f.d,&m)==GP_SNAPSHOT_UNSUPPORTED);
    f.wrong_property=false;f.bad_id=true;CHECK(gp_linux_read_motion(control,&f,&f.d,&m)==GP_SNAPSHOT_GONE);
    f.bad_id=false;f.touch=true;strcpy(f.d.name,"Fixture Touchpad");
    CHECK(gp_linux_read_touch(control,&f,&f.d,&t)==GP_SNAPSHOT_OK&&t.slots==2&&t.clicked&&t.contacts[0].tracking_id==10&&t.contacts[1].tracking_id==11&&t.contacts[1].x==101&&t.contacts[1].y==201);
    CHECK(f.reads==2);
    f.unstable=true;CHECK(gp_linux_read_touch(control,&f,&f.d,&t)==GP_SNAPSHOT_IO&&!t.slots);
    f.unstable=false;f.duplicate=true;CHECK(gp_linux_read_touch(control,&f,&f.d,&t)==GP_SNAPSHOT_IO&&!t.slots);
    f.duplicate=false;f.slots=3;CHECK(gp_linux_read_touch(control,&f,&f.d,&t)==GP_SNAPSHOT_UNSUPPORTED&&!t.slots);
    f.slots=1;CHECK(gp_linux_read_touch(control,&f,&f.d,&t)==GP_SNAPSHOT_OK&&t.slots==1&&t.contacts[1].tracking_id==-1);
    f.fail=true;CHECK(gp_linux_read_touch(control,&f,&f.d,&t)==GP_SNAPSHOT_IO&&!t.slots);
    f.fail=false;f.gamepad=true;CHECK(gp_linux_read_touch(control,&f,&f.d,&t)==GP_SNAPSHOT_UNSUPPORTED);
    CHECK(!f.unexpected);
    f.d.product=0x0268;CHECK(gp_linux_read_touch(control,&f,&f.d,&t)==GP_SNAPSHOT_UNSUPPORTED);
    puts("Injected auxiliary ioctl reads: identity, exact properties, axis groups, MT slots, unstable and malformed samples passed");return 0;
}
