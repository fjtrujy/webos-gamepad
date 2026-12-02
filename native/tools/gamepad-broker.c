#define _GNU_SOURCE
#include "broker_protocol.h"
#ifndef GP_BROKER_CLIENT_ONLY
#include "inventory_dispatch.h"
#include "broker_recovery.h"
#include "gamepad/capture.h"
#include "gamepad/auxiliary_observation.h"
#include "capture_session.h"
#include "capture_wait.h"
#include "broker_feedback.h"
#include "broker_pilot_lab.h"
#include "ds3_bt_recovery.h"
#ifdef GP_DS3_BT_OPERATOR_ONLY
#include "ds3_bt_session.h"
#include "ds3_bt_webos.h"
#endif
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
/* Confirmation checks the connected profile before and after each of the
 * two mutations. Nine bounded 350 ms Luna calls can exceed IO_MS even
 * when every reply succeeds. Keep the extra budget specific to DS3. */
#define DS3_CONFIRM_WORK_MS 4500
#define DS3_CONFIRM_IO_MS 5000
static volatile sig_atomic_t stopped;
#ifndef GP_BROKER_CLIENT_ONLY
static gp_capture_session stream;
static gp_multiplayer *stream_manager;
static int64_t next_reconcile;
static struct stat stream_jail;
static uid_t jail_uid;
static gid_t jail_gid;
static bool service_owned_allowed;
static gp_broker_feedback feedback;
static gp_broker_pilot_lab pilot_lab;
static bool feedback_lab;
#ifdef GP_DS3_BT_OPERATOR_ONLY
static gp_ds3_bt_session ds3_session;
static gp_ds3_bt_webos ds3_adapter;
#endif
/* Retail webOS creates the jail root under root-controlled ancestors,
 * but assigns the final directory to the dedicated service account.
 * Only passive mode and the separately built, operator-armed DS3-only
 * pilot accept that layout. Never follow a symlink,
 * allow a writable ancestor, or accept an unrelated owner. */
static bool jail_identity(struct stat *out)
{
    static const char *const parents[]={"/","/var","/var/palm","/var/palm/jail"};
    struct stat s;
    size_t i;
    for(i=0;i<sizeof parents/sizeof parents[0];i++){
        if(lstat(parents[i],&s)||!S_ISDIR(s.st_mode)||s.st_uid!=0||(s.st_mode&0022))return false;
    }
    if(lstat(JAIL,&s)||!S_ISDIR(s.st_mode)||(s.st_mode&0022))return false;
    if(s.st_uid!=0&&(!service_owned_allowed||s.st_uid!=jail_uid||s.st_gid!=jail_gid))return false;
    *out=s;return true;
}
static bool jail_current(const struct stat *pinned)
{
    struct stat current;
    return jail_identity(&current)&&current.st_dev==pinned->st_dev&&current.st_ino==pinned->st_ino&&
        current.st_uid==pinned->st_uid&&current.st_gid==pinned->st_gid&&current.st_mode==pinned->st_mode;
}
static void stream_tick(int64_t now,unsigned mask)
{
    if(stopped){gp_capture_session_close(&stream);gp_broker_feedback_close(&feedback);gp_feedback_pilot_close(&pilot_lab.pilot);return;}
    if(gp_pilot_lab_active(&pilot_lab)){
        if(!jail_current(&stream_jail)){gp_feedback_pilot_close(&pilot_lab.pilot);stopped=1;return;}
        (void)gp_feedback_pilot_tick(&pilot_lab.pilot);
    }
    if(gp_broker_feedback_active(&feedback)){
        if(!jail_current(&stream_jail)){gp_broker_feedback_close(&feedback);stopped=1;return;}
        (void)gp_broker_feedback_tick(&feedback,now);
    }
    /* A periodic full sweep retains the identity checks. Lost readers
     * alone receive the faster recovery tick in capture_session. */
    if(!gp_capture_session_tick_ready(&stream,now,now>=next_reconcile?15u:mask))return;
    if(now>=next_reconcile){
        if(!jail_current(&stream_jail)){
            gp_capture_session_close(&stream);stopped=1;return;
        }
        if(!gp_linux_capture_reconcile(&stream.capture))gp_capture_suspend(&stream.capture);
        next_reconcile=now+250;
    }
}
static bool new_token(char out[GP_CAPTURE_TOKEN_SIZE])
{
    unsigned char bytes[16];size_t used=0,i;
    int fd=open("/dev/urandom",O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return false;
    while(used<sizeof bytes){
        ssize_t n=read(fd,bytes+used,sizeof bytes-used);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){close(fd);return false;}used+=(size_t)n;
    }
    close(fd);
    for(i=0;i<sizeof bytes;i++)snprintf(out+i*2,3,"%02x",(unsigned)bytes[i]);
    return true;
}
#endif
static void stop(int sig){(void)sig;stopped=1;}
static int64_t now_ms(void)
{
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t))return -1;
    return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
