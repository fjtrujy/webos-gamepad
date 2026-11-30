#define _XOPEN_SOURCE 700
#include "gamepad/xinput_init.h"
#include "gamepad/event_reader.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/usbdevice_fs.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

/* Deliberately separate executable, not installed or reachable from LS2.
 * One explicit invocation, no detached drivers or arbitrary USB requests. */
typedef struct {
    gp_device device;
    gp_linux_event_reader *reader;
    char usb[PATH_MAX], interface[PATH_MAX], node[128];
    unsigned bus, number;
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
    const char *name;
    if(!fresh(&s->device)||!number_file(s->usb,"busnum",&bus)||bus!=s->bus||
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

static bool select_event(selection *s,const char *event)
{
    gp_device *items=calloc(GP_MAX_DEVICES,sizeof *items); FILE *f;
    size_t count=0,i,matches=0; char path[PATH_MAX],*suffix,*slash; bool ok=false;
    if(!items)return false;
    f=fopen("/proc/bus/input/devices","r");
    if(f){
        if(gp_inventory_read(f,sizeof(unsigned long)*CHAR_BIT,items,GP_MAX_DEVICES,&count)==GP_OK)
            for(i=0;i<count;i++)if(!strcmp(items[i].event,event)){s->device=items[i];++matches;}
        fclose(f);
    }
    free(items);
    if(matches!=1||s->device.bus!=3||s->device.vendor!=0x045e||s->device.product!=0x028e||s->device.version!=0x0110)return false;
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
    ok=fingerprint(s);return ok;
}

int main(int argc,char **argv)
{
    selection s={.fd=-1}; gp_xinput_init_attempt attempt={0};
    gp_xinput_init_io io={&s,check,query}; gp_xinput_init_result result;
    uint8_t bytes[GP_XINPUT_DESCRIPTOR_LENGTH+1]; ssize_t n;
    bool confirmed; int status=1;
    if(argc==2&&!strcmp(argv[1],"--help")){
        puts("Usage: gamepad-xinput-diagnostic eventN [--initialize-once]\n"
             "Default: inspect matching USB fingerprint without activation.\n"
             "Explicit flag: one vendor IN query; may change live input mode. No automatic retry.");return 0;
    }
    if(argc<2||argc>3|| (argc==3&&strcmp(argv[2],"--initialize-once")))return 2;
    confirmed=argc==3;
    if(!select_event(&s,argv[1])){puts("Unsupported or changed controller; no request");goto done;}
    if(gp_linux_event_open(&s.device,&s.reader)!=GP_SNAPSHOT_OK){puts("Input reader unavailable; no request");goto done;}
    if(!confirmed){puts("Fingerprint matches; no request sent. Physical input must be tested separately.");status=0;goto done;}
    s.fd=open(s.node,O_RDWR|O_CLOEXEC|O_NOFOLLOW);
    if(s.fd<0){puts("USB node unavailable; no request");goto done;}
    /* USB descriptor read from the exact FD, not only a sysfs pathname. */
    n=read(s.fd,bytes,sizeof bytes);
    if(n!=GP_XINPUT_DESCRIPTOR_LENGTH||!gp_xinput_clone_fingerprint(&s.device,"Sony","Controller","xpad",bytes,(size_t)n)){
        puts("USB FD descriptor changed; no request");goto done;
    }
    result=gp_xinput_initialize(&io,&attempt,true);
    printf("result=%d attempted=%d; physical input not verified\n",(int)result,attempt.attempted);
    status=result==GP_XINPUT_INIT_OK?0:1;
done:
    if(s.fd>=0)close(s.fd);
    gp_linux_event_close(s.reader);
    return status;
}
