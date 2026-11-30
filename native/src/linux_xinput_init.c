#define _XOPEN_SOURCE 700
#include "gamepad/xinput_init.h"
#include "gamepad/event_reader.h"
#include "gamepad/xinput_session.h"
#include <inttypes.h>
#include "xinput_ledger.h"
#include <sys/types.h>

#if defined(GAMEPAD_HAVE_EVDEV) && defined(GAMEPAD_HAVE_USBDEVFS)
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/usbdevice_fs.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <sys/sysmacros.h>
#include <unistd.h>

typedef struct {
    gp_device device;
    gp_linux_event_reader *reader;
    char usb[PATH_MAX], interface[PATH_MAX], node[128];
    unsigned bus, number;
    char instance[GP_XINPUT_INSTANCE_SIZE];
    ino_t usb_inode;
    dev_t usb_device;
    int fd;
} selection;

static bool path_join(char *out,size_t cap,const char *parent,const char *leaf)
{
    int n=snprintf(out,cap,"%s/%s",parent,leaf);
    return n>=0 && (size_t)n<cap;
}

static bool text_file(const char *parent,const char *leaf,char *out,size_t cap)
{
    char path[PATH_MAX]; FILE *f; size_t n; bool ok;
    if(!path_join(path,sizeof path,parent,leaf) || cap<2)return false;
    f=fopen(path,"r"); if(!f)return false;
    n=fread(out,1,cap-1,f); ok=!ferror(f)&&feof(f); fclose(f);
    if(!ok||!n||memchr(out,0,n))return false;
    if(out[n-1]=='\n')--n;
    out[n]=0; return n>0;
}

static bool number_file(const char *parent,const char *leaf,unsigned *out)
{
    char value[16],*p; unsigned n=0;
    if(!text_file(parent,leaf,value,sizeof value))return false;
    for(p=value;*p;p++){
        if(*p<'0'||*p>'9'||n>127)return false;
        n=n*10u+(unsigned)(*p-'0');
    }
    if(n==0||n>127)return false;
    *out=n;return true;
}

static bool read_descriptor(const char *parent,uint8_t *out,size_t capacity)
{
    char path[PATH_MAX]; FILE *f; size_t n; bool ok;
    if(!path_join(path,sizeof path,parent,"descriptors"))return false;
    f=fopen(path,"rb");if(!f)return false;
    n=fread(out,1,capacity,f);ok=!ferror(f)&&feof(f);fclose(f);
    return ok&&n==GP_XINPUT_DESCRIPTOR_LENGTH;
}

static bool fresh(const gp_device *wanted)
{
    gp_device *items=calloc(GP_MAX_DEVICES,sizeof *items); FILE *f;
    size_t count=0,i,matches=0;
    if(!items)return false;
    f=fopen("/proc/bus/input/devices","r");
    if(f){
        if(gp_inventory_read(f,sizeof(unsigned long)*CHAR_BIT,items,GP_MAX_DEVICES,&count)==GP_OK)
            for(i=0;i<count;i++)if(gp_device_matches(wanted,&items[i]))++matches;
        fclose(f);
    }
    free(items); return matches==1;
}

static bool fingerprint(selection *s)
{
    char path[PATH_MAX],driver[PATH_MAX],maker[128],product[128];
    uint8_t bytes[GP_XINPUT_DESCRIPTOR_LENGTH+1]; unsigned bus,number;
    struct stat st;
    const char *name;
    if(stat(s->usb,&st)||!S_ISDIR(st.st_mode)||st.st_ino!=s->usb_inode||st.st_dev!=s->usb_device||
       !fresh(&s->device)||!number_file(s->usb,"busnum",&bus)||bus!=s->bus||
       !number_file(s->usb,"devnum",&number)||number!=s->number||
       !path_join(path,sizeof path,s->interface,"driver")||!realpath(path,driver)||
       !text_file(s->usb,"manufacturer",maker,sizeof maker)||!text_file(s->usb,"product",product,sizeof product)||
       !read_descriptor(s->usb,bytes,sizeof bytes))return false;
    name=strrchr(driver,'/');
    return name && gp_xinput_clone_fingerprint(&s->device,maker,product,name+1,bytes,GP_XINPUT_DESCRIPTOR_LENGTH);
}

