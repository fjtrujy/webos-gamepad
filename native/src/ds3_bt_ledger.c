#define _XOPEN_SOURCE 700
#include "ds3_bt_ledger.h"

#ifdef GAMEPAD_HAVE_EVDEV
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

static const char directory[]="wgp-ds3-bt-attempt-v1";
static const char marker[]="model-binding-consumed";

static bool safe_parent(int fd)
{
    struct stat s;struct statfs fs;
    return geteuid()==0&&fd>=0&&!fstat(fd,&s)&&S_ISDIR(s.st_mode)&&s.st_uid==0&&
        (s.st_mode&S_ISVTX)&&!fstatfs(fd,&fs)&&(unsigned long)fs.f_type==0x01021994UL;
}

bool gp_ds3_bt_reserve_at(int parent)
{
    int fd=-1,entry=-1;struct stat opened,current;bool success=false;
    if(!safe_parent(parent))return false;
    if(mkdirat(parent,directory,0700)&&errno!=EEXIST)return false;
    fd=openat(parent,directory,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)goto done;
    if(fstat(fd,&opened)||!S_ISDIR(opened.st_mode)||opened.st_uid!=0||
       (opened.st_mode&07777)!=0700||!safe_parent(parent)||
       fstatat(parent,directory,&current,AT_SYMLINK_NOFOLLOW)||
       opened.st_dev!=current.st_dev||opened.st_ino!=current.st_ino||
       opened.st_uid!=current.st_uid||opened.st_mode!=current.st_mode)goto done;
    /* O_EXCL is the sole reservation authority. Existing markers of any
     * type, including malformed ones, deny attempts. Never truncate them. */
    entry=openat(fd,marker,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(entry<0)goto done;
    if(fchmod(entry,0600))goto done;
    success=true;
done:
    if(entry>=0&&close(entry))success=false;
    if(fd>=0)close(fd);
    return success;
}

bool gp_linux_ds3_bt_reserve_attempt(void)
{
    int parent=open("/tmp",O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    bool result=gp_ds3_bt_reserve_at(parent);
    if(parent>=0)close(parent);
    return result;
}
#else
bool gp_ds3_bt_reserve_at(int parent){(void)parent;return false;}
bool gp_linux_ds3_bt_reserve_attempt(void){return false;}
#endif
