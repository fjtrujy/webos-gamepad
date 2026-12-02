#define _GNU_SOURCE
#include "ds3_bt_webos.h"
#include "ds3_bt_ledger.h"
#include <glib.h>
#include <luna-service2/lunaservice.h>
#include <pbnjson.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define REPLY_MAX (64u*1024u)
#define CALL_MAX_MS 350

int64_t gp_ds3_bt_webos_clock(void *context)
{
    struct timespec now;
    (void)context;
    if(clock_gettime(CLOCK_MONOTONIC,&now))return -1;
    return (int64_t)now.tv_sec*1000+now.tv_nsec/1000000;
}
static bool active(void *context)
{
    gp_ds3_bt_webos *c=context;int64_t now=gp_ds3_bt_webos_clock(c);
    return c&&!c->cancelled&&now>=0&&now<c->deadline_ms&&geteuid()==0&&
        (!c->authorized||c->authorized(c->authorization_context));
}
static void format_address(const gp_bt_address *address,char text[18])
{
    snprintf(text,18,"%02x:%02x:%02x:%02x:%02x:%02x",(unsigned)address->bytes[0],
        (unsigned)address->bytes[1],(unsigned)address->bytes[2],(unsigned)address->bytes[3],
        (unsigned)address->bytes[4],(unsigned)address->bytes[5]);
}

typedef struct {bool done,received; jvalue_ref result;} reply;
static bool receive(LSHandle *handle,LSMessage *message,void *context)
{
    reply *r=context;const char *payload;size_t n;
    (void)handle;
    if(r->done)return true;
    r->done=true;r->received=true;
    if(LSMessageIsHubErrorMessage(message))return true;
    payload=LSMessageGetPayload(message);
    if(!payload||(n=strnlen(payload,REPLY_MAX+1))>REPLY_MAX||!n)return true;
    r->result=jdom_create((raw_buffer){.m_str=payload,.m_len=n},jschema_all(),NULL);
    return true;
}
static gboolean expire(gpointer context){((reply *)context)->done=true;return G_SOURCE_REMOVE;}

typedef enum {DEVICE_STATUS,HID_STATUS,ACTIVATE} operation;

/* Explicit operator-only use of the retail root utility already used in
 * the manual procedure. This is not a fallback from LSRegister failure.
 * No shell, caller-controlled executable, URI, payload or environment. */
