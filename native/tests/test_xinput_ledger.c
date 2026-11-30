#define _XOPEN_SOURCE 700
#include "xinput_ledger.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <unistd.h>

int main(void)
{
    char path[]="/tmp/wgp-ledger-XXXXXX", key[32];
    int fd,other; unsigned i;
    assert(mkdtemp(path));
    fd=open(path,O_RDONLY|O_DIRECTORY);assert(fd>=0);
    assert(!gp_xinput_ledger_parent_safe(-1));
    assert(!gp_xinput_ledger_parent_safe(fd));
    assert(gp_xinput_ledger(fd,"a:1:2",false)==GP_LEDGER_CLEAR);
    assert(gp_xinput_ledger(fd,"../bad",true)==GP_LEDGER_ERROR);
    assert(gp_xinput_ledger(fd,"a:1:2",true)==GP_LEDGER_RESERVED);
    assert(gp_xinput_ledger(fd,"a:1:2",false)==GP_LEDGER_USED);
    close(fd);
    fd=open(path,O_RDONLY|O_DIRECTORY);assert(fd>=0);
    assert(gp_xinput_ledger(fd,"a:1:2",true)==GP_LEDGER_USED);
    other=open(path,O_RDONLY|O_DIRECTORY);assert(other>=0);
    assert(flock(other,LOCK_EX|LOCK_NB)==0);
    assert(gp_xinput_ledger(fd,"a:1:3",true)==GP_LEDGER_ERROR);
    close(other);
    assert(symlinkat("/dev/null",fd,"bad")==0);
    assert(gp_xinput_ledger(fd,"bad",true)==GP_LEDGER_ERROR);
    assert(unlinkat(fd,"bad",0)==0);
    for(i=1;i<GP_XINPUT_LEDGER_LIMIT;i++){
        snprintf(key,sizeof key,"b:%u",i);
        assert(gp_xinput_ledger(fd,key,true)==GP_LEDGER_RESERVED);
    }
    assert(gp_xinput_ledger(fd,"c:1",true)==GP_LEDGER_ERROR);
    assert(gp_xinput_ledger(fd,"a:1:2",false)==GP_LEDGER_USED);
    assert(fchmod(fd,0777)==0);
    assert(gp_xinput_ledger(fd,"a:1:2",false)==GP_LEDGER_ERROR);
    assert(fchmod(fd,0700)==0);
    for(i=1;i<GP_XINPUT_LEDGER_LIMIT;i++){
        snprintf(key,sizeof key,"b:%u",i);assert(unlinkat(fd,key,0)==0);
    }
    assert(unlinkat(fd,"a:1:2",0)==0);
    close(fd);assert(rmdir(path)==0);
    /* Exercise the real tmpfs predicate in a private disposable directory.
     * Do not change permissions of /dev/shm or /tmp themselves. */
    if(geteuid()==0&&access("/.dockerenv",F_OK)==0){
        char ram[]="/dev/shm/wgp-parent-XXXXXX";
        assert(mkdtemp(ram));
        fd=open(ram,O_RDONLY|O_DIRECTORY);assert(fd>=0);
        assert(!gp_xinput_ledger_parent_safe(fd));
        assert(fchmod(fd,01777)==0);
        assert(gp_xinput_ledger_parent_safe(fd));
        assert(fchmod(fd,0777)==0);
        assert(!gp_xinput_ledger_parent_safe(fd));
        close(fd);assert(rmdir(ram)==0);
    }
    puts("XInput attempt ledger: reservation, process reopen, lock, symlink, bound and permissions verified");
    return 0;
}
