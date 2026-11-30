#define _XOPEN_SOURCE 700
#include "xinput_ledger.h"
#include "gamepad/xinput_session.h"
#if defined(GAMEPAD_HAVE_EVDEV) && defined(GAMEPAD_HAVE_USBDEVFS)
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

static bool valid_key(const char *key)
{
    size_t i;
    if(!key)return false;
    for(i=0;i<GP_XINPUT_INSTANCE_SIZE;i++){
        unsigned char c=(unsigned char)key[i];
        if(!c)return i>0;
        if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||c=='-'||c==':'))return false;
    }
    return false;
}

bool gp_xinput_ledger_parent_safe(int directory)
{
    struct stat st;struct statfs fs;
    return directory>=0&&!fstat(directory,&st)&&S_ISDIR(st.st_mode)&&st.st_uid==0&&
        (st.st_mode&S_ISVTX)&&!fstatfs(directory,&fs)&&(unsigned long)fs.f_type==0x01021994UL;
}

gp_ledger_result gp_xinput_ledger(int directory,const char *instance,bool reserve)
{
    struct stat st;
    gp_ledger_result result=GP_LEDGER_ERROR;
    int fd=-1,scan=-1;
    DIR *dir=NULL;
    struct dirent *entry;
    unsigned count=0;
    if(!valid_key(instance)||fstat(directory,&st)||!S_ISDIR(st.st_mode)||
       st.st_uid!=geteuid()||(st.st_mode&07777)!=0700)return GP_LEDGER_ERROR;
    if(flock(directory,LOCK_EX|LOCK_NB))return GP_LEDGER_ERROR;
    if(fstatat(directory,instance,&st,AT_SYMLINK_NOFOLLOW)==0){
        if(S_ISREG(st.st_mode)&&st.st_uid==geteuid()&&st.st_nlink==1&&
           (st.st_mode&07777)==0600&&st.st_size==0)result=GP_LEDGER_USED;
        goto done;
    }
    if(errno!=ENOENT)goto done;
    if(!reserve){result=GP_LEDGER_CLEAR;goto done;}
    scan=openat(directory,".",O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(scan<0)goto done;
    dir=fdopendir(scan);
    if(!dir){close(scan);goto done;}
    errno=0;
    while((entry=readdir(dir))!=NULL){
        if(!strcmp(entry->d_name,".")||!strcmp(entry->d_name,".."))continue;
        if(++count>=GP_XINPUT_LEDGER_LIMIT)goto done;
    }
    if(errno)goto done;
    fd=openat(directory,instance,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0)goto done;
    /* Empty marker is enough. Never unlink it on subsequent I/O failure. */
    if(fchmod(fd,0600)==0)result=GP_LEDGER_RESERVED;
done:
    if(fd>=0)close(fd);
    if(dir)closedir(dir);
    (void)flock(directory,LOCK_UN);
    return result;
}
#else
bool gp_xinput_ledger_parent_safe(int directory){(void)directory;return false;}
gp_ledger_result gp_xinput_ledger(int directory,const char *instance,bool reserve)
{
    (void)directory;(void)instance;(void)reserve;return GP_LEDGER_ERROR;
}
#endif