#ifndef GP_BROKER_CLIENT_ONLY
static int64_t pilot_clock(void *ctx){(void)ctx;return stopped?-1:now_ms();}
static bool pilot_nonce(void *ctx,char out[33]){(void)ctx;return new_token(out);}
#endif
static bool ready(int fd,short events,int64_t deadline)
{
    struct pollfd p={fd,events,0};
    while(!stopped){
        int64_t now=now_ms(),remaining;
        int n;
        if(now<0)return false;
        remaining=deadline-now;
        if(remaining<=0)return false;
#ifndef GP_BROKER_CLIENT_ONLY
        stream_tick(now,0);
        if(stopped)return false;
        now=now_ms();if(now<0)return false;
        remaining=deadline-now;
        if(remaining<=0)return false;
        if(stream.capture.manager){
            int64_t wake=gp_capture_session_next_wake(&stream);
            if(next_reconcile<wake)wake=next_reconcile;
            if(wake<=now)continue;
            if(remaining>wake-now)remaining=wake-now;
        }
        if((gp_broker_feedback_active(&feedback)||gp_pilot_lab_active(&pilot_lab))&&remaining>25)remaining=25;
#endif
#ifndef GP_BROKER_CLIENT_ONLY
        if(stream.capture.manager){
            unsigned mask;
            n=gp_capture_wait(stream.capture.manager,fd,events,(int)remaining,&p.revents,&mask);
            if(n>=0){
                now=now_ms();
                if(now<0||now>=deadline)return false;
                stream_tick(now,mask);
                now=now_ms();if(stopped||now<0||now>=deadline)return false;
                if(n>0&&!p.revents)continue;
            }
        }else
#endif
        n=poll(&p,1,(int)remaining);
        if(n>0)return (p.revents&events)!=0;
        if(n<0&&errno==EINTR)continue;
#ifndef GP_BROKER_CLIENT_ONLY
        if(n==0&&now_ms()<deadline)continue;
#endif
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
#ifdef GP_DS3_BT_OPERATOR_ONLY
typedef struct {int fd;uid_t uid;gid_t gid;const struct stat *jail;} ds3_peer;
static bool ds3_authorized(void *context)
{
    ds3_peer *p=context;struct pollfd fd={p->fd,POLLIN|POLLRDHUP,0};
    return !stopped&&jail_current(p->jail)&&peer(p->fd,p->uid,p->gid,p->jail)&&poll(&fd,1,0)==0;
}
static bool arm_ds3(const char *address,const char *instance)
{
    gp_bt_address selected;gp_ds3_bt_recovery inspection={0};gp_ds3_bt_io io;int64_t now=now_ms();
    if(geteuid()!=0||now<0||!gp_ds3_bt_address_parse(address,&selected)||!gp_ds3_bt_instance(instance))return false;
    ds3_adapter.operator_transport=true;ds3_adapter.deadline_ms=now+2000;
    io=gp_ds3_bt_webos_io(&ds3_adapter);
    return gp_ds3_bt_prepare(&inspection,&io,&selected)==GP_DS3_BT_PREPARED&&
        !strcmp(inspection.selected.instance,instance)&&gp_ds3_bt_session_arm(&ds3_session,&inspection.selected);
}
static int ds3_dispatch(FILE *out,int argc,char **args,int64_t lifetime)
{
    int64_t now=now_ms();gp_ds3_bt_io io;bool accepted=false;
    if(now<0||now>=lifetime)return 1;
    ds3_adapter.deadline_ms=now+((argc==5&&!strcmp(args[1],"--ds3-bt-confirm"))?DS3_CONFIRM_WORK_MS:2100);
    if(ds3_adapter.deadline_ms>lifetime)ds3_adapter.deadline_ms=lifetime;
    io=gp_ds3_bt_webos_io(&ds3_adapter);
    if(argc==2&&!strcmp(args[1],"--ds3-bt-scan")){
        gp_ds3_bt_candidate rows[GP_DS3_BT_MAX];size_t n=0;
        if(io.scan(io.context,rows,GP_DS3_BT_MAX,&n)!=GP_OK)goto rejected;
        return gp_ds3_bt_status_json_ex(out,rows,n,gp_ds3_bt_session_available(&ds3_session,rows,n)?&ds3_session.pinned:NULL)?0:1;
    }
    if(argc==4&&!strcmp(args[1],"--ds3-bt-prepare")){
        char nonce[33];
        accepted=new_token(nonce)&&gp_ds3_bt_session_prepare(&ds3_session,&io,args[2],args[3],nonce);
    }else if(argc==5&&!strcmp(args[1],"--ds3-bt-confirm")){
        accepted=gp_ds3_bt_session_confirm(&ds3_session,&io,args[2],!strcmp(args[3],"confirmed"),!strcmp(args[4],"scope-acknowledged"));
    }else if(argc==3&&!strcmp(args[1],"--ds3-bt-verify")){
        accepted=gp_ds3_bt_session_verify(&ds3_session,&io,args[2]);
    }else if(argc==3&&!strcmp(args[1],"--ds3-bt-cancel")){
        accepted=gp_ds3_bt_session_cancel(&ds3_session,args[2]);
    }
    if(accepted)return gp_ds3_bt_session_json(&ds3_session,out)?0:1;
rejected:
    fputs("{\"returnValue\":false,\"errorCode\":14,\"errorText\":\"DS3 recovery session or operation unavailable\"}\n",out);
    return ferror(out)?1:0;
}
#endif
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
static int64_t recovery_clock(void *context)
{
    int64_t now=now_ms();
    return !stopped&&now<*(int64_t *)context?now:-1;
}
static gp_snapshot_result recovery_inspect(void *context,const gp_device *d,gp_xinput_session_info *info)
{
    if(recovery_clock(context)<0)return GP_SNAPSHOT_IO;
    return gp_linux_xinput_inspect(d,info);
}
static gp_snapshot_result recovery_observe(void *context,const gp_device *d,gp_observation *o)
{
    if(recovery_clock(context)<0)return GP_SNAPSHOT_IO;
    return gp_linux_observe(d,o);
}
static gp_snapshot_result recovery_activate(void *context,const gp_device *d,const char *instance,gp_xinput_init_result *result)
{
    if(recovery_clock(context)<0)return GP_SNAPSHOT_IO;
    return gp_linux_xinput_activate(d,instance,result);
}
static int dispatch(FILE *out,int argc,char **args,gp_broker_consent *consent,bool recovery,int64_t lifetime)
{
    stream_tick(now_ms(),0);
    if(stopped)return 1;
    if(argc==2&&!strcmp(args[1],"--status")){
        int64_t now=now_ms(),remaining=lifetime-now;
        if(now<0||remaining<=0||stopped)return 1;
        fprintf(out,"{\"returnValue\":true,\"protocolVersion\":%d,\"mode\":\"%s\",\"remainingMs\":%ld}\n",
            GP_BROKER_PROTOCOL_VERSION,
#ifdef GP_DS3_BT_OPERATOR_ONLY
            "ds3-recovery",
#else
            feedback_lab?"feedback-simulation":recovery?"recovery":"passive",
#endif
            (long)remaining);
        return ferror(out)?1:0;
    }
#ifdef GP_DS3_BT_OPERATOR_ONLY
    return ds3_dispatch(out,argc,args,lifetime);
#endif
    if(argc>1&&!strncmp(args[1],"--ds3-bt-",9)&&strcmp(args[1],"--ds3-bt-scan")){
        fputs("{\"returnValue\":false,\"errorCode\":14,\"errorText\":\"Explicit DS3 operator pilot required\"}\n",out);return ferror(out)?1:0;
    }
    if(feedback_lab||(argc>1&&!strncmp(args[1],"--feedback-",11))){
        int64_t now=now_ms();unsigned slot=0,a=0,b=0,duration=0;
        gp_feedback_result result=GP_FEEDBACK_INVALID;
        gp_broker_consent_clear(consent);
        if(!feedback_lab||argc<2||strncmp(args[1],"--feedback-",11)){
            fputs("{\"returnValue\":false,\"errorCode\":14,\"errorText\":\"Feedback simulation mode required\"}\n",out);return ferror(out)?1:0;
        }
        if(now<0||now>=lifetime)return 1;
        if(!strncmp(args[1],"--feedback-pilot-",17)){
            if(!gp_broker_feedback_active(&feedback))return gp_pilot_lab_dispatch(&pilot_lab,argc,args,out,lifetime,pilot_clock,pilot_nonce);
            fputs("{\"returnValue\":false,\"errorCode\":11,\"errorText\":\"Close feedback group first\"}\n",out);return ferror(out)?1:0;
        }
        if(gp_pilot_lab_active(&pilot_lab)){
            fputs("{\"returnValue\":false,\"errorCode\":11,\"errorText\":\"Close synthetic pilot first\"}\n",out);return ferror(out)?1:0;
        }
        if(argc==2&&!strcmp(args[1],"--feedback-start")){
            char token[33];
            if(new_token(token)&&gp_broker_feedback_start(&feedback,token,now)){
                fprintf(out,"{\"returnValue\":true,\"simulation\":true,\"session\":\"%s\"}\n",token);return ferror(out)?1:0;
            }
        }else if(argc>=3&&gp_broker_feedback_access(&feedback,args[2],now)){
            if(!strcmp(args[1],"--feedback-read"))return gp_broker_feedback_json(&feedback,out)?0:1;
            if(!strcmp(args[1],"--feedback-stop")){
                gp_broker_feedback_close(&feedback);fputs("{\"returnValue\":true,\"simulation\":true}\n",out);return ferror(out)?1:0;
            }
            if(argc>=4&&number(args[3],4,&slot)){
                if(argc==4)result=gp_broker_feedback_disconnect(&feedback,slot);
                else if(argc==6&&number(args[4],4,&a))result=gp_broker_feedback_player(&feedback,slot,a,!strcmp(args[5],"confirmed"));
                else if(argc==8&&number(args[4],100,&a)&&number(args[5],100,&b)&&number(args[6],2000,&duration))
                    result=gp_broker_feedback_pulse(&feedback,slot,a,b,duration,!strcmp(args[7],"confirmed"),now);
            }
        }
        if(result==GP_FEEDBACK_OK)return gp_broker_feedback_json(&feedback,out)?0:1;
        fprintf(out,"{\"returnValue\":false,\"errorCode\":%u,\"errorText\":\"Feedback simulation command rejected\"}\n",result==GP_FEEDBACK_UNSUPPORTED?14u:11u);return ferror(out)?1:0;
    }
    bool inspect=argc>1&&!strcmp(args[1],"--xinput-inspect");
    bool activate=argc>1&&!strcmp(args[1],"--xinput-activate");
    bool observe=argc>1&&!strcmp(args[1],"--observe");
    gp_device d;gp_snapshot_result rc;
    gp_broker_recovery_io io={&lifetime,recovery_inspect,recovery_observe,recovery_activate,recovery_clock};
    if(argc==3&&(!strcmp(args[1],"--capture-read")||!strcmp(args[1],"--capture-read-compact"))){
        if(!stream.capture.manager||strcmp(stream.token,args[2])){rc=GP_SNAPSHOT_GONE;goto error;}
        if(!(!strcmp(args[1],"--capture-read-compact")?gp_capture_session_read_compact(&stream,args[2],now_ms(),out):gp_capture_session_read(&stream,args[2],now_ms(),out)))return 1;
        return ferror(out)?1:0;
    }
    if(argc==3&&!strcmp(args[1],"--capture-stop")){
        if(!gp_capture_session_stop(&stream,args[2])){rc=GP_SNAPSHOT_GONE;goto error;}
        fputs("{\"returnValue\":true}\n",out);return ferror(out)?1:0;
    }
    /* No long-running sampling or USB operations while a stream owns readers. */
    if(stream.capture.manager){
        gp_broker_consent_clear(consent);
        fputs("{\"returnValue\":false,\"errorCode\":11,\"errorText\":\"Stop persistent capture first\"}\n",out);
        return ferror(out)?1:0;
    }
    if(argc==2&&!strcmp(args[1],"--ds3-bt-scan")){
        gp_ds3_bt_candidate candidates[GP_DS3_BT_MAX];size_t count=0;
        gp_broker_consent_clear(consent);
        if(gp_linux_ds3_bt_scan(candidates,GP_DS3_BT_MAX,&count)!=GP_OK){rc=GP_SNAPSHOT_IO;goto error;}
        if(stopped||now_ms()<0||now_ms()>=lifetime)return 1;
        return gp_ds3_bt_status_json(out,candidates,count)?0:1;
    }
    if(argc>=12&&(!strcmp(args[1],"--capture-window")||!strcmp(args[1],"--capture-start"))){
        gp_device devices[GP_PLAYER_COUNT];
        const gp_device *selected[GP_PLAYER_COUNT]={0};
        int i,j;
        /* Multi-controller observation must not qualify as a USB recovery baseline. */
        gp_broker_consent_clear(consent);
        for(i=2;i<argc;i+=10){
            unsigned slot=(unsigned)(args[i][0]-'1');
            char *identity[11]={args[0],args[1]};
            for(j=0;j<9;j++)identity[j+2]=args[i+j+1];
            rc=gp_inventory_select(11,identity,&devices[slot]);
            if(rc!=GP_SNAPSHOT_OK)goto error;
            selected[slot]=&devices[slot];
        }
        /* Leave time for the fixed 500ms capture and its response. */
        if(stopped||now_ms()<0||lifetime-now_ms()<1000){rc=GP_SNAPSHOT_IO;goto error;}
        if(!strcmp(args[1],"--capture-start")){
            char token[GP_CAPTURE_TOKEN_SIZE];
            if(!new_token(token)){rc=GP_SNAPSHOT_IO;goto error;}
            rc=gp_capture_session_begin(&stream,stream_manager,selected,token,now_ms());
            if(rc!=GP_SNAPSHOT_OK)goto error;
            next_reconcile=0;
            fprintf(out,"{\"returnValue\":true,\"session\":\"%s\",\"encoding\":\"compact-v1\"}\n",token);
            return ferror(out)?1:0;
        }
        rc=gp_linux_capture_window(selected,out);
        if(rc!=GP_SNAPSHOT_OK)return 1; /* no partial JSON response */
        return ferror(out)?1:0;
    }
    if(argc==11&&(!strcmp(args[1],"--observe-motion")||!strcmp(args[1],"--observe-touch"))){
        gp_auxiliary_observation observation;
        gp_auxiliary_kind kind=!strcmp(args[1],"--observe-motion")?GP_AUX_MOTION:GP_AUX_TOUCH;
        gp_broker_consent_clear(consent);
        if(stopped||now_ms()<0||lifetime-now_ms()<1000){rc=GP_SNAPSHOT_IO;goto error;}
        rc=gp_inventory_select(argc,args,&d);
        if(rc==GP_SNAPSHOT_OK)rc=gp_linux_auxiliary_observe(&d,kind,&observation);
        if(rc!=GP_SNAPSHOT_OK)goto error;
        if(stopped||now_ms()<0||now_ms()>=lifetime)return 1;
        return gp_auxiliary_observation_json(out,&observation)?0:1;
    }
    /* Never pass a privileged recovery command to the old raw dispatcher. */
    if(!inspect&&!activate&&(!recovery||!observe))return gp_inventory_dispatch(out,argc,args);
    if(!recovery){gp_broker_consent_clear(consent);rc=GP_SNAPSHOT_UNSUPPORTED;goto error;}
    rc=gp_inventory_select(argc,args,&d);
    if(rc!=GP_SNAPSHOT_OK)goto error;
    if(inspect){
        gp_xinput_session_info info;
        rc=gp_broker_recovery_inspect(consent,&io,&d,&info);
        if(rc!=GP_SNAPSHOT_OK)goto error;
        fprintf(out,"{\"returnValue\":true,\"instance\":\"%s\",\"attempted\":%s}\n",info.instance,info.attempted?"true":"false");
    }else if(activate){
        gp_xinput_init_result result;
        rc=gp_broker_recovery_activate(consent,&io,&d,args[11],!strcmp(args[12],"confirmed"),!strcmp(args[13],"actuated"),&result);
        if(rc!=GP_SNAPSHOT_OK)goto error;
        fprintf(out,"{\"returnValue\":true,\"status\":\"%s\"}\n",result==GP_XINPUT_INIT_OK?"transferred":result==GP_XINPUT_INIT_ALREADY_ATTEMPTED?"already-attempted":"uncertain");
    }else{
        gp_observation o;gp_device fresh;
        rc=gp_broker_recovery_observe(consent,&io,&d,&o);
        if(rc!=GP_SNAPSHOT_OK)goto error;
        if(gp_inventory_select(argc,args,&fresh)!=GP_SNAPSHOT_OK||!gp_device_matches(&fresh,&d)){rc=GP_SNAPSHOT_GONE;goto error;}
        if(!gp_observation_json(out,&o)){gp_broker_consent_clear(consent);return 1;}
    }
    return ferror(out)?1:0;
error:
    gp_broker_consent_clear(consent);
    fprintf(out,"{\"returnValue\":false,\"errorCode\":%u,\"errorText\":\"%s\"}\n",(unsigned)rc+10u,
        rc==GP_SNAPSHOT_UNSUPPORTED?"Unsupported controller capabilities":rc==GP_SNAPSHOT_GONE?"Controller changed or disconnected":rc==GP_SNAPSHOT_PERMISSION?"Input device permission denied":rc==GP_SNAPSHOT_INVALID?"Fresh XInput inspection and quiet observation required":"Could not read controller state");
    return ferror(out)?1:0;
}
static void request(int fd,uid_t uid,gid_t gid,const struct stat *jail,int64_t lifetime,gp_broker_consent *consent,bool recovery)
{
    char data[GP_BROKER_MAX_REQUEST],*args[GP_BROKER_MAX_ARGS],*response=NULL;
    unsigned char header[4];uint32_t size;int argc,rc;
    size_t count=0;FILE *out;int64_t deadline=now_ms()+IO_MS;
    if(deadline>lifetime)deadline=lifetime;
    if(!transfer(fd,header,4,false,deadline)){gp_broker_consent_clear(consent);return;}
    size=length_decode(header);
    if(size>sizeof data||!transfer(fd,data,size,false,deadline)||!gp_broker_parse(data,size,args,&argc)){gp_broker_consent_clear(consent);return;}
    if(stopped||now_ms()>=lifetime||!jail_current(jail)||!peer(fd,uid,gid,jail)){gp_broker_consent_clear(consent);return;}
    out=open_memstream(&response,&count);
    if(!out){gp_broker_consent_clear(consent);return;}
#ifdef GP_DS3_BT_OPERATOR_ONLY
    ds3_peer authorized={fd,uid,gid,jail};
    ds3_adapter.authorized=ds3_authorized;ds3_adapter.authorization_context=&authorized;
#endif
    rc=dispatch(out,argc,args,consent,recovery,lifetime);
#ifdef GP_DS3_BT_OPERATOR_ONLY
    ds3_adapter.authorized=NULL;ds3_adapter.authorization_context=NULL;
#endif
    if(fclose(out)||rc||!count||count>GP_BROKER_MAX_RESPONSE||!jail_current(jail)||!peer(fd,uid,gid,jail)){
#ifdef GP_DS3_BT_OPERATOR_ONLY
        gp_ds3_bt_session_invalidate(&ds3_session);
#endif
        free(response);gp_broker_consent_clear(consent);gp_capture_session_close(&stream);gp_broker_feedback_close(&feedback);gp_feedback_pilot_close(&pilot_lab.pilot);return;}
    length_encode(header,count);
    deadline=now_ms()+IO_MS;
    if(deadline>lifetime)deadline=lifetime;
    if(!transfer(fd,header,4,true,deadline)||!transfer(fd,response,count,true,deadline)){
#ifdef GP_DS3_BT_OPERATOR_ONLY
        gp_ds3_bt_session_invalidate(&ds3_session);
#endif
        gp_broker_consent_clear(consent);gp_capture_session_close(&stream);gp_broker_feedback_close(&feedback);gp_feedback_pilot_close(&pilot_lab.pilot);}
    free(response);
}
static int serve(const char *name,uid_t uid,gid_t gid,unsigned seconds,bool recovery)
{
    struct sockaddr_un a;socklen_t len;struct stat jail;
    int fd,client;int64_t deadline;gp_broker_consent consent={0};
    jail_uid=uid;jail_gid=gid;service_owned_allowed=!recovery&&!feedback_lab;
    if(geteuid()!=0||uid==0||!seconds||seconds>180||!address(name,&a,&len)||!jail_identity(&jail))return 1;
    stream_jail=jail;
    fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if(fd<0)return 1;
    if(bind(fd,(struct sockaddr *)&a,len)||listen(fd,4)){close(fd);return 1;}
    deadline=now_ms();
    if(deadline<0){close(fd);return 1;}
    deadline+=(int64_t)seconds*1000;
    stream_manager=gp_multiplayer_create();
    if(!stream_manager){close(fd);return 1;}
#ifdef GP_DS3_BT_OPERATOR_ONLY
    puts("BROKER READY (operator-armed DS3 recovery only)");
#else
    puts(feedback_lab?"BROKER READY (feedback simulation only)":recovery?"BROKER READY (explicit recovery enabled)":"BROKER READY (passive only)");
#endif
    fflush(stdout);
    while(ready(fd,POLLIN,deadline)){
        if(!jail_current(&jail))break;
        client=accept4(fd,NULL,NULL,SOCK_CLOEXEC|SOCK_NONBLOCK);
        if(client<0)continue;
        if(peer(client,uid,gid,&jail))request(client,uid,gid,&jail,deadline,&consent,recovery);
        close(client);
    }
    gp_capture_session_close(&stream);gp_broker_feedback_close(&feedback);gp_feedback_pilot_close(&pilot_lab.pilot);gp_multiplayer_destroy(stream_manager);stream_manager=NULL;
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
    int64_t deadline=now_ms()+((argc==5&&!strcmp(argv[1],"--ds3-bt-confirm"))?DS3_CONFIRM_IO_MS:IO_MS);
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
#ifdef GP_DS3_BT_OPERATOR_ONLY
    if(argc==8&&!strcmp(argv[1],"--serve-ds3-pilot")&&number(argv[3],INT_MAX,&uid)&&uid&&number(argv[4],INT_MAX,&gid)&&number(argv[5],180,&seconds)&&seconds&&arm_ds3(argv[6],argv[7]))
        return serve(argv[2],(uid_t)uid,(gid_t)gid,seconds,false);
    fputs("Usage: --serve-ds3-pilot NAME UID GID SECONDS ADDRESS INSTANCE (one controller, explicit operator authorization)\n",stderr);
    return 2;
#endif
    if(argc==6&&!strcmp(argv[1],"--serve-feedback-simulation")&&number(argv[3],INT_MAX,&uid)&&number(argv[4],INT_MAX,&gid)&&number(argv[5],180,&seconds)){
        feedback_lab=true;return serve(argv[2],(uid_t)uid,(gid_t)gid,seconds,false);
    }
    if(argc==6&&(!strcmp(argv[1],"--serve")||!strcmp(argv[1],"--serve-recovery"))&&number(argv[3],INT_MAX,&uid)&&number(argv[4],INT_MAX,&gid)&&number(argv[5],180,&seconds))
        return serve(argv[2],(uid_t)uid,(gid_t)gid,seconds,!strcmp(argv[1],"--serve-recovery"));
    if(argc>=3&&!strcmp(argv[1],"--client"))return client(argv[2],argc-2,argv+2);
    /* Pilot only: enter the exact service jail and irrevocably drop root,
     * then exercise the same client in-process. No command execution. */
    if(argc>=5&&!strcmp(argv[1],"--probe-jail")&&geteuid()==0&&number(argv[3],INT_MAX,&uid)&&uid&&number(argv[4],INT_MAX,&gid)){
        if(chroot(JAIL)||chdir("/")||setgroups(0,NULL)||setgid((gid_t)gid)||setuid((uid_t)uid)||geteuid()!=uid)return 1;
        return client(argv[2],argc-4,argv+4);
    }
    fputs("Usage: --serve or --serve-recovery NAME UID GID SECONDS | --client NAME [operation identity] | --probe-jail NAME UID GID [operation identity]\n",stderr);
    return 2;
#endif
}
