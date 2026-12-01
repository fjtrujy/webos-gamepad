#define _XOPEN_SOURCE 700
#include "linux_identity.h"
#ifdef GAMEPAD_HAVE_EVDEV
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysmacros.h>
#include <unistd.h>

static bool same(const struct stat *a,const struct stat *b)
{return a->st_dev==b->st_dev&&a->st_ino==b->st_ino;}
bool gp_linux_identity_stats(const gp_linux_identity *id,const struct stat *input,
    const struct stat *class_input,const struct stat *node,const struct stat *fd)
{
    return id&&input&&class_input&&node&&fd&&
        S_ISDIR(id->input.st_mode)&&S_ISDIR(input->st_mode)&&S_ISDIR(class_input->st_mode)&&
        S_ISCHR(id->node.st_mode)&&S_ISCHR(node->st_mode)&&S_ISCHR(fd->st_mode)&&
        same(&id->input,input)&&same(input,class_input)&&same(&id->node,node)&&same(node,fd)&&
        id->node.st_rdev==node->st_rdev&&node->st_rdev==fd->st_rdev;
}
static bool paths(const gp_device *d,char node[128],char input[GP_SYSFS_SIZE+5],char class_input[128])
{
    const char *p;
    if(!d||!memchr(d->event,0,sizeof d->event)||strncmp(d->event,"event",5)||!d->event[5]||
       !memchr(d->sysfs,0,sizeof d->sysfs)||strncmp(d->sysfs,"/devices/",9)||
       strstr(d->sysfs,"/../")||strstr(d->sysfs,"/./")||strstr(d->sysfs,"//"))return false;
    for(p=d->event+5;*p;p++)if(*p<'0'||*p>'9')return false;
    return snprintf(node,128,"/dev/input/%s",d->event)<128&&
        snprintf(input,GP_SYSFS_SIZE+5,"/sys%s",d->sysfs)<GP_SYSFS_SIZE+5&&
        snprintf(class_input,128,"/sys/class/input/%s/device",d->event)<128;
}
bool gp_linux_fresh_candidate(const gp_device *d)
{
    gp_device *devices;FILE *f;size_t count=0;bool ok=false;
    if(!d)return false;
    devices=calloc(GP_MAX_DEVICES,sizeof *devices);if(!devices)return false;
    f=fopen("/proc/bus/input/devices","r");
    if(f){
        if(gp_inventory_read(f,sizeof(unsigned long)*CHAR_BIT,devices,GP_MAX_DEVICES,&count)==GP_OK)
            ok=gp_inventory_unique_match(d,devices,count,NULL);
        fclose(f);
    }
    free(devices);return ok;
}
bool gp_linux_identity_current(const gp_device *d,int fd,const gp_linux_identity *id)
{
    char node[128],input[GP_SYSFS_SIZE+5],class_input[128];
    struct stat n,i,c,f;
    return fd>=0&&id&&paths(d,node,input,class_input)&&
        !fstat(fd,&f)&&!lstat(node,&n)&&!lstat(input,&i)&&!stat(class_input,&c)&&
        gp_linux_identity_stats(id,&i,&c,&n,&f);
}
bool gp_linux_identity_pin(const gp_device *d,int fd,gp_linux_identity *out)
{
    char node[128],input[GP_SYSFS_SIZE+5],class_input[128],resolved[PATH_MAX],dev[128],extra;
    gp_linux_identity id;
    FILE *f;unsigned maj,min;int fields;
    if(!out)return false;
    memset(out,0,sizeof *out);
    if(fd<0||!paths(d,node,input,class_input)||!realpath(class_input,resolved)||strcmp(input,resolved)||
       lstat(input,&id.input)||!S_ISDIR(id.input.st_mode)||fstat(fd,&id.node)||!S_ISCHR(id.node.st_mode))return false;
    snprintf(dev,sizeof dev,"/sys/class/input/%s/dev",d->event);
    f=fopen(dev,"r");if(!f)return false;
    fields=fscanf(f,"%u:%u %c",&maj,&min,&extra);fclose(f);
    if(fields!=2||maj!=major(id.node.st_rdev)||min!=minor(id.node.st_rdev)||
       !gp_linux_identity_current(d,fd,&id))return false;
    *out=id;return true;
}
#endif