static bool check(void *ctx)
{
    selection *s=ctx; struct stat opened,current;
    return s->fd>=0 && fstat(s->fd,&opened)==0 && S_ISCHR(opened.st_mode) &&
        lstat(s->node,&current)==0 && S_ISCHR(current.st_mode) &&
        opened.st_rdev==current.st_rdev && opened.st_ino==current.st_ino && opened.st_dev==current.st_dev &&
        major(opened.st_rdev)==189 && minor(opened.st_rdev)==(s->bus-1)*128+s->number-1 &&
        gp_linux_event_pump(s->reader,NULL,NULL)==GP_SNAPSHOT_OK && fingerprint(s);
}

static int query(void *ctx,uint8_t data[GP_XINPUT_INIT_LENGTH])
{
    selection *s=ctx;
    struct usbdevfs_ctrltransfer transfer={.bRequestType=0xc1,.bRequest=1,.wValue=0x0100,
        .wIndex=0,.wLength=GP_XINPUT_INIT_LENGTH,.timeout=2000,.data=data};
    return ioctl(s->fd,USBDEVFS_CONTROL,&transfer);
}

static bool select_device(selection *s,const gp_device *wanted)
{
    char path[PATH_MAX],*suffix,*slash,boot[64];
    struct stat st; size_t i;
    int length;
    if(!wanted||!memchr(wanted->sysfs,0,sizeof wanted->sysfs)||
       strncmp(wanted->sysfs,"/devices/",9)||!fresh(wanted)||
       wanted->bus!=3||wanted->vendor!=0x045e||wanted->product!=0x028e||wanted->version!=0x0110)return false;
    s->device=*wanted;
    if(snprintf(path,sizeof path,"/sys%s",s->device.sysfs)>=(int)sizeof path||!realpath(path,s->interface)||strcmp(path,s->interface))return false;
    suffix=strstr(s->interface,"/input/input");
    if(!suffix||!suffix[12])return false;
    for(slash=suffix+12;*slash;slash++)if(*slash<'0'||*slash>'9')return false;
    *suffix=0;
    slash=strrchr(s->interface,'/');
    if(!slash||!strstr(slash,":1.0")||strcmp(strstr(slash,":1.0"),":1.0"))return false;
    memcpy(s->usb,s->interface,(size_t)(slash-s->interface));s->usb[slash-s->interface]=0;
    if(!number_file(s->usb,"busnum",&s->bus)||!number_file(s->usb,"devnum",&s->number))return false;
    if(snprintf(s->node,sizeof s->node,"/dev/bus/usb/%03u/%03u",s->bus,s->number)>=(int)sizeof s->node)return false;
    if(!stat(s->usb,&st)&&S_ISDIR(st.st_mode)){s->usb_inode=st.st_ino;s->usb_device=st.st_dev;}else return false;
    if(!text_file("/proc/sys/kernel/random","boot_id",boot,sizeof boot)||strlen(boot)!=36)return false;
    for(i=0;i<36;i++){
        if(i==8||i==13||i==18||i==23){if(boot[i]!='-')return false;}
        else if(!((boot[i]>='0'&&boot[i]<='9')||(boot[i]>='a'&&boot[i]<='f')))return false;
    }
    length=snprintf(s->instance,sizeof s->instance,"%s:%u:%u:%" PRIuMAX ":%" PRIuMAX,
        boot,s->bus,s->number,(uintmax_t)s->usb_device,(uintmax_t)s->usb_inode);
    return length>0&&(size_t)length<sizeof s->instance&&fingerprint(s);
}

/* Root recovery uses a single canonical ledger in /tmp, observed sticky
 * on the latest TV boot. Unprivileged legacy callers keep /dev/shm.
 * Both must be checked at runtime, never fall back to another parent.
 * A legacy root ledger is a migration blocker rather than a second
 * opportunity to transfer on the same connection. */