static jvalue_ref operator_call(gp_ds3_bt_webos *c,const char *uri,const char *payload)
{
    static const char executable[]="/usr/bin/luna-send";
    static const char *const paths[]={"/usr","/usr/bin","/usr/bin/luna-send"};
    struct stat s;int pipes[2]={-1,-1},status=0,rc,flags;pid_t child=-1;
    posix_spawn_file_actions_t actions;bool actions_ready=false,exited=false,eof=false;
    char *data=NULL;size_t used=0;int64_t deadline,now,remaining;
    char timeout_text[16];jvalue_ref result=NULL;
    char *argv[]={(char *)executable,(char *)"-n",(char *)"1",(char *)"-w",timeout_text,(char *)uri,(char *)payload,NULL};
    char *env[]={(char *)"PATH=/usr/bin:/bin",(char *)"HOME=/",NULL};
    c->failure="operator-transport";c->luna_error=0;
    if(!active(c)||!c->operator_transport)return NULL;
    for(size_t i=0;i<sizeof paths/sizeof paths[0];i++){
        if(lstat(paths[i],&s)||s.st_uid!=0||(s.st_mode&0022)||
           (i<2?!S_ISDIR(s.st_mode):!S_ISREG(s.st_mode)))return NULL;
    }
    if((s.st_mode&0777)!=0700)return NULL;
    data=malloc(REPLY_MAX+1);if(!data)goto done;
    if(pipe2(pipes,O_CLOEXEC)||pipes[0]<=STDERR_FILENO||pipes[1]<=STDERR_FILENO)goto done;
    flags=fcntl(pipes[0],F_GETFL);if(flags<0||fcntl(pipes[0],F_SETFL,flags|O_NONBLOCK))goto done;
    if(posix_spawn_file_actions_init(&actions))goto done;
    actions_ready=true;
    if(posix_spawn_file_actions_addopen(&actions,STDIN_FILENO,"/dev/null",O_RDONLY,0)||
       posix_spawn_file_actions_adddup2(&actions,pipes[1],STDOUT_FILENO)||
       posix_spawn_file_actions_addopen(&actions,STDERR_FILENO,"/dev/null",O_WRONLY,0)||
       posix_spawn_file_actions_addclose(&actions,pipes[0])||
       posix_spawn_file_actions_addclose(&actions,pipes[1]))goto done;
    now=gp_ds3_bt_webos_clock(c);if(!active(c)||now<0)goto done;
    deadline=now+CALL_MAX_MS;if(deadline>c->deadline_ms)deadline=c->deadline_ms;
    remaining=deadline-now;if(remaining<=0)goto done;
    snprintf(timeout_text,sizeof timeout_text,"%ld",(long)remaining);
    if(!active(c))goto done;
    rc=posix_spawn(&child,executable,&actions,NULL,argv,env);
    if(rc){child=-1;c->luna_error=rc;goto done;}
    close(pipes[1]);pipes[1]=-1;
    for(;;){
        struct pollfd p={pipes[0],POLLIN,0};
        now=gp_ds3_bt_webos_clock(c);if(!active(c)||now<0||now>=deadline)goto done;
        if(!exited){
            pid_t w=waitpid(child,&status,WNOHANG);
            if(w==child)exited=true;
            else if(w<0&&errno!=EINTR){if(errno==ECHILD)child=-1;goto done;}
        }
        if(exited&&eof)break;
        remaining=deadline-now;if(remaining>20)remaining=20;
        rc=poll(eof?NULL:&p,eof?0:1,(int)remaining);
        if(rc<0){if(errno==EINTR)continue;goto done;}
        if(!rc||eof)continue;
        if(p.revents&(POLLERR|POLLNVAL))goto done;
        for(;;){
            ssize_t n=read(pipes[0],data+used,REPLY_MAX+1-used);
            if(n>0){used+=(size_t)n;if(used>REPLY_MAX)goto done;continue;}
            if(n==0){eof=true;break;}
            if(errno==EINTR)continue;
            if(errno==EAGAIN||errno==EWOULDBLOCK)break;
            goto done;
        }
    }
    if(!WIFEXITED(status)||WEXITSTATUS(status)||!used||memchr(data,0,used)||!active(c))goto done;
    result=jdom_create((raw_buffer){.m_str=data,.m_len=used},jschema_all(),NULL);
    if(result&&!jis_object(result)){j_release(&result);result=NULL;}
    if(result)c->failure=NULL;
done:
    if(child>0&&!exited){
        /* This PID is our own unreaped child; never kill a service or
         * retry an uncertain feature report after timeout. */
        (void)kill(child,SIGKILL);
        while(waitpid(child,&status,0)<0&&errno==EINTR){}
    }
    if(actions_ready)posix_spawn_file_actions_destroy(&actions);
    if(pipes[0]>=0)close(pipes[0]);
    if(pipes[1]>=0)close(pipes[1]);
    free(data);return result;
}

