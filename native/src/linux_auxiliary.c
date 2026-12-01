#define _XOPEN_SOURCE 700
#include "gamepad/linux_auxiliary.h"
#include <string.h>
#ifdef GAMEPAD_HAVE_EVDEV
#include "linux_auxiliary_internal.h"
#include "auxiliary_internal.h"
#include "linux_identity.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

/* Stable Linux input UAPI value, missing in the older SDK headers. */
#ifndef INPUT_PROP_ACCELEROMETER
#define INPUT_PROP_ACCELEROMETER 0x06
#endif
#define BYTES(n) (((n)+7u)/8u)
static bool bit(const unsigned char *b,unsigned n){return (b[n/8]&(1u<<(n%8)))!=0;}
static bool model(const gp_device *d)
{
    return d&&(d->bus==3||d->bus==5)&&d->vendor==0x054c&&
        (d->product==0x05c4||d->product==0x09cc||d->product==0x0ce6||d->product==0x0df2);
}
static bool gamepad_keys(const unsigned char *keys)
{
    unsigned i;
    for(i=0x120;i<=0x223;i++)if(gp_gamepad_button(i)&&bit(keys,i))return true;
    return false;
}
static gp_snapshot_result auxiliary_bits(gp_ioctl_fn io,void *ctx,const gp_device *d,bool touch,unsigned char *axes)
{
    unsigned char properties[BYTES(INPUT_PROP_CNT)]={0},keys[BYTES(KEY_CNT)]={0},types[BYTES(EV_CNT)]={0};
    gp_snapshot_result rc;
    if(!model(d))return GP_SNAPSHOT_UNSUPPORTED;
    rc=gp_linux_read_input_identity(io,ctx,d);if(rc!=GP_SNAPSHOT_OK)return rc;
    if(io(ctx,EVIOCGPROP(sizeof properties),properties)<0||
       io(ctx,EVIOCGBIT(0,sizeof types),types)<0||
       io(ctx,EVIOCGBIT(EV_ABS,BYTES(ABS_CNT)),axes)<0||
       io(ctx,EVIOCGBIT(EV_KEY,sizeof keys),keys)<0)return GP_SNAPSHOT_IO;
    if(!bit(types,EV_ABS)||gamepad_keys(keys))return GP_SNAPSHOT_UNSUPPORTED;
    if(touch){
        if(!bit(properties,INPUT_PROP_BUTTONPAD)||bit(properties,INPUT_PROP_ACCELEROMETER)||
           !bit(types,EV_KEY)||!bit(keys,BTN_LEFT)||
           !bit(axes,ABS_MT_SLOT)||!bit(axes,ABS_MT_POSITION_X)||!bit(axes,ABS_MT_POSITION_Y)||!bit(axes,ABS_MT_TRACKING_ID))
            return GP_SNAPSHOT_UNSUPPORTED;
    }else if(!bit(properties,INPUT_PROP_ACCELEROMETER)||bit(properties,INPUT_PROP_BUTTONPAD)||
             bit(axes,ABS_MT_SLOT)||bit(keys,BTN_LEFT))return GP_SNAPSHOT_UNSUPPORTED;
    return GP_SNAPSHOT_OK;
}
gp_snapshot_result gp_linux_read_motion(gp_ioctl_fn io,void *ctx,const gp_device *d,gp_motion_state *out)
{
    unsigned char axes[BYTES(ABS_CNT)]={0};gp_motion_state s={0};
    gp_motion_stream check;gp_snapshot_result rc;unsigned i,mask=0;
    if(!out)return GP_SNAPSHOT_INVALID;
    memset(out,0,sizeof *out);if(!io)return GP_SNAPSHOT_INVALID;
    rc=auxiliary_bits(io,ctx,d,false,axes);if(rc!=GP_SNAPSHOT_OK)return rc;
    for(i=0;i<6;i++)if(bit(axes,i))mask|=1u<<i;
    if((mask&7)==7)s.mask|=7;
    if((mask&56)==56)s.mask|=56;
    if(!s.mask)return GP_SNAPSHOT_UNSUPPORTED;
    for(i=0;i<6;i++)if(s.mask&(1u<<i)){
        struct input_absinfo a={0};
        if(io(ctx,EVIOCGABS(i),&a)<0)return GP_SNAPSHOT_IO;
        s.axes[i]=(gp_motion_axis){a.value,a.minimum,a.maximum,a.resolution};
    }
    if(!gp_motion_init(&check,&s))return GP_SNAPSHOT_UNSUPPORTED;
    rc=gp_linux_read_input_identity(io,ctx,d);if(rc!=GP_SNAPSHOT_OK)return rc;
    *out=s;return GP_SNAPSHOT_OK;
}
#ifdef EVIOCGMTSLOTS
static bool slots_read(gp_ioctl_fn io,void *ctx,unsigned code,unsigned n,int32_t values[GP_TOUCH_SLOTS])
{
    int32_t data[1+GP_TOUCH_SLOTS]={0};unsigned i;
    data[0]=(int32_t)code;
    if(io(ctx,EVIOCGMTSLOTS((n+1)*sizeof data[0]),data)<0)return false;
    for(i=0;i<n;i++)values[i]=data[i+1];
    return true;
}
static gp_snapshot_result touch_read(gp_ioctl_fn io,void *ctx,gp_touch_state *out)
{
    struct input_absinfo slot={0},x={0},y={0};
    int32_t ids[GP_TOUCH_SLOTS],xs[GP_TOUCH_SLOTS],ys[GP_TOUCH_SLOTS];
    unsigned char keys[BYTES(KEY_CNT)]={0};gp_touch_state s={0};gp_touch_stream check;unsigned i;
    if(io(ctx,EVIOCGABS(ABS_MT_SLOT),&slot)<0||io(ctx,EVIOCGABS(ABS_MT_POSITION_X),&x)<0||
       io(ctx,EVIOCGABS(ABS_MT_POSITION_Y),&y)<0)return GP_SNAPSHOT_IO;
    if(slot.minimum!=0||slot.maximum<0||slot.maximum>=GP_TOUCH_SLOTS||slot.value<0||slot.value>slot.maximum)
        return GP_SNAPSHOT_UNSUPPORTED;
    s.slots=(unsigned)slot.maximum+1;s.selected=(unsigned)slot.value;
    s.xmin=x.minimum;s.xmax=x.maximum;s.ymin=y.minimum;s.ymax=y.maximum;
    if(!slots_read(io,ctx,ABS_MT_TRACKING_ID,s.slots,ids)||!slots_read(io,ctx,ABS_MT_POSITION_X,s.slots,xs)||
       !slots_read(io,ctx,ABS_MT_POSITION_Y,s.slots,ys)||io(ctx,EVIOCGKEY(sizeof keys),keys)<0)return GP_SNAPSHOT_IO;
    s.clicked=bit(keys,BTN_LEFT);
    for(i=0;i<s.slots;i++){
        gp_touch_contact *c=&s.contacts[i];
        c->tracking_id=ids[i];c->x=xs[i];c->y=ys[i];
        c->x_known=xs[i]>=s.xmin&&xs[i]<=s.xmax;c->y_known=ys[i]>=s.ymin&&ys[i]<=s.ymax;
    }
    if(!gp_touch_init(&check,&s)||!gp_touch_snapshot(&check,out))return GP_SNAPSHOT_IO;
    return GP_SNAPSHOT_OK;
}
static bool same_touch(const gp_touch_state *a,const gp_touch_state *b)
{
    unsigned i;
    if(a->slots!=b->slots||a->selected!=b->selected||a->xmin!=b->xmin||a->xmax!=b->xmax||
       a->ymin!=b->ymin||a->ymax!=b->ymax||a->clicked!=b->clicked)return false;
    for(i=0;i<a->slots;i++){
        const gp_touch_contact *x=&a->contacts[i],*y=&b->contacts[i];
        if(x->tracking_id!=y->tracking_id||x->x_known!=y->x_known||x->y_known!=y->y_known||x->x!=y->x||x->y!=y->y)return false;
    }
    return true;
}
#endif
gp_snapshot_result gp_linux_read_touch(gp_ioctl_fn io,void *ctx,const gp_device *d,gp_touch_state *out)
{
    if(!out)return GP_SNAPSHOT_INVALID;
    memset(out,0,sizeof *out);
#ifdef EVIOCGMTSLOTS
    unsigned char axes[BYTES(ABS_CNT)]={0};gp_touch_state a,b;gp_snapshot_result rc;
    if(!io)return GP_SNAPSHOT_INVALID;
    rc=auxiliary_bits(io,ctx,d,true,axes);if(rc!=GP_SNAPSHOT_OK)return rc;
    rc=touch_read(io,ctx,&a);if(rc!=GP_SNAPSHOT_OK)return rc;
    rc=touch_read(io,ctx,&b);if(rc!=GP_SNAPSHOT_OK)return rc;
    if(!same_touch(&a,&b))return GP_SNAPSHOT_IO;
    rc=gp_linux_read_input_identity(io,ctx,d);if(rc!=GP_SNAPSHOT_OK)return rc;
    *out=b;return GP_SNAPSHOT_OK;
#else
    (void)io;(void)ctx;(void)d;return GP_SNAPSHOT_UNSUPPORTED;
#endif
}
static int control(void *ctx,unsigned long request,void *argument){return ioctl(*(int *)ctx,request,argument);}
static gp_snapshot_result sample(const gp_device *primary,bool touch,void *out)
{
    gp_auxiliary_capabilities caps;
    gp_auxiliary_selection first,after;
    gp_device *d;gp_linux_identity id;
    struct stat p_before,p_after;
    char path[128],primary_path[GP_SYSFS_SIZE+5];int fd;gp_snapshot_result rc;
    if(!model(primary)||!memchr(primary->sysfs,0,sizeof primary->sysfs))return GP_SNAPSHOT_UNSUPPORTED;
    if(!gp_linux_fresh_candidate(primary))return GP_SNAPSHOT_GONE;
    if(snprintf(primary_path,sizeof primary_path,"/sys%s",primary->sysfs)>=(int)sizeof primary_path||
       lstat(primary_path,&p_before)||!S_ISDIR(p_before.st_mode))return GP_SNAPSHOT_GONE;
    rc=gp_find_auxiliary("/sys",primary,&caps,&first);if(rc!=GP_SNAPSHOT_OK)return rc;
    if(touch?!first.touch_found:!first.motion_found)return GP_SNAPSHOT_UNSUPPORTED;
    d=touch?&first.touch:&first.motion;
    snprintf(path,sizeof path,"/dev/input/%s",d->event);
    fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return errno==EACCES||errno==EPERM?GP_SNAPSHOT_PERMISSION:GP_SNAPSHOT_GONE;
    if(!gp_linux_identity_pin(d,fd,&id))rc=GP_SNAPSHOT_GONE;
    else{
        rc=touch?gp_linux_read_touch(control,&fd,d,out):gp_linux_read_motion(control,&fd,d,out);
        if(rc==GP_SNAPSHOT_OK&&(!gp_linux_identity_current(d,fd,&id)||
           gp_find_auxiliary("/sys",primary,&caps,&after)!=GP_SNAPSHOT_OK||
           (touch?(!after.touch_found||!gp_device_matches(d,&after.touch)):(!after.motion_found||!gp_device_matches(d,&after.motion)))||
           lstat(primary_path,&p_after)||!S_ISDIR(p_after.st_mode)||p_before.st_dev!=p_after.st_dev||p_before.st_ino!=p_after.st_ino||
           !gp_linux_fresh_candidate(primary)))rc=GP_SNAPSHOT_GONE;
    }
    close(fd);return rc;
}
gp_snapshot_result gp_linux_motion_snapshot(const gp_device *d,gp_motion_state *out)
{
    gp_snapshot_result rc;
    if(!out)return GP_SNAPSHOT_INVALID;
    memset(out,0,sizeof *out);rc=sample(d,false,out);
    if(rc!=GP_SNAPSHOT_OK)memset(out,0,sizeof *out);
    return rc;
}
gp_snapshot_result gp_linux_touch_snapshot(const gp_device *d,gp_touch_state *out)
{
    gp_snapshot_result rc;
    if(!out)return GP_SNAPSHOT_INVALID;
    memset(out,0,sizeof *out);rc=sample(d,true,out);
    if(rc!=GP_SNAPSHOT_OK)memset(out,0,sizeof *out);
    return rc;
}
#else
gp_snapshot_result gp_linux_motion_snapshot(const gp_device *d,gp_motion_state *out)
{(void)d;if(out)memset(out,0,sizeof *out);return GP_SNAPSHOT_UNSUPPORTED;}
gp_snapshot_result gp_linux_touch_snapshot(const gp_device *d,gp_touch_state *out)
{(void)d;if(out)memset(out,0,sizeof *out);return GP_SNAPSHOT_UNSUPPORTED;}
#endif