static gp_ledger_result ledger(selection *s,bool reserve)
{
    int parent=-1,dir=-1;
    struct stat st;
    char name[96];
    gp_ledger_result result=GP_LEDGER_ERROR;
    if(geteuid()==0&&(lstat("/dev/shm/com.fjtrujy.webosgamepad-xinput-0",&st)==0||errno!=ENOENT))goto done;
    parent=open(geteuid()==0?"/tmp":"/dev/shm",O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(!gp_xinput_ledger_parent_safe(parent))goto done;
    if(snprintf(name,sizeof name,"com.fjtrujy.webosgamepad-xinput-%" PRIuMAX,(uintmax_t)geteuid())>=(int)sizeof name)goto done;
    dir=openat(parent,name,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(dir<0&&errno==ENOENT){
        if(!reserve){result=GP_LEDGER_CLEAR;goto done;}
        if(mkdirat(parent,name,0700)&&errno!=EEXIST)goto done;
        dir=openat(parent,name,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    }
    if(dir>=0)result=gp_xinput_ledger(dir,s->instance,reserve);
done:
    if(dir>=0)close(dir);
    if(parent>=0)close(parent);
    return result;
}

static gp_snapshot_result open_selection(selection *s,const gp_device *device)
{
    gp_snapshot_result result;
    uint8_t bytes[GP_XINPUT_DESCRIPTOR_LENGTH+1]; ssize_t n;
    if(!select_device(s,device))return GP_SNAPSHOT_UNSUPPORTED;
    result=gp_linux_event_open(&s->device,&s->reader);
    if(result!=GP_SNAPSHOT_OK)return result;
    s->fd=open(s->node,O_RDWR|O_CLOEXEC|O_NOFOLLOW);
    if(s->fd<0)return errno==EACCES||errno==EPERM?GP_SNAPSHOT_PERMISSION:GP_SNAPSHOT_GONE;
    n=read(s->fd,bytes,sizeof bytes);
    if(n!=GP_XINPUT_DESCRIPTOR_LENGTH||!gp_xinput_clone_fingerprint(&s->device,"Sony","Controller","xpad",bytes,(size_t)n)||!check(s))
        return GP_SNAPSHOT_GONE;
    return GP_SNAPSHOT_OK;
}

static void close_selection(selection *s)
{
    if(s->fd>=0)close(s->fd);
    gp_linux_event_close(s->reader);
}

gp_snapshot_result gp_linux_xinput_inspect(const gp_device *device,gp_xinput_session_info *info)
{
    selection s={.fd=-1}; gp_snapshot_result result; gp_ledger_result state;
    if(!info)return GP_SNAPSHOT_INVALID;
    memset(info,0,sizeof *info);
    result=open_selection(&s,device);
    if(result==GP_SNAPSHOT_OK){
        state=ledger(&s,false);
        if(state==GP_LEDGER_CLEAR||state==GP_LEDGER_USED){
            strcpy(info->instance,s.instance);info->attempted=state==GP_LEDGER_USED;
        }else result=GP_SNAPSHOT_IO;
    }
    close_selection(&s);return result;
}

gp_snapshot_result gp_linux_xinput_activate(const gp_device *device,const char *instance,gp_xinput_init_result *out)
{
    selection s={.fd=-1};gp_snapshot_result result;gp_ledger_result reserved;
    gp_xinput_init_attempt attempt={0};gp_xinput_init_io io={&s,check,query};
    if(!out||!instance)return GP_SNAPSHOT_INVALID;
    *out=GP_XINPUT_INIT_UNCERTAIN;
    result=open_selection(&s,device);
    if(result!=GP_SNAPSHOT_OK)goto done;
    if(strcmp(instance,s.instance)){result=GP_SNAPSHOT_GONE;goto done;}
    if(!check(&s)){result=GP_SNAPSHOT_GONE;goto done;}
    reserved=ledger(&s,true);
    if(reserved==GP_LEDGER_USED){*out=GP_XINPUT_INIT_ALREADY_ATTEMPTED;goto done;}
    if(reserved!=GP_LEDGER_RESERVED){result=GP_SNAPSHOT_IO;goto done;}
    *out=gp_xinput_initialize(&io,&attempt,true);
done:
    close_selection(&s);return result;
}
#else
gp_snapshot_result gp_linux_xinput_inspect(const gp_device *device,gp_xinput_session_info *info)
{
    (void)device;(void)info;return GP_SNAPSHOT_UNSUPPORTED;
}
gp_snapshot_result gp_linux_xinput_activate(const gp_device *device,const char *instance,gp_xinput_init_result *out)
{
    (void)device;(void)instance;(void)out;return GP_SNAPSHOT_UNSUPPORTED;
}
#endif
