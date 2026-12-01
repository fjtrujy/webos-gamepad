#define _DEFAULT_SOURCE
#include "linux_identity.h"
#include <stdlib.h>
#include <sys/sysmacros.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    gp_linux_identity pinned={0};
    struct stat input,alias,node,fd;
    pinned.input.st_mode=S_IFDIR|0755;pinned.input.st_dev=1;pinned.input.st_ino=100;
    pinned.node.st_mode=S_IFCHR|0660;pinned.node.st_dev=2;pinned.node.st_ino=200;pinned.node.st_rdev=makedev(13,70);
    input=alias=pinned.input;node=fd=pinned.node;
    CHECK(gp_linux_identity_stats(&pinned,&input,&alias,&node,&fd));
    alias.st_ino++;CHECK(!gp_linux_identity_stats(&pinned,&input,&alias,&node,&fd));
    alias=input;input.st_ino++;alias=input;CHECK(!gp_linux_identity_stats(&pinned,&input,&alias,&node,&fd));
    input=alias=pinned.input;node.st_ino++;fd=node;CHECK(!gp_linux_identity_stats(&pinned,&input,&alias,&node,&fd));
    node=fd=pinned.node;fd.st_rdev=makedev(13,71);CHECK(!gp_linux_identity_stats(&pinned,&input,&alias,&node,&fd));
    fd=node;node.st_mode=S_IFLNK|0777;CHECK(!gp_linux_identity_stats(&pinned,&input,&alias,&node,&fd));
    node=fd=pinned.node;input.st_dev++;alias=input;CHECK(!gp_linux_identity_stats(&pinned,&input,&alias,&node,&fd));
    input=alias=pinned.input;fd.st_dev++;CHECK(!gp_linux_identity_stats(&pinned,&input,&alias,&node,&fd));
    puts("Pinned input and node identity rejects aliases, replacement, wrong rdev and type");return 0;
}