static jvalue_ref call(gp_ds3_bt_webos *c,operation op,const gp_bt_address *address)
{
    static const char *const uris[]={"luna://com.webos.service.bluetooth2/device/getStatus",
        "luna://com.webos.service.bluetooth2/hid/getStatus",
        "luna://com.webos.service.bluetooth2/hid/internal/setReport"};
    LSHandle *handle=NULL;LSError error;LSMessageToken token=LSMESSAGE_TOKEN_INVALID;
    GMainContext *loop=NULL;GSource *timer=NULL;reply r={0};
    char text[18],payload[160];int64_t remaining;bool clean=true;
    if(!active(c)||!gp_bt_address_valid(address))return NULL;
    c->failure="luna-register";
    c->luna_error=0;
    format_address(address,text);
    if(op==DEVICE_STATUS)strcpy(payload,"{}");
    else if(op==HID_STATUS)snprintf(payload,sizeof payload,"{\"address\":\"%s\",\"subscribe\":false}",text);
    else snprintf(payload,sizeof payload,"{\"address\":\"%s\",\"reportType\":\"feature\",\"reportData\":[244,66,3,0,0]}",text);
    if(c->operator_transport)return operator_call(c,uris[op],payload);
    LSErrorInit(&error);
    loop=g_main_context_new();if(!loop)goto done;
    if(!LSRegister(NULL,&handle,&error))goto done;
    c->failure="luna-context";
    if(!LSGmainContextAttach(handle,loop,&error)||!active(c))goto done;
    remaining=c->deadline_ms-gp_ds3_bt_webos_clock(c);
    if(remaining<=0)goto done;
    if(remaining>CALL_MAX_MS)remaining=CALL_MAX_MS;
    timer=g_timeout_source_new((guint)remaining);
    g_source_set_callback(timer,expire,&r,NULL);g_source_attach(timer,loop);
    c->failure="luna-call";
    if(!active(c)||!LSCallOneReply(handle,uris[op],payload,receive,&r,&token,&error))goto done;
    c->failure="luna-reply";
    while(!r.done&&active(c))g_main_context_iteration(loop,TRUE);
done:
    c->luna_error=error.error_code;
    if(timer){g_source_destroy(timer);g_source_unref(timer);}
    /* Each call owns its registration; don't leave a callback referring to
     * stack storage after timeout or after a failed transfer. */
    if(handle){
        if(!r.received&&token!=LSMESSAGE_TOKEN_INVALID){LSErrorFree(&error);LSErrorInit(&error);(void)LSCallCancel(handle,token,&error);}
        LSErrorFree(&error);LSErrorInit(&error);clean=LSUnregister(handle,&error);
    }
    LSErrorFree(&error);if(loop)g_main_context_unref(loop);
    if(!clean||!active(c)||!r.result||!jis_object(r.result)){
        if(r.result)j_release(&r.result);
        return NULL;
    }
    c->failure=NULL;return r.result;
}

