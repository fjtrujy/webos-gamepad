#define _XOPEN_SOURCE 700
#include "ds3_bt_recovery.h"
#include <string.h>

#ifdef GAMEPAD_HAVE_EVDEV
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

static bool driver_at(int fd,gp_ds3_bt_driver *driver)
{
    char link[PATH_MAX];const char *base;
    struct stat target;
    ssize_t n=readlinkat(fd,"driver",link,sizeof link-1);
    if(n<0){if(errno!=ENOENT)return false;*driver=GP_DS3_BT_UNBOUND;return true;}
    if(n==0||n>=(ssize_t)sizeof link-1||fstatat(fd,"driver",&target,0)||!S_ISDIR(target.st_mode))return false;
    link[n]=0;base=strrchr(link,'/');base=base?base+1:link;
    if(!strcmp(base,"hid-generic"))*driver=GP_DS3_BT_GENERIC;
    else if(!strcmp(base,"sony")||!strcmp(base,"hid-sony"))*driver=GP_DS3_BT_SONY;
    else *driver=GP_DS3_BT_OTHER;
    return true;
}

static bool read_candidate(int root,const char *sysfs,const char *name,gp_ds3_bt_candidate *out)
{
    int fd=-1,meta=-1;FILE *file=NULL;struct stat before,after;
    gp_ds3_bt_driver driver,final_driver;bool ok=false;
    char path[PATH_MAX],expected[PATH_MAX],resolved[PATH_MAX];
    /* The only supported target is the observed retail MTK UHID subtree.
     * No supplied paths, no USB device, no generic driver writes. */
    if(snprintf(path,sizeof path,"%s/bus/hid/devices/%s",sysfs,name)>=(int)sizeof path||
       snprintf(expected,sizeof expected,"%s/devices/virtual/misc/uhid/%s",sysfs,name)>=(int)sizeof expected||
       !realpath(path,resolved)||strcmp(expected,resolved))return false;
    fd=openat(root,name,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if(fd<0||fstat(fd,&before)||!S_ISDIR(before.st_mode)||!driver_at(fd,&driver))goto done;
    meta=openat(fd,"uevent",O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(meta<0)goto done;
    file=fdopen(meta,"r");if(!file)goto done;meta=-1;
    if(!gp_ds3_bt_parse(file,name,driver,(uint64_t)before.st_dev,(uint64_t)before.st_ino,out))goto done;
    if(!driver_at(fd,&final_driver)||driver!=final_driver||fstatat(root,name,&after,0)||
       before.st_dev!=after.st_dev||before.st_ino!=after.st_ino||
       !realpath(path,resolved)||strcmp(expected,resolved))goto done;
    ok=true;
done:
    if(file)fclose(file);
    if(meta>=0)close(meta);
    if(fd>=0)close(fd);
    return ok;
}

gp_result gp_linux_ds3_bt_scan_at(const char *sysfs,gp_ds3_bt_candidate *out,size_t capacity,size_t *count)
{
    DIR *dir;struct dirent *entry;size_t n=0,visited=0;gp_result result=GP_OK;
    char canonical[PATH_MAX],path[PATH_MAX];
    if(!count)return GP_INVALID_ARGUMENT;
    *count=0;
    if(!out||!capacity||capacity>GP_DS3_BT_MAX||!sysfs)return GP_INVALID_ARGUMENT;
    memset(out,0,capacity*sizeof *out);
    if(!realpath(sysfs,canonical)||snprintf(path,sizeof path,"%s/bus/hid/devices",canonical)>=(int)sizeof path)return GP_IO_ERROR;
    dir=opendir(path);if(!dir)return GP_IO_ERROR;
    for(;;){
        errno=0;entry=readdir(dir);
        if(!entry){if(errno)result=GP_IO_ERROR;break;}
        if(++visited>256){result=GP_CAPACITY_EXCEEDED;break;}
        if(strncmp(entry->d_name,"0005:054C:0268.",15))continue;
        /* Any matching but unsupported/malformed instance invalidates the
         * whole scan, rather than hiding a device affected by new_id. */
        if(!gp_ds3_bt_instance(entry->d_name)){result=GP_IO_ERROR;break;}
        if(n==capacity){result=GP_CAPACITY_EXCEEDED;break;}
        if(!read_candidate(dirfd(dir),canonical,entry->d_name,&out[n])){result=GP_IO_ERROR;break;}
        ++n;
    }
    closedir(dir);
    if(result!=GP_OK){memset(out,0,capacity*sizeof *out);return result;}
    *count=n;return GP_OK;
}

static bool bind_at(const char *sysfs,const gp_ds3_bt_candidate *selected,bool live)
{
    static const char request[]="0005 054c 0268\n";
    gp_ds3_bt_candidate candidates[GP_DS3_BT_MAX];size_t n=0;
    char canonical[PATH_MAX],path[PATH_MAX],resolved[PATH_MAX];
    int dir=-1,fd=-1;struct stat st;struct statfs fs;bool ok=false;
    if(!sysfs||!selected||selected->driver!=GP_DS3_BT_UNBOUND||
       (live&&geteuid()!=0)||!realpath(sysfs,canonical)||
       snprintf(path,sizeof path,"%s/bus/hid/drivers/hid-generic",canonical)>=(int)sizeof path||
       !realpath(path,resolved)||strcmp(path,resolved))return false;
    dir=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(dir<0)goto done;
    fd=openat(dir,"new_id",O_WRONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0||fstat(fd,&st)||!S_ISREG(st.st_mode)||(st.st_mode&0022)||
       (live&&(st.st_uid!=0||fstatfs(fd,&fs)||(unsigned long)fs.f_type!=0x62656572UL)))goto done;
    /* Revalidate after opening the fixed attribute. The kernel API is
     * model-wide; a concurrent device can still arrive after this scan.
     * Never attempt unbind, arbitrary IDs, a retry or a compensating write. */
    if(gp_linux_ds3_bt_scan_at(canonical,candidates,GP_DS3_BT_MAX,&n)!=GP_OK||n!=1||
       candidates[0].driver!=GP_DS3_BT_UNBOUND||!gp_ds3_bt_same(selected,candidates))goto done;
    ok=write(fd,request,sizeof request-1)==(ssize_t)(sizeof request-1);
done:
    if(fd>=0&&close(fd))ok=false;
    if(dir>=0)close(dir);
    return ok;
}
bool gp_linux_ds3_bt_bind_at(const char *sysfs,const gp_ds3_bt_candidate *selected)
{return bind_at(sysfs,selected,false);}
bool gp_linux_ds3_bt_bind_generic(const gp_ds3_bt_candidate *selected)
{return bind_at("/sys",selected,true);}
#else
gp_result gp_linux_ds3_bt_scan_at(const char *sysfs,gp_ds3_bt_candidate *out,size_t capacity,size_t *count)
{
    (void)sysfs;
    if(!count)return GP_INVALID_ARGUMENT;
    *count=0;
    if(!out||!capacity||capacity>GP_DS3_BT_MAX)return GP_INVALID_ARGUMENT;
    memset(out,0,capacity*sizeof *out);
    return GP_IO_ERROR;
}
bool gp_linux_ds3_bt_bind_at(const char *sysfs,const gp_ds3_bt_candidate *selected)
{(void)sysfs;(void)selected;return false;}
bool gp_linux_ds3_bt_bind_generic(const gp_ds3_bt_candidate *selected)
{(void)selected;return false;}
#endif

gp_result gp_linux_ds3_bt_scan(gp_ds3_bt_candidate *out,size_t capacity,size_t *count)
{return gp_linux_ds3_bt_scan_at("/sys",out,capacity,count);}
