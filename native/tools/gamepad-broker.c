#define _GNU_SOURCE
#include "broker_protocol.h"
#ifndef GP_BROKER_CLIENT_ONLY
#include "inventory_dispatch.h"
#endif
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#ifndef GP_BROKER_CLIENT_ONLY
#define JAIL "/var/palm/jail/com.fjtrujy.webosgamepad.service"
#endif
#define IO_MS 2500
static volatile sig_atomic_t stopped;
static void stop(int sig){(void)sig;stopped=1;}
static int64_t now_ms(void)
{
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t))return -1;
    return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
static bool ready(int fd,short events,int64_t deadline)
{
    struct pollfd p={fd,events,0};
    while(!stopped){
        int64_t remaining=deadline-now_ms();
        int n;
        if(remaining<=0)return false;
        n=poll(&p,1,(int)remaining);
        if(n>0)return (p.revents&events)!=0;
        if(n<0&&errno==EINTR)continue;
        return false;
    }
    return false;
}
static bool transfer(int fd,void *buffer,size_t size,bool writing,int64_t deadline)
{
    char *p=buffer;
    while(size){
        ssize_t n;
        if(!ready(fd,writing?POLLOUT:POLLIN,deadline))return false;
        n=writing?send(fd,p,size,MSG_NOSIGNAL):recv(fd,p,size,0);
        if(n<0&&(errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK))continue;
        if(n<=0)return false;
        p+=n;size-=(size_t)n;
    }
    return true;
}
static bool address(const char *name,struct sockaddr_un *a,socklen_t *length)
{
    size_t i,n=strlen(name);
    if(n<16||n>sizeof(a->sun_path)-2||strncmp(name,"wgp-pilot-",10))return false;
    for(i=10;i<n;i++)if(!((name[i]>='a'&&name[i]<='f')||(name[i]>='0'&&name[i]<='9')))return false;
    memset(a,0,sizeof *a);a->sun_family=AF_UNIX;memcpy(a->sun_path+1,name,n);
    *length=(socklen_t)(offsetof(struct sockaddr_un,sun_path)+1+n);
    return true;
}
#ifndef GP_BROKER_CLIENT_ONLY
static bool number(const char *s,unsigned max,unsigned *out)
{
    unsigned v=0;
    if(!*s)return false;
    while(*s){
        unsigned d=(unsigned)(*s++-'0');
        if(d>9||v>max/10u||(v==max/10u&&d>max%10u))return false;
        v=v*10+d;
    }
    *out=v;return true;
}
static bool peer(int fd,uid_t uid,gid_t gid,const struct stat *jail)
{
    struct ucred c; socklen_t len=sizeof c;struct stat st;char path[64];
    if(getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&c,&len)||len!=sizeof c||
       c.uid!=uid||c.gid!=gid||c.pid<=0)return false;
    if(snprintf(path,sizeof path,"/proc/%ld/root",(long)c.pid)>=(int)sizeof path||stat(path,&st))return false;
    return st.st_dev==jail->st_dev&&st.st_ino==jail->st_ino;
}
#endif
static uint32_t length_decode(const unsigned char b[4])
{
    return ((uint32_t)b[0]<<24)|((uint32_t)b[1]<<16)|((uint32_t)b[2]<<8)|b[3];
}
static void length_encode(unsigned char b[4],size_t n)
{
    b[0]=(unsigned char)(n>>24);b[1]=(unsigned char)(n>>16);b[2]=(unsigned char)(n>>8);b[3]=(unsigned char)n;
}
#ifndef GP_BROKER_CLIENT_ONLY
static void request(int fd,uid_t uid,gid_t gid,const struct stat *jail,int64_t lifetime)
{
    char data[GP_BROKER_MAX_REQUEST],*args[GP_BROKER_MAX_ARGS],*response=NULL;
    unsigned char header[4];uint32_t size;int argc,rc;
    size_t count=0;FILE *out;int64_t deadline=now_ms()+IO_MS;
    if(deadline>lifetime)deadline=lifetime;
    if(!transfer(fd,header,4,false,deadline))return;
    size=length_decode(header);
    if(size>sizeof data||!transfer(fd,data,size,false,deadline)||!gp_broker_parse(data,size,args,&argc))return;
    if(stopped||now_ms()>=lifetime||!peer(fd,uid,gid,jail))return;
    out=open_memstream(&response,&count);
    if(!out)return;
    rc=gp_inventory_dispatch(out,argc,args);
    if(fclose(out)||rc||!count||count>GP_BROKER_MAX_RESPONSE){free(response);return;}
    length_encode(header,count);
    deadline=now_ms()+IO_MS;
    if(deadline>lifetime)deadline=lifetime;
    if(transfer(fd,header,4,true,deadline))(void)transfer(fd,response,count,true,deadline);
    free(response);
}
static int serve(const char *name,uid_t uid,gid_t gid,unsigned seconds)
{
    struct sockaddr_un a;socklen_t len;struct stat jail,current;
    int fd,client;int64_t deadline;
    if(geteuid()!=0||uid==0||!seconds||seconds>180||!address(name,&a,&len)||stat(JAIL,&jail)||!S_ISDIR(jail.st_mode)||jail.st_uid!=0)return 1;
    fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if(fd<0)return 1;
    if(bind(fd,(struct sockaddr *)&a,len)||listen(fd,4)){close(fd);return 1;}
    deadline=now_ms()+(int64_t)seconds*1000;
    puts("BROKER READY (passive only)");fflush(stdout);
    while(ready(fd,POLLIN,deadline)){
        if(stat(JAIL,&current)||current.st_dev!=jail.st_dev||current.st_ino!=jail.st_ino)break;
        client=accept4(fd,NULL,NULL,SOCK_CLOEXEC|SOCK_NONBLOCK);
        if(client<0)continue;
        if(peer(client,uid,gid,&jail))request(client,uid,gid,&jail,deadline);
        close(client);
    }
    close(fd);puts("BROKER STOPPED");return 0;
}
#endif
static int client(const char *name,int argc,char **argv)
{
    struct sockaddr_un a;socklen_t len;
    struct ucred c;socklen_t clen=sizeof c;
    char data[GP_BROKER_MAX_REQUEST],*response=NULL;
    unsigned char header[4];size_t size;uint32_t count;
    int fd,result=1,error=0;socklen_t elen=sizeof error;
    int64_t deadline=now_ms()+IO_MS;
    if(!address(name,&a,&len)||!gp_broker_encode(argc,argv,data,&size))return 2;
    fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if(fd<0)return 1;
    if(connect(fd,(struct sockaddr *)&a,len)){
        if(errno==ECONNREFUSED||errno==ENOENT){result=3;goto done;}
        if(errno!=EINPROGRESS||!ready(fd,POLLOUT,deadline)||getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&elen))goto done;
        if(error==ECONNREFUSED||error==ENOENT){result=3;goto done;}
        if(error)goto done;
    }
    /* Reject non-root listeners even if they claim the pilot name. */
    if(getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&c,&clen)||clen!=sizeof c||c.uid!=0)goto done;
    length_encode(header,size);
    if(!transfer(fd,header,4,true,deadline)||!transfer(fd,data,size,true,deadline)||
       !transfer(fd,header,4,false,deadline))goto done;
    count=length_decode(header);
    if(!count||count>GP_BROKER_MAX_RESPONSE)goto done;
    response=malloc(count);
    if(response&&transfer(fd,response,count,false,deadline)&&fwrite(response,1,count,stdout)==count)result=0;
