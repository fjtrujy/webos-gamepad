#define _XOPEN_SOURCE 700
#include "gamepad/linux_auxiliary.h"
#include <string.h>
#ifdef GAMEPAD_HAVE_EVDEV
#include "linux_auxiliary_internal.h"
#include "auxiliary_reader_internal.h"
#include <stdlib.h>
#include <time.h>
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
struct gp_linux_auxiliary_reader {
    int fd;
    gp_auxiliary_kind kind;
    gp_device primary,child;
    gp_linux_identity identity;
    struct stat primary_inode;
    gp_auxiliary_decoder decoder;
    uint64_t checked_ms;
};
static bool primary_current(const gp_linux_auxiliary_reader *r)
{
    char path[GP_SYSFS_SIZE+5];struct stat st;
    return snprintf(path,sizeof path,"/sys%s",r->primary.sysfs)<(int)sizeof path&&
        !lstat(path,&st)&&S_ISDIR(st.st_mode)&&st.st_dev==r->primary_inode.st_dev&&
        st.st_ino==r->primary_inode.st_ino;
}
static bool current(const gp_linux_auxiliary_reader *r)
{return r->fd>=0&&primary_current(r)&&gp_linux_identity_current(&r->child,r->fd,&r->identity);}
static bool full_current(const gp_linux_auxiliary_reader *r)
{
    gp_auxiliary_capabilities caps;gp_auxiliary_selection s;
    if(!current(r)||!gp_linux_fresh_candidate(&r->primary)||
       gp_find_auxiliary("/sys",&r->primary,&caps,&s)!=GP_SNAPSHOT_OK)return false;
    return (r->kind==GP_AUX_TOUCH?(s.touch_found&&gp_device_matches(&s.touch,&r->child)):
        (s.motion_found&&gp_device_matches(&s.motion,&r->child)))&&current(r);
}
static bool monotonic_ms(uint64_t *out)
{
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts)||ts.tv_sec<0)return false;
    *out=(uint64_t)ts.tv_sec*1000+(uint64_t)ts.tv_nsec/1000000;return true;
}
static gp_snapshot_result open_owned(const gp_device *primary,gp_auxiliary_kind kind,gp_linux_auxiliary_reader *r)
{
    gp_auxiliary_capabilities caps;gp_auxiliary_selection first;
    char path[128],primary_path[GP_SYSFS_SIZE+5];gp_snapshot_result rc;
    r->fd=-1;r->kind=kind;
    if(kind!=GP_AUX_MOTION&&kind!=GP_AUX_TOUCH)return GP_SNAPSHOT_INVALID;
    if(!model(primary)||!memchr(primary->sysfs,0,sizeof primary->sysfs))return GP_SNAPSHOT_UNSUPPORTED;
    r->primary=*primary;
    if(!gp_linux_fresh_candidate(primary))return GP_SNAPSHOT_GONE;
    if(snprintf(primary_path,sizeof primary_path,"/sys%s",primary->sysfs)>=(int)sizeof primary_path||
       lstat(primary_path,&r->primary_inode)||!S_ISDIR(r->primary_inode.st_mode))return GP_SNAPSHOT_GONE;
    rc=gp_find_auxiliary("/sys",primary,&caps,&first);if(rc!=GP_SNAPSHOT_OK)return rc;
    if(kind==GP_AUX_TOUCH?!first.touch_found:!first.motion_found)return GP_SNAPSHOT_UNSUPPORTED;
    r->child=kind==GP_AUX_TOUCH?first.touch:first.motion;
    snprintf(path,sizeof path,"/dev/input/%s",r->child.event);
    r->fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
    if(r->fd<0)return errno==EACCES||errno==EPERM?GP_SNAPSHOT_PERMISSION:GP_SNAPSHOT_GONE;
    if(!gp_linux_identity_pin(&r->child,r->fd,&r->identity)||!full_current(r))return GP_SNAPSHOT_GONE;
    if(!monotonic_ms(&r->checked_ms))return GP_SNAPSHOT_IO;
    return GP_SNAPSHOT_OK;
}
static gp_snapshot_result resnapshot(void *ctx,gp_auxiliary_sample *out)
{
    gp_linux_auxiliary_reader *r=ctx;gp_snapshot_result rc;
    memset(out,0,sizeof *out);
    if(!full_current(r))return GP_SNAPSHOT_GONE;
    rc=r->kind==GP_AUX_TOUCH?gp_linux_read_touch(control,&r->fd,&r->child,&out->state.touch):
        gp_linux_read_motion(control,&r->fd,&r->child,&out->state.motion);
    if(rc==GP_SNAPSHOT_OK&&!full_current(r))rc=GP_SNAPSHOT_GONE;
    if(rc==GP_SNAPSHOT_OK)out->kind=r->kind;
    else memset(out,0,sizeof *out);
    return rc;
}
static int read_events(void *ctx,gp_event *out,size_t cap)
{
    gp_linux_auxiliary_reader *r=ctx;struct input_event events[32];
    ssize_t bytes;size_t i,n;unsigned retries=0;
    if(!cap||cap>32)return -1;
    do {bytes=read(r->fd,events,cap*sizeof events[0]);}
    while(bytes<0&&errno==EINTR&&++retries<4);
    if(bytes<0&&(errno==EAGAIN||errno==EWOULDBLOCK))return 0;
    if(bytes<=0||(size_t)bytes%sizeof events[0])return -1;
    n=(size_t)bytes/sizeof events[0];if(n>cap)return -1;
    for(i=0;i<n;i++)out[i]=(gp_event){events[i].type,events[i].code,events[i].value};
    return (int)n;
}
static gp_snapshot_result sample(const gp_device *primary,bool touch,void *out)
{
    gp_linux_auxiliary_reader r;gp_auxiliary_sample s;
    gp_snapshot_result rc=open_owned(primary,touch?GP_AUX_TOUCH:GP_AUX_MOTION,&r);
    if(rc==GP_SNAPSHOT_OK)rc=resnapshot(&r,&s);
    if(r.fd>=0)close(r.fd);
    if(rc==GP_SNAPSHOT_OK){
        if(touch)*(gp_touch_state *)out=s.state.touch;
        else *(gp_motion_state *)out=s.state.motion;
    }
    return rc;
}
void gp_linux_auxiliary_close(gp_linux_auxiliary_reader *r)
{if(r){if(r->fd>=0)close(r->fd);free(r);}}
gp_snapshot_result gp_linux_auxiliary_open(const gp_device *d,gp_auxiliary_kind kind,gp_linux_auxiliary_reader **out)
{
    gp_linux_auxiliary_reader *r;gp_auxiliary_sample initial;
    gp_snapshot_result rc;gp_event ignored[32];unsigned batch;int n=-1;
    if(!out)return GP_SNAPSHOT_INVALID;
    *out=NULL;r=calloc(1,sizeof *r);if(!r)return GP_SNAPSHOT_IO;
    rc=open_owned(d,kind,r);if(rc!=GP_SNAPSHOT_OK)goto fail;
    rc=resnapshot(r,&initial);if(rc!=GP_SNAPSHOT_OK)goto fail;
    for(batch=0;batch<8;batch++)if((n=read_events(r,ignored,32))<=0)break;
    if(n){rc=GP_SNAPSHOT_IO;goto fail;}
    rc=resnapshot(r,&initial);if(rc!=GP_SNAPSHOT_OK)goto fail;
    if(!gp_auxiliary_decoder_init(&r->decoder,&initial)){rc=GP_SNAPSHOT_IO;goto fail;}
    *out=r;return GP_SNAPSHOT_OK;
fail:
    gp_linux_auxiliary_close(r);return rc;
}
int gp_linux_auxiliary_fd(const gp_linux_auxiliary_reader *r)
{return r&&r->decoder.kind?r->fd:-1;}
bool gp_linux_auxiliary_snapshot(const gp_linux_auxiliary_reader *r,gp_auxiliary_sample *out)
{return gp_auxiliary_decoder_snapshot(r?&r->decoder:NULL,out);}
gp_snapshot_result gp_linux_auxiliary_pump(gp_linux_auxiliary_reader *r,gp_auxiliary_frame_fn cb,void *ctx)
{
    uint64_t now;gp_snapshot_result rc=GP_SNAPSHOT_GONE;
    if(!r||!r->decoder.kind)return GP_SNAPSHOT_INVALID;
    if(!current(r)||!monotonic_ms(&now))goto fail;
    if(now<r->checked_ms||now-r->checked_ms>=250){
        if(!full_current(r))goto fail;
        r->checked_ms=now;
    }
    rc=gp_auxiliary_pump(&r->decoder,read_events,resnapshot,r,cb,ctx);
    if(rc==GP_SNAPSHOT_OK&&current(r))return rc;
    if(rc==GP_SNAPSHOT_OK)rc=GP_SNAPSHOT_GONE;
fail:
    gp_auxiliary_decoder_disconnect(&r->decoder);
    if(r->fd>=0){close(r->fd);r->fd=-1;}
    return rc;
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
gp_snapshot_result gp_linux_auxiliary_open(const gp_device *d,gp_auxiliary_kind kind,gp_linux_auxiliary_reader **out)
{(void)d;(void)kind;if(out)*out=NULL;return GP_SNAPSHOT_UNSUPPORTED;}
int gp_linux_auxiliary_fd(const gp_linux_auxiliary_reader *r){(void)r;return -1;}
bool gp_linux_auxiliary_snapshot(const gp_linux_auxiliary_reader *r,gp_auxiliary_sample *out)
{(void)r;if(out)memset(out,0,sizeof *out);return false;}
gp_snapshot_result gp_linux_auxiliary_pump(gp_linux_auxiliary_reader *r,gp_auxiliary_frame_fn cb,void *ctx)
{(void)r;(void)cb;(void)ctx;return GP_SNAPSHOT_UNSUPPORTED;}
void gp_linux_auxiliary_close(gp_linux_auxiliary_reader *r){(void)r;}
gp_snapshot_result gp_linux_motion_snapshot(const gp_device *d,gp_motion_state *out)
{(void)d;if(out)memset(out,0,sizeof *out);return GP_SNAPSHOT_UNSUPPORTED;}
gp_snapshot_result gp_linux_touch_snapshot(const gp_device *d,gp_touch_state *out)
{(void)d;if(out)memset(out,0,sizeof *out);return GP_SNAPSHOT_UNSUPPORTED;}
#endif
