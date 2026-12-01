#define _XOPEN_SOURCE 700
#include "event_reader_internal.h"
#include "gamepad/feedback.h"
#include "linux_ff_internal.h"
#include "linux_leds_internal.h"
#include "linux_feedback_provider.h"
#include "led_owner.h"
#include "gamepad/ds3_leds.h"
#include <stdlib.h>
#include <string.h>

#ifdef GAMEPAD_HAVE_EVDEV
#include "linux_snapshot_internal.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/vfs.h>
#include <unistd.h>

struct gp_linux_event_reader {
    int fd;
    gp_device device;
    gp_event_stream stream;
};

static bool fresh_candidate(const gp_device *selected)
{
    gp_device *devices = calloc(GP_MAX_DEVICES, sizeof(*devices));
    FILE *file;
    size_t count = 0, i, matches = 0;
    if (!devices) return false;
    file = fopen("/proc/bus/input/devices", "r");
    if (file) {
        if (gp_inventory_read(file, sizeof(unsigned long) * CHAR_BIT, devices, GP_MAX_DEVICES, &count) == GP_OK)
            for (i = 0; i < count; ++i)
                if (gp_device_matches(selected, &devices[i])) ++matches;
        fclose(file);
    }
    free(devices);
    return matches == 1;
}

static bool valid_event(const char *event)
{
    size_t i;
    if (strncmp(event, "event", 5) || !event[5]) return false;
    for (i = 5; i < GP_HANDLER_SIZE; ++i) {
        if (!event[i]) return true;
        if (event[i] < '0' || event[i] > '9') return false;
    }
    return false;
}

static bool same_node(const gp_linux_event_reader *r)
{
    char path[128], expected[GP_SYSFS_SIZE + 5], resolved[PATH_MAX], extra;
    struct stat status;
    unsigned maj, min;
    int fields;
    FILE *file;
    if (fstat(r->fd, &status) < 0 || !S_ISCHR(status.st_mode)) return false;
    snprintf(path, sizeof(path), "/sys/class/input/%s/device", r->device.event);
    snprintf(expected, sizeof(expected), "/sys%s", r->device.sysfs);
    if (!realpath(path, resolved) || strcmp(resolved, expected)) return false;
    snprintf(path, sizeof(path), "/sys/class/input/%s/dev", r->device.event);
    file = fopen(path, "r");
    if (!file) return false;
    fields = fscanf(file, "%u:%u %c", &maj, &min, &extra);
    fclose(file);
    return fields == 2 && maj == major(status.st_rdev) && min == minor(status.st_rdev);
}

static int control(void *context, unsigned long request, void *argument)
{
    gp_linux_event_reader *r = context;
    return ioctl(r->fd, request, argument);
}

static gp_snapshot_result resnapshot(void *context, gp_snapshot *out)
{
    gp_linux_event_reader *r = context;
    if (!same_node(r)) return GP_SNAPSHOT_GONE;
    return gp_linux_read_state(control, r, &r->device, out);
}

