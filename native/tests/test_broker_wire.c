#define _GNU_SOURCE
#include "broker_protocol.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(x) do { if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);} }while(0)

static int wait_code(pid_t pid)
{
    int status;
    CHECK(waitpid(pid,&status,0)==pid);
    CHECK(WIFEXITED(status));
    return WEXITSTATUS(status);
}

static int listener(void)
{
    struct sockaddr_un a={.sun_family=AF_UNIX};
    int fd=socket(AF_UNIX,SOCK_STREAM,0);
    size_t n=strlen(GP_BROKER_PILOT_NAME);
    CHECK(fd>=0);
    memcpy(a.sun_path+1,GP_BROKER_PILOT_NAME,n);
    CHECK(bind(fd,(struct sockaddr *)&a,(socklen_t)(offsetof(struct sockaddr_un,sun_path)+n+1))==0);
    CHECK(listen(fd,1)==0);
    return fd;
}

static pid_t start_client(const char *binary)
{
    pid_t pid=fork();
    CHECK(pid>=0);
    if(!pid){execl(binary,binary,(char *)NULL);_exit(127);}
    return pid;
}

static void exchange(const char *binary,int scenario,int expected)
{
    int fd=listener(),conn;pid_t pid;
    unsigned char request[4],header[4]={0,0,0,2};
    pid=start_client(binary);
    conn=accept(fd,NULL,NULL);CHECK(conn>=0);
    if(scenario==5){sleep(3);}
    else{
        CHECK(recv(conn,request,4,MSG_WAITALL)==4);
        CHECK(!request[0]&&!request[1]&&!request[2]&&!request[3]);
        if(scenario==1)memset(header,0,4);
        if(scenario==2){header[1]=4;header[3]=1;}
        CHECK(send(conn,header,scenario==3?2:4,MSG_NOSIGNAL)==(scenario==3?2:4));
        if(scenario==0)CHECK(send(conn,"{}",2,MSG_NOSIGNAL)==2);
        if(scenario==4)CHECK(send(conn,"{",1,MSG_NOSIGNAL)==1);
    }
    close(conn);close(fd);
    CHECK(wait_code(pid)==expected);
}

/* A valid confirmation can take over the normal client's 2.5 seconds.
 * Exercise the longer deadline against an isolated synthetic peer. */
static void delayed_confirmation(const char *binary)
{
    static const char payload[]="--ds3-bt-confirm\0" "0123456789abcdef0123456789abcdef\0" "confirmed\0" "scope-acknowledged";
    unsigned char header[4];char request[sizeof payload];
    int fd=listener(),conn;pid_t pid=fork();
    CHECK(pid>=0);
    if(!pid){execl(binary,binary,"--ds3-bt-confirm","0123456789abcdef0123456789abcdef","confirmed","scope-acknowledged",(char *)NULL);_exit(127);}
    conn=accept(fd,NULL,NULL);CHECK(conn>=0);
    CHECK(recv(conn,header,4,MSG_WAITALL)==4);
    CHECK(!header[0]&&!header[1]&&!header[2]&&header[3]==sizeof payload);
    CHECK(recv(conn,request,sizeof request,MSG_WAITALL)==(ssize_t)sizeof request&&!memcmp(request,payload,sizeof payload));
    sleep(3);
    CHECK(send(conn,"\0\0\0\2{}",6,MSG_NOSIGNAL)==6);
    close(conn);close(fd);CHECK(wait_code(pid)==0);
}

int main(int argc,char **argv)
{
    pid_t peer,client;int syncfd[2];char ready;
    CHECK(argc==2);
    /* Fixed abstract socket test runs only in a dedicated container. */
    if(geteuid()!=0||access("/.dockerenv",F_OK)!=0)return 77;
    alarm(20);
    CHECK(wait_code(start_client(argv[1]))==3);
    for(int i=0;i<6;i++)exchange(argv[1],i,i==0?0:1);
    delayed_confirmation(argv[1]);
    /* An unprivileged listener using the same public name is rejected. */
    CHECK(pipe(syncfd)==0);
    peer=fork();CHECK(peer>=0);
    if(!peer){
        int fd,conn;char byte;
        close(syncfd[0]);
        CHECK(setgid(5000)==0&&setuid(5905)==0);
        fd=listener();CHECK(write(syncfd[1],"r",1)==1);close(syncfd[1]);
        conn=accept(fd,NULL,NULL);CHECK(conn>=0);
        CHECK(recv(conn,&byte,1,0)==0);
        close(conn);close(fd);_exit(0);
    }
    close(syncfd[1]);CHECK(read(syncfd[0],&ready,1)==1&&ready=='r');close(syncfd[0]);
    client=start_client(argv[1]);
    CHECK(wait_code(client)==1);CHECK(wait_code(peer)==0);
    CHECK(wait_code(start_client(argv[1]))==3);
    puts("Client wire: absent listener, valid frame, invalid length, truncation, timeout and non-root listener verified");
    return 0;
}