done:
    free(response);close(fd);return result;
}
int main(int argc,char **argv)
{
#ifdef GP_BROKER_CLIENT_ONLY
    signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGPIPE,SIG_IGN);
    return client(GP_BROKER_PILOT_NAME,argc,argv);
#else
    unsigned uid,gid,seconds;
    signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGPIPE,SIG_IGN);
    if(argc==6&&!strcmp(argv[1],"--serve")&&number(argv[3],INT_MAX,&uid)&&number(argv[4],INT_MAX,&gid)&&number(argv[5],180,&seconds))
        return serve(argv[2],(uid_t)uid,(gid_t)gid,seconds);
    if(argc>=3&&!strcmp(argv[1],"--client"))return client(argv[2],argc-2,argv+2);
    /* Pilot only: enter the exact service jail and irrevocably drop root,
     * then exercise the same client in-process. No command execution. */
    if(argc>=5&&!strcmp(argv[1],"--probe-jail")&&geteuid()==0&&number(argv[3],INT_MAX,&uid)&&uid&&number(argv[4],INT_MAX,&gid)){
        if(chroot(JAIL)||chdir("/")||setgroups(0,NULL)||setgid((gid_t)gid)||setuid((uid_t)uid)||geteuid()!=uid)return 1;
        return client(argv[2],argc-4,argv+4);
    }
    fputs("Usage: --serve NAME UID GID SECONDS | --client NAME [operation identity] | --probe-jail NAME UID GID [operation identity]\n",stderr);
    return 2;
#endif
}