static jvalue_ref field(jvalue_ref obj,const char *name)
{return jobject_get(obj,(raw_buffer){.m_str=name,.m_len=strlen(name)});}
static bool flag(jvalue_ref obj,const char *key,bool expected)
{
    jvalue_ref val=field(obj,key);bool actual=false;
    return jis_boolean(val)&&jboolean_get(val,&actual)==0&&actual==expected;
}
static bool string_eq(jvalue_ref value,const char *text,bool fold)
{
    raw_buffer raw;
    if(!jis_string(value))return false;
    raw=jstring_get_fast(value);
    return raw.m_len==strlen(text)&&(fold?!strncasecmp(raw.m_str,text,raw.m_len):!memcmp(raw.m_str,text,raw.m_len));
}
static bool adapter(jvalue_ref obj,char out[18])
{
    jvalue_ref value=field(obj,"adapterAddress");raw_buffer raw;size_t i;
    if(!jis_string(value))return false;
    raw=jstring_get_fast(value);if(raw.m_len!=17)return false;
    for(i=0;i<17;i++){
        char ch=raw.m_str[i];
        if(i%3==2?ch!=':':!((ch>='0'&&ch<='9')||(ch>='a'&&ch<='f')||(ch>='A'&&ch<='F')))return false;
    }
    memcpy(out,raw.m_str,17);out[17]=0;
    return strcmp(out,"00:00:00:00:00:00")&&strcasecmp(out,"ff:ff:ff:ff:ff:ff");
}
static bool connected(void *context,const gp_bt_address *selected)
{
    gp_ds3_bt_webos *c=context;jvalue_ref status=NULL,devices=NULL,rows;ssize_t n,i;unsigned matches=0;
    char text[18],first_adapter[18],second_adapter[18];bool ok=false;
    if(!gp_bt_address_valid(selected))return false;
    format_address(selected,text);
    status=call(c,HID_STATUS,selected);
    if(!status)goto done;
    c->failure="hid-status-validation";
    if(!flag(status,"returnValue",true)||!flag(status,"connected",true)||!flag(status,"connecting",false)||
       !string_eq(field(status,"address"),text,true)||!adapter(status,first_adapter))goto done;
    devices=call(c,DEVICE_STATUS,selected);
    if(!devices)goto done;
    c->failure="device-status-validation";
    if(!flag(devices,"returnValue",true)||!adapter(devices,second_adapter)||strcasecmp(first_adapter,second_adapter))goto done;
    rows=field(devices,"devices");if(!jis_array(rows)||(n=jarray_size(rows))<1||n>128)goto done;
    for(i=0;i<n;i++){
        jvalue_ref row=jarray_get(rows,i),profiles;ssize_t count,j;unsigned hid=0;
        if(!jis_object(row)||!jis_string(field(row,"address")))goto done;
        if(!string_eq(field(row,"address"),text,true))continue;
        if(++matches!=1||!flag(row,"blocked",false))goto done;
        profiles=field(row,"connectedProfiles");
        if(!jis_array(profiles)||(count=jarray_size(profiles))<1||count>16)goto done;
        for(j=0;j<count;j++)if(string_eq(jarray_get(profiles,j),"hid",false))++hid;
        if(hid!=1)goto done;
    }
    ok=matches==1&&active(c);if(ok)c->failure=NULL;
done:
    if(status)j_release(&status);
    if(devices)j_release(&devices);
    return ok;
}
static gp_result scan(void *context,gp_ds3_bt_candidate *out,size_t cap,size_t *count)
{return active(context)?gp_linux_ds3_bt_scan(out,cap,count):GP_IO_ERROR;}
static bool selected_current(gp_ds3_bt_webos *c,const gp_ds3_bt_candidate *selected,gp_ds3_bt_driver driver,bool exclusive)
{
    gp_ds3_bt_candidate candidates[GP_DS3_BT_MAX],found;size_t n=0;
    return active(c)&&selected&&gp_linux_ds3_bt_scan(candidates,GP_DS3_BT_MAX,&n)==GP_OK&&
        gp_ds3_bt_select(candidates,n,&selected->physical,exclusive,&found)&&
        found.driver==driver&&gp_ds3_bt_same(selected,&found);
}
static bool reserve(void *context,const gp_ds3_bt_candidate *selected)
{
    gp_ds3_bt_webos *c=context;
    bool binding;
    if(!c||!selected||c->reserved||(selected->driver!=GP_DS3_BT_UNBOUND&&selected->driver!=GP_DS3_BT_GENERIC))return false;
    binding=selected->driver==GP_DS3_BT_UNBOUND;
    if(!selected_current(c,selected,selected->driver,binding)||
       (binding&&!gp_linux_ds3_bt_reserve_attempt())||
       !gp_linux_ds3_bt_reserve_activation(selected))return false;
    c->reserved=true;c->reserved_for=*selected;return true;
}
static bool bind_generic(void *context,const gp_ds3_bt_candidate *selected)
{
    gp_ds3_bt_webos *c=context;
    if(!c||!c->reserved||c->bind_attempted||!gp_ds3_bt_same(&c->reserved_for,selected)||
       c->reserved_for.driver!=GP_DS3_BT_UNBOUND||!selected_current(c,selected,GP_DS3_BT_UNBOUND,true))return false;
    c->bind_attempted=true;
    return gp_linux_ds3_bt_bind_generic(selected);
}
static bool activate(void *context,const gp_ds3_bt_candidate *selected,const uint8_t *report,size_t size)
{
    gp_ds3_bt_webos *c=context;uint8_t expected[GP_DS3_ACTIVATION_LENGTH];jvalue_ref result;bool ok;
    gp_ds3_activation(expected);
    if(!c||!c->reserved||c->activation_attempted||!gp_ds3_bt_same(&c->reserved_for,selected)||!report||size!=sizeof expected||memcmp(report,expected,size)||
       (c->reserved_for.driver==GP_DS3_BT_UNBOUND&&!c->bind_attempted)||
       !selected_current(c,selected,GP_DS3_BT_GENERIC,c->reserved_for.driver==GP_DS3_BT_UNBOUND))return false;
    c->activation_attempted=true;
    result=call(c,ACTIVATE,&selected->physical);
    ok=result&&flag(result,"returnValue",true);
    if(result)j_release(&result);
    return ok;
}
gp_ds3_bt_io gp_ds3_bt_webos_io(gp_ds3_bt_webos *context)
{
    return (gp_ds3_bt_io){context,scan,connected,active,gp_ds3_bt_webos_clock,reserve,bind_generic,activate,gp_linux_ds3_bt_verify_press};
}
