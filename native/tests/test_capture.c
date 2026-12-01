#include "gamepad/capture.h"
#include "multiplayer_internal.h"
#include "capture_session.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);} }while(0)
typedef struct {gp_snapshot state;unsigned index;bool lost;} reader;
typedef struct {unsigned opens,closes,live;unsigned fail,loss,disconnect,malformed,bad_initial,bad_kind;bool two_buttons;} fixture;
static gp_snapshot_result open_reader(void *context,const gp_device *d,void **out)
{
    fixture *f=context;reader *r;
    unsigned index=(unsigned)atoi(d->event+5);
    if(index==f->fail)return GP_SNAPSHOT_PERMISSION;
    r=calloc(1,sizeof *r);CHECK(r);r->index=index;
    CHECK(gp_snapshot_add_button(&r->state,304,false));CHECK(gp_snapshot_add_axis(&r->state,0,0,-32768,32767,0));
    if(f->two_buttons)CHECK(gp_snapshot_add_button(&r->state,305,false));
    if(index==f->bad_initial)r->state.axis_count=GP_MAX_AXES+1;
    ++f->opens;++f->live;*out=r;return GP_SNAPSHOT_OK;
}
static void close_reader(void *context,void *ptr){fixture *f=context;++f->closes;--f->live;free(ptr);}
static int fd(void *ctx,void *ptr){(void)ctx;return (int)((reader *)ptr)->index;}
static bool snapshot(void *ctx,void *ptr,gp_snapshot *s){reader *r=ptr;(void)ctx;if(r->lost)return false;*s=r->state;return true;}
static gp_snapshot_result pump(void *ctx,void *ptr,gp_frame_fn cb,void *user)
{
    fixture *f=ctx;reader *r=ptr;
    if(f->disconnect==r->index)return GP_SNAPSHOT_GONE;
    if(f->malformed==r->index){
        gp_snapshot invalid=r->state;invalid.axis_count=GP_MAX_AXES+1;
        cb(user,GP_EVENT_FRAME,&invalid);cb(user,GP_EVENT_FRAME,&r->state);return GP_SNAPSHOT_OK;
    }
    if(f->bad_kind==r->index){
        cb(user,GP_EVENT_RESYNC_REQUIRED,&r->state);cb(user,GP_EVENT_FRAME,&r->state);return GP_SNAPSHOT_OK;
    }
    if(f->loss==r->index){r->lost=true;cb(user,GP_EVENT_LOST,NULL);return GP_SNAPSHOT_OK;}
    if(r->lost){r->lost=false;cb(user,GP_EVENT_RESYNC_REQUIRED,&r->state);}
    r->state.buttons[0].pressed=true;cb(user,GP_EVENT_FRAME,&r->state);
    r->state.buttons[0].pressed=false;cb(user,GP_EVENT_FRAME,&r->state);
    if(f->two_buttons){r->state.buttons[1].pressed=!r->state.buttons[1].pressed;cb(user,GP_EVENT_FRAME,&r->state);}
    return GP_SNAPSHOT_OK;
}
static gp_device device(unsigned index)
{
    gp_device d={.bus=3,.vendor=1118,.product=654,.version=272,.name="Controller"};
    snprintf(d.event,sizeof d.event,"event%u",index);
    snprintf(d.sysfs,sizeof d.sysfs,"/devices/pad%u/input/input%u",index,index);
    return d;
}
int main(void)
{
    fixture f={0};gp_multiplayer_io io={&f,open_reader,close_reader,fd,snapshot,pump};
    gp_multiplayer *m=gp_multiplayer_create_with_io(&io);
    gp_device devices[4];const gp_device *selected[4];
    gp_capture c={0};unsigned i,n,players;
    CHECK(m);
    for(i=0;i<4;i++){devices[i]=device(i+1);selected[i]=&devices[i];}
    f.fail=3;CHECK(gp_capture_begin(&c,m,selected)==GP_SNAPSHOT_PERMISSION);CHECK(!c.manager&&!f.live);
    f.fail=0;f.bad_initial=3;CHECK(gp_capture_begin(&c,m,selected)==GP_SNAPSHOT_IO);CHECK(!c.manager&&!f.live);f.bad_initial=0;
    f.fail=0;selected[3]=selected[0];CHECK(gp_capture_begin(&c,m,selected)==GP_SNAPSHOT_INVALID);CHECK(!c.manager&&!f.live);
    for(players=2;players<=4;players++){
        for(i=0;i<4;i++)selected[i]=i<players?&devices[i]:NULL;
        CHECK(gp_capture_begin(&c,m,selected)==GP_SNAPSHOT_OK&&f.live==players);
        for(n=0;n<100000;n++)gp_capture_pump(&c);
        for(i=0;i<players;i++){
            CHECK(c.players[i].frames==200000&&c.players[i].changed_frames==200000);
            CHECK(c.players[i].button_transitions==200000&&!c.players[i].state.buttons[0].pressed);
            CHECK(c.players[i].button_count==1&&c.players[i].button_codes[0]==304&&c.players[i].presses[0]==100000&&c.players[i].releases[0]==100000);
        }
        f.loss=1;gp_capture_pump(&c);
        CHECK(c.players[0].status==GP_PLAYER_INPUT_LOST&&c.players[0].lost==1&&!c.players[0].state.button_count);
        CHECK(c.players[0].button_count==1&&c.players[0].presses[0]==100000);
        f.loss=0;gp_capture_pump(&c);
        CHECK(c.players[0].status==GP_PLAYER_READY&&c.players[0].button_transitions==200002);
        f.disconnect=2;gp_capture_pump(&c);
        CHECK(c.players[1].status==GP_PLAYER_DISCONNECTED&&!c.players[1].state.button_count);
        CHECK(c.players[1].button_count==1&&c.players[1].presses[0]==100002&&c.players[1].releases[0]==100002);
        f.disconnect=0;gp_capture_pump(&c);CHECK(c.players[1].status==GP_PLAYER_DISCONNECTED);
        c.players[0].frames=UINT32_MAX;gp_capture_pump(&c);CHECK(c.players[0].frames==UINT32_MAX&&c.players[0].saturated);
        {FILE *out=tmpfile();CHECK(out&&gp_capture_json(out,&c));fclose(out);}
        {FILE *out=tmpfile();char json[4096];CHECK(out&&gp_capture_json_compact(out,&c));rewind(out);
         CHECK(fgets(json,sizeof json,out)&&strstr(json,"\"encoding\":\"compact-v1\""));
         CHECK(strstr(json,"\"buttons\":[[304,0]]")&&strstr(json,"\"axes\":[[0,0,-32768,32767,0]]"));
         CHECK(strstr(json,"\"buttonEdges\":[[304,100002,100002]]"));
         CHECK(strstr(json,"\"status\":\"disconnected\"")&&strstr(json,"\"state\":null"));fclose(out);}
        gp_capture_suspend(&c);CHECK(!f.live);gp_capture_end(&c);CHECK(!c.manager);
    }
    {gp_capture_session session={0};const char token[]="0123456789abcdef0123456789abcdef";
     const char wrong[]="ffffffffffffffffffffffffffffffff";
     unsigned opens=f.opens;FILE *out=tmpfile();CHECK(out);
     CHECK(gp_capture_session_begin(&session,m,selected,token,100)==GP_SNAPSHOT_OK);
     CHECK(f.live==4&&f.opens==opens+4);
     CHECK(gp_capture_session_begin(&session,m,selected,wrong,101)==GP_SNAPSHOT_INVALID);
     CHECK(!gp_capture_session_read(&session,wrong,200,out));CHECK(!gp_capture_session_stop(&session,wrong));
     for(n=0;n<100;n++)CHECK(gp_capture_session_tick(&session,200+n*10));
     CHECK(gp_capture_session_read(&session,token,1200,out));
     for(i=0;i<4;i++)CHECK(session.capture.players[i].button_transitions==202);
     CHECK(gp_capture_session_read(&session,token,6100,out));
     CHECK(f.opens==opens+4&&f.live==4);
     CHECK(!gp_capture_session_tick(&session,11100)&&!f.live);
     CHECK(!gp_capture_session_read(&session,token,11101,out));
     CHECK(gp_capture_session_begin(&session,m,selected,wrong,12000)==GP_SNAPSHOT_OK);
     CHECK(!gp_capture_session_stop(&session,token));
     CHECK(gp_capture_session_stop(&session,wrong)&&!f.live);
     CHECK(gp_capture_session_begin(&session,m,selected,token,13000)==GP_SNAPSHOT_OK);
     CHECK(!gp_capture_session_tick(&session,12999)&&!f.live);
     fclose(out);}
    /* No malformed frame may enter the persistent counter path or be
     * followed by a fabricated recovery; another slot remains usable. */
    CHECK(gp_capture_begin(&c,m,selected)==GP_SNAPSHOT_OK);
    f.malformed=1;f.bad_kind=2;gp_capture_pump(&c);
    CHECK(c.players[0].status==GP_PLAYER_DISCONNECTED&&!c.players[0].frames&&!c.players[0].state.button_count);
    CHECK(c.players[1].status==GP_PLAYER_DISCONNECTED&&!c.players[1].frames&&!c.players[1].state.button_count);
    CHECK(c.players[2].status==GP_PLAYER_READY&&c.players[2].frames==2);
    f.malformed=f.bad_kind=0;gp_capture_pump(&c);
    CHECK(c.players[0].status==GP_PLAYER_DISCONNECTED&&c.players[1].status==GP_PLAYER_DISCONNECTED&&c.players[2].frames==4);
    gp_capture_end(&c);
    f.two_buttons=true;
    CHECK(gp_capture_begin(&c,m,selected)==GP_SNAPSHOT_OK);
    gp_capture_pump(&c);gp_capture_pump(&c);
    CHECK(c.players[0].button_count==2&&c.players[0].button_codes[1]==305);
    CHECK(c.players[0].presses[0]==2&&c.players[0].releases[0]==2&&c.players[0].presses[1]==1&&c.players[0].releases[1]==1);
    c.players[0].presses[0]=UINT32_MAX;c.players[0].button_transitions=UINT32_MAX;
    gp_capture_pump_ready(&c,1);
    CHECK(c.players[0].saturated&&c.players[0].presses[0]==UINT32_MAX&&c.players[0].releases[0]==3&&c.players[0].presses[1]==2);
    CHECK(c.players[1].presses[0]==2&&!c.players[1].saturated);
    gp_capture_end(&c);
    CHECK(f.opens==f.closes);gp_multiplayer_destroy(m);
    puts("Capture: 1.8 million independent frames, short presses, loss/resync, disconnect, saturation and cleanup passed");return 0;
}
