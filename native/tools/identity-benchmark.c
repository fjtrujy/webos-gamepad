#define _XOPEN_SOURCE 700
#include "linux_identity.h"
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysmacros.h>
#include <time.h>
#include <unistd.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
/* Model the old and new identity-check syscall sequences on a private
 * regular-filesystem fixture and /dev/null opened read-only. This is
 * not a sysfs or evdev benchmark. No privileged operations. */
int main(void)
{
    char root[]="/tmp/wgp-identity-bench-XXXXXX";
    char input[PATH_MAX],link[PATH_MAX],dev[PATH_MAX],resolved[PATH_MAX],extra;
    const char *node="/dev/null";
    int fd,mode;unsigned n,rounds=100000,maj,min;
    gp_linux_identity pinned;
    FILE *f;
    struct stat i,c,d,r;
    clock_t start,end;
    CHECK(mkdtemp(root));CHECK(snprintf(input,sizeof input,"%s/input",root)<(int)sizeof input);
    CHECK(snprintf(link,sizeof link,"%s/device",root)<(int)sizeof link);
    CHECK(snprintf(dev,sizeof dev,"%s/dev",root)<(int)sizeof dev);
    CHECK(mkdir(input,0700)==0&&symlink(input,link)==0);
    fd=open(node,O_RDONLY);CHECK(fd>=0&&!fstat(fd,&pinned.node)&&!lstat(input,&pinned.input));
    f=fopen(dev,"w");CHECK(f&&fprintf(f,"%u:%u\n",major(pinned.node.st_rdev),minor(pinned.node.st_rdev))>0&&!fclose(f));
    for(mode=0;mode<2;mode++){
        start=clock();CHECK(start!=(clock_t)-1);
        for(n=0;n<rounds;n++){
            if(!mode){
                CHECK(!fstat(fd,&r)&&S_ISCHR(r.st_mode)&&realpath(link,resolved)&&!strcmp(resolved,input));
                f=fopen(dev,"r");CHECK(f);CHECK(fscanf(f,"%u:%u %c",&maj,&min,&extra)==2&&!fclose(f));
                CHECK(maj==major(r.st_rdev)&&min==minor(r.st_rdev));
            }else{
                CHECK(!fstat(fd,&r)&&!lstat(node,&d)&&!lstat(input,&i)&&!stat(link,&c));
                CHECK(gp_linux_identity_stats(&pinned,&i,&c,&d,&r));
            }
        }
        end=clock();CHECK(end>start);
        printf("%s: %u checks, %.3f CPU us/check\n",mode?"pinned":"old",rounds,(double)(end-start)*1e6/CLOCKS_PER_SEC/rounds);
    }
    CHECK(close(fd)==0&&unlink(dev)==0&&unlink(link)==0&&rmdir(input)==0&&rmdir(root)==0);
    return 0;
}