static int read_events(void *context, gp_event *out, size_t capacity)
{
    gp_linux_event_reader *r = context;
    struct input_event events[32];
    ssize_t bytes;
    size_t i, count;
    unsigned retries = 0;
    if (!capacity || capacity > 32) return -1;
    do { bytes = read(r->fd, events, capacity * sizeof(events[0])); }
    while (bytes < 0 && errno == EINTR && ++retries < 4);
    if (bytes < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return 0;
    if (bytes <= 0 || (size_t)bytes % sizeof(events[0])) return -1;
    count = (size_t)bytes / sizeof(events[0]);
    if (count > capacity) return -1;
    for (i = 0; i < count; ++i)
        out[i] = (gp_event){events[i].type, events[i].code, events[i].value};
    return (int)count;
}

static gp_snapshot_result event_open(const gp_device *selected, gp_linux_event_reader **out,bool writable)
{
    gp_linux_event_reader *r;
    gp_snapshot initial;
    gp_event ignored[32];
    gp_snapshot_result result = GP_SNAPSHOT_IO;
    char path[sizeof("/dev/input/") + GP_HANDLER_SIZE];
    unsigned batch;
    int n = -1;
    if (!out) return GP_SNAPSHOT_INVALID;
    *out = NULL;
#ifndef GAMEPAD_EXPERIMENTAL_FEEDBACK
    if(writable)return GP_SNAPSHOT_UNSUPPORTED;
#endif
    if (!selected || !valid_event(selected->event) || (selected->bus != 3 && selected->bus != 5) ||
        !memchr(selected->sysfs, 0, sizeof(selected->sysfs)) ||
        !memchr(selected->name, 0, sizeof(selected->name)) ||
        !memchr(selected->unique, 0, sizeof(selected->unique)) ||
        !memchr(selected->physical, 0, sizeof(selected->physical))) return GP_SNAPSHOT_INVALID;
    if (!fresh_candidate(selected)) return GP_SNAPSHOT_GONE;
    r = calloc(1, sizeof(*r));
    if (!r) return GP_SNAPSHOT_IO;
    r->device = *selected;
    snprintf(path, sizeof(path), "/dev/input/%s", selected->event);
    r->fd = open(path, (writable?O_RDWR:O_RDONLY) | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (r->fd < 0) {
        result = errno == EACCES || errno == EPERM ? GP_SNAPSHOT_PERMISSION : GP_SNAPSHOT_GONE;
        goto failed;
    }
    result = resnapshot(r, &initial);
    if (result != GP_SNAPSHOT_OK) goto failed;
    /* Establish a fresh baseline rather than replaying pre-baseline events.
     * If the queue cannot be drained within the bound, fail closed. */
    for (batch = 0; batch < 8; ++batch)
        if ((n = read_events(r, ignored, 32)) <= 0) break;
    if (n != 0) { result = GP_SNAPSHOT_IO; goto failed; }
    result = resnapshot(r, &initial);
    if (result != GP_SNAPSHOT_OK) goto failed;
    if (!fresh_candidate(selected)) { result = GP_SNAPSHOT_GONE; goto failed; }
    if (!gp_event_stream_init(&r->stream, &initial)) { result = GP_SNAPSHOT_IO; goto failed; }
    *out = r;
    return GP_SNAPSHOT_OK;
failed:
    gp_linux_event_close(r);
    return result;
}

gp_snapshot_result gp_linux_event_open(const gp_device *selected,gp_linux_event_reader **out)
{ return event_open(selected,out,false); }

static bool same_inode(const struct stat *a,const struct stat *b)
{ return a->st_dev==b->st_dev&&a->st_ino==b->st_ino; }
static bool feedback_identity(gp_linux_event_reader *r,const struct stat *input_inode,const struct stat *node_inode)
{
    struct stat node,input,fd;
    char path[GP_SYSFS_SIZE+16];
    gp_snapshot state;
    snprintf(path,sizeof path,"/dev/input/%s",r->device.event);
    if(lstat(path,&node)||fstat(r->fd,&fd)||!S_ISCHR(node.st_mode)||
       !same_inode(&node,node_inode)||!same_inode(&fd,node_inode))return false;
    snprintf(path,sizeof path,"/sys%s",r->device.sysfs);
    if(lstat(path,&input)||!S_ISDIR(input.st_mode)||!same_inode(&input,input_inode))return false;
    return resnapshot(r,&state)==GP_SNAPSHOT_OK;
}
gp_snapshot_result gp_linux_feedback_inspect(void *context,const gp_device *device,gp_feedback_inspection *out)
{
    gp_linux_event_reader *r=NULL;
    gp_snapshot_result rc;
    struct stat input,node;
    char path[GP_SYSFS_SIZE+16];
    gp_feedback caps;
    gp_ds3_leds leds;
    unsigned features=0;
    (void)context;
    if(!out)return GP_SNAPSHOT_INVALID;
    memset(out,0,sizeof *out);
    rc=event_open(device,&r,false);if(rc!=GP_SNAPSHOT_OK)return rc;
    snprintf(path,sizeof path,"/sys%s",device->sysfs);
    if(lstat(path,&input)||!S_ISDIR(input.st_mode)||fstat(r->fd,&node)||!feedback_identity(r,&input,&node)){
        rc=GP_SNAPSHOT_GONE;goto done;
    }
    if(gp_linux_read_feedback(control,r,&caps)==GP_SNAPSHOT_OK&&caps.rumble==GP_RUMBLE_SUPPORTED&&caps.effects>0&&caps.effects<=FF_GAIN)
        features|=GP_FEATURE_RUMBLE;
    if(gp_read_ds3_leds("/sys",device,&leds)==GP_SNAPSHOT_OK&&leds.mapped)features|=GP_FEATURE_LEDS;
    if(!feedback_identity(r,&input,&node)||!fresh_candidate(device)){rc=GP_SNAPSHOT_GONE;goto done;}
    out->instance=(gp_feedback_instance){(uint64_t)input.st_dev,(uint64_t)input.st_ino,(uint64_t)node.st_dev,(uint64_t)node.st_ino};
    out->features=features;rc=GP_SNAPSHOT_OK;
done:
    gp_linux_event_close(r);return rc;
}
#ifdef GAMEPAD_EXPERIMENTAL_FEEDBACK
struct gp_linux_ff {
    gp_linux_event_reader *reader;
    gp_ff_owner owner;
    struct stat input_inode,node_inode;
};
static bool ff_check(void *context)
{
    gp_linux_ff *ff=context;
    return feedback_identity(ff->reader,&ff->input_inode,&ff->node_inode);
}
static int ff_control(void *context,unsigned long request,void *arg)
{ return control(((gp_linux_ff *)context)->reader,request,arg); }
static ssize_t ff_send(void *context,const void *data,size_t size)
{ return write(((gp_linux_ff *)context)->reader->fd,data,size); }
static int ff_erase(void *context,int id)
{ return ioctl(((gp_linux_ff *)context)->reader->fd,EVIOCRMFF,id); }
gp_snapshot_result gp_linux_ff_open(const gp_device *device,gp_linux_ff **out,gp_feedback *caps,gp_feedback_session_io *io)
{
    gp_linux_ff *ff;gp_snapshot_result result;
    char path[GP_SYSFS_SIZE+16];
    if(!out||!caps||!io)return GP_SNAPSHOT_INVALID;
    *out=NULL;*caps=(gp_feedback){GP_RUMBLE_UNKNOWN,-1};memset(io,0,sizeof *io);
    ff=calloc(1,sizeof *ff);if(!ff)return GP_SNAPSHOT_IO;
    result=event_open(device,&ff->reader,true);
    if(result!=GP_SNAPSHOT_OK)goto fail;
    snprintf(path,sizeof path,"/sys%s",device->sysfs);
    if(lstat(path,&ff->input_inode)||!S_ISDIR(ff->input_inode.st_mode)||fstat(ff->reader->fd,&ff->node_inode)){
        result=GP_SNAPSHOT_GONE;goto fail;
    }
    {gp_ff_io adapter={ff,ff_check,ff_control,ff_send,ff_erase};
     if(!gp_ff_owner_open(&ff->owner,&adapter,caps)){result=GP_SNAPSHOT_UNSUPPORTED;goto fail;}}
    *io=(gp_feedback_session_io){&ff->owner,gp_ff_owner_check,gp_ff_owner_start,gp_ff_owner_stop,NULL,NULL};
    *out=ff;return GP_SNAPSHOT_OK;
fail:
    gp_linux_ff_close(ff);return result;
}
void gp_linux_ff_close(gp_linux_ff *ff)
{
    if(ff){/* Closing the owned file releases its kernel effect allocations. */
        gp_linux_event_close(ff->reader);free(ff);}
}

struct gp_linux_leds {
    gp_linux_event_reader *reader;
    gp_led_owner owner;
    struct stat input_inode,node_inode,brightness_inode[4];
    int brightness[4];
    char paths[4][PATH_MAX];
};
static bool led_fd_valid(gp_linux_leds *leds,unsigned i)
{
    struct stat a,b;struct statfs fs;char resolved[PATH_MAX];
    return i<4&&leds->brightness[i]>=0&&!fstat(leds->brightness[i],&a)&&S_ISREG(a.st_mode)&&
        !fstatfs(leds->brightness[i],&fs)&&(unsigned long)fs.f_type==0x62656572UL&&
        !lstat(leds->paths[i],&b)&&S_ISREG(b.st_mode)&&
        realpath(leds->paths[i],resolved)&&!strcmp(leds->paths[i],resolved)&&
        same_inode(&a,&b)&&same_inode(&a,&leds->brightness_inode[i]);
}
static bool led_check(void *context)
{
    gp_linux_leds *leds=context;gp_ds3_leds mapping;unsigned i;
    if(!feedback_identity(leds->reader,&leds->input_inode,&leds->node_inode)||
       gp_read_ds3_leds("/sys",&leds->reader->device,&mapping)!=GP_SNAPSHOT_OK||!mapping.mapped)return false;
    for(i=0;i<4;i++)if(!led_fd_valid(leds,i))return false;
    return true;
}
static bool led_read(void *context,unsigned i,bool *value)
{
    gp_linux_leds *leds=context;char text[4];ssize_t n;
    if(!value||!led_fd_valid(leds,i)||lseek(leds->brightness[i],0,SEEK_SET)!=0)return false;
    n=read(leds->brightness[i],text,sizeof text);
    if(n!=2||text[1]!='\n'||(text[0]!='0'&&text[0]!='1'))return false;
    *value=text[0]=='1';return true;
}
static bool led_write(void *context,unsigned i,bool value)
{
    gp_linux_leds *leds=context;char text[2]={value?'1':'0','\n'};
    if(!led_check(leds)||!led_fd_valid(leds,i)||lseek(leds->brightness[i],0,SEEK_SET)!=0)return false;
    return write(leds->brightness[i],text,sizeof text)==(ssize_t)sizeof text;
}
gp_snapshot_result gp_linux_leds_open(const gp_device *device,gp_linux_leds **out,gp_feedback_session_io *io)
{
    gp_linux_leds *leds;gp_ds3_leds mapping;gp_snapshot_result result;
    char parent[GP_SYSFS_SIZE+16],*suffix,*base;unsigned i;
    if(!out||!io)return GP_SNAPSHOT_INVALID;
    *out=NULL;memset(io,0,sizeof *io);
    if(!device)return GP_SNAPSHOT_INVALID;
    leds=calloc(1,sizeof *leds);if(!leds)return GP_SNAPSHOT_IO;
    for(i=0;i<4;i++)leds->brightness[i]=-1;
    result=event_open(device,&leds->reader,false);if(result!=GP_SNAPSHOT_OK)goto fail;
    result=gp_read_ds3_leds("/sys",device,&mapping);if(result!=GP_SNAPSHOT_OK)goto fail;
    if(!mapping.mapped){result=GP_SNAPSHOT_UNSUPPORTED;goto fail;}
    snprintf(parent,sizeof parent,"/sys%s",device->sysfs);
    if(lstat(parent,&leds->input_inode)||!S_ISDIR(leds->input_inode.st_mode)||fstat(leds->reader->fd,&leds->node_inode)){
        result=GP_SNAPSHOT_GONE;goto fail;
    }
    suffix=strstr(parent,"/input/input");if(!suffix){result=GP_SNAPSHOT_UNSUPPORTED;goto fail;}*suffix=0;
    base=strrchr(parent,'/');if(!base){result=GP_SNAPSHOT_UNSUPPORTED;goto fail;}++base;
    for(i=0;i<4;i++){
        if(snprintf(leds->paths[i],sizeof leds->paths[i],"%s/leds/%s::sony%u/brightness",parent,base,i+1)>=(int)sizeof leds->paths[i]){
            result=GP_SNAPSHOT_INVALID;goto fail;
        }
        leds->brightness[i]=open(leds->paths[i],O_RDWR|O_CLOEXEC|O_NOFOLLOW);
        if(leds->brightness[i]<0){result=errno==EACCES||errno==EPERM?GP_SNAPSHOT_PERMISSION:GP_SNAPSHOT_GONE;goto fail;}
        if(fstat(leds->brightness[i],&leds->brightness_inode[i])||!led_fd_valid(leds,i)){result=GP_SNAPSHOT_GONE;goto fail;}
    }
    {gp_led_io adapter={leds,led_check,led_read,led_write};
     if(!gp_led_owner_open(&leds->owner,&adapter,15)){result=GP_SNAPSHOT_IO;goto fail;}}
    *io=(gp_feedback_session_io){&leds->owner,gp_led_owner_check,NULL,NULL,gp_led_owner_read,gp_led_owner_set};
    *out=leds;return GP_SNAPSHOT_OK;
fail:
    gp_linux_leds_close(leds);return result;
}
void gp_linux_leds_close(gp_linux_leds *leds)
{
    unsigned i;
    if(!leds)return;
    for(i=0;i<4;i++)if(leds->brightness[i]>=0)close(leds->brightness[i]);
    gp_linux_event_close(leds->reader);free(leds);
}
#endif

int gp_linux_event_fd(const gp_linux_event_reader *r)
{
    return r && r->stream.valid ? r->fd : -1;
}

gp_snapshot_result gp_linux_event_pump(gp_linux_event_reader *r, gp_frame_fn callback, void *context)
{
    if (!r || !r->stream.valid) return GP_SNAPSHOT_INVALID;
    if (!same_node(r)) {
        gp_event_stream_disconnect(&r->stream);
        return GP_SNAPSHOT_GONE;
    }
    return gp_event_pump(&r->stream, read_events, resnapshot, r, callback, context);
}

bool gp_linux_event_snapshot(const gp_linux_event_reader *r, gp_snapshot *out)
{
    return r && gp_event_stream_snapshot(&r->stream, out);
}

gp_snapshot_result gp_linux_feedback(const gp_device *device, gp_feedback *out)
{
    gp_linux_event_reader *r = NULL;
    gp_snapshot_result result;
    gp_feedback fresh = {GP_RUMBLE_UNKNOWN, -1};
    if (!out) return GP_SNAPSHOT_INVALID;
    *out = fresh;
    result = gp_linux_event_open(device, &r);
    if (result != GP_SNAPSHOT_OK) return result;
    if (!same_node(r)) result = GP_SNAPSHOT_GONE;
    else result = gp_linux_read_feedback(control, r, &fresh);
    if (!same_node(r) || !fresh_candidate(device)) result = GP_SNAPSHOT_GONE;
    gp_linux_event_close(r);
    if (result == GP_SNAPSHOT_OK) *out = fresh;
    return result;
}

void gp_linux_event_close(gp_linux_event_reader *r)
{
    if (r) {
        if (r->fd >= 0) close(r->fd);
        free(r);
    }
}
#else
gp_snapshot_result gp_linux_feedback_inspect(void *context,const gp_device *device,gp_feedback_inspection *out)
{
    (void)context;(void)device;if(out)memset(out,0,sizeof *out);return GP_SNAPSHOT_UNSUPPORTED;
}
gp_snapshot_result gp_linux_event_open(const gp_device *selected, gp_linux_event_reader **out)
{
    (void)selected;
    if (out) *out = NULL;
    return GP_SNAPSHOT_UNSUPPORTED;
}
int gp_linux_event_fd(const gp_linux_event_reader *r) { (void)r; return -1; }
gp_snapshot_result gp_linux_event_pump(gp_linux_event_reader *r, gp_frame_fn callback, void *context)
{
    (void)r; (void)callback; (void)context; return GP_SNAPSHOT_UNSUPPORTED;
}
bool gp_linux_event_snapshot(const gp_linux_event_reader *r, gp_snapshot *out)
{
    (void)r; (void)out; return false;
}
void gp_linux_event_close(gp_linux_event_reader *r) { (void)r; }
gp_snapshot_result gp_linux_feedback(const gp_device *device, gp_feedback *out)
{
    (void)device;
    if (!out) return GP_SNAPSHOT_INVALID;
    *out = (gp_feedback){GP_RUMBLE_UNKNOWN, -1};
    return GP_SNAPSHOT_UNSUPPORTED;
}
#endif

#if !defined(GAMEPAD_HAVE_EVDEV) || !defined(GAMEPAD_EXPERIMENTAL_FEEDBACK)
gp_snapshot_result gp_linux_ff_open(const gp_device *d,gp_linux_ff **out,gp_feedback *caps,gp_feedback_session_io *io)
{
    (void)d;if(out)*out=NULL;if(caps)*caps=(gp_feedback){GP_RUMBLE_UNKNOWN,-1};if(io)memset(io,0,sizeof *io);return GP_SNAPSHOT_UNSUPPORTED;
}
void gp_linux_ff_close(gp_linux_ff *ff){(void)ff;}
gp_snapshot_result gp_linux_leds_open(const gp_device *d,gp_linux_leds **out,gp_feedback_session_io *io)
{
    (void)d;if(out)*out=NULL;if(io)memset(io,0,sizeof *io);return GP_SNAPSHOT_UNSUPPORTED;
}
void gp_linux_leds_close(gp_linux_leds *leds){(void)leds;}
#endif
