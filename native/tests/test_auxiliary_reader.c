#include "auxiliary_reader_internal.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
#define ABS(c,v) ((gp_event){GP_EV_ABS,c,v})
#define REPORT ((gp_event){GP_EV_SYN,GP_SYN_REPORT,0})
#define DROPPED ((gp_event){GP_EV_SYN,GP_SYN_DROPPED,0})
typedef struct {
    gp_event events[512];size_t count,offset;
    gp_auxiliary_sample fresh,last;
    unsigned frames,losses,resyncs,reads;
    gp_snapshot_result rc;
    bool fail;
} fixture;
static int read_events(void *ctx,gp_event *out,size_t cap)
{
    fixture *f=ctx;size_t n=f->count-f->offset;
    if(f->fail)return -1;
    if(n>cap)n=cap;
    memcpy(out,f->events+f->offset,n*sizeof *out);f->offset+=n;return (int)n;
}
static gp_snapshot_result snapshot(void *ctx,gp_auxiliary_sample *out)
{
    fixture *f=ctx;
    CHECK(f->count==f->offset);f->reads++;*out=f->fresh;return f->rc;
}
static void notify(void *ctx,gp_event_result kind,const gp_auxiliary_sample *s)
{
    fixture *f=ctx;
    if(kind==GP_EVENT_LOST){CHECK(!s);f->losses++;return;}
    CHECK(s&&s->kind==f->fresh.kind);f->last=*s;
    if(kind==GP_EVENT_FRAME)f->frames++;
    else {CHECK(kind==GP_EVENT_RESYNC_REQUIRED);f->resyncs++;}
}
static void push(fixture *f,gp_event e)
{CHECK(f->count<512);f->events[f->count++]=e;}
static void reset(fixture *f){f->count=f->offset=0;}
static gp_snapshot_result pump(gp_auxiliary_decoder *d,fixture *f)
{return gp_auxiliary_pump(d,read_events,snapshot,f,notify,f);}
static void exercise(gp_auxiliary_kind kind)
{
    gp_auxiliary_decoder d;gp_auxiliary_sample out;
    fixture f={0};unsigned i;
    f.fresh.kind=kind;
    if(kind==GP_AUX_MOTION){
        f.fresh.state.motion.mask=63;
        for(i=0;i<6;i++)f.fresh.state.motion.axes[i]=(gp_motion_axis){0,-100,100,10};
    }else{
        f.fresh.state.touch=(gp_touch_state){.slots=2,.xmax=1919,.ymax=1079};
        f.fresh.state.touch.contacts[0].tracking_id=f.fresh.state.touch.contacts[1].tracking_id=-1;
    }
    CHECK(gp_auxiliary_decoder_init(&d,&f.fresh));
    if(kind==GP_AUX_MOTION)push(&f,ABS(0,20));
    else {push(&f,ABS(GP_TOUCH_TRACKING,5));push(&f,ABS(GP_TOUCH_X,20));push(&f,ABS(GP_TOUCH_Y,30));}
    CHECK(pump(&d,&f)==GP_SNAPSHOT_OK&&!f.frames&&gp_auxiliary_decoder_snapshot(&d,&out));
    if(kind==GP_AUX_MOTION)CHECK(out.state.motion.axes[0].value==0);
    else CHECK(out.state.touch.contacts[0].tracking_id==-1);
    push(&f,REPORT);CHECK(pump(&d,&f)==GP_SNAPSHOT_OK&&f.frames==1);
    if(kind==GP_AUX_MOTION)CHECK(f.last.state.motion.axes[0].value==20);
    else CHECK(f.last.state.touch.contacts[0].tracking_id==5);
    reset(&f);push(&f,DROPPED);
    CHECK(pump(&d,&f)==GP_SNAPSHOT_OK&&f.losses==1&&!f.reads);
    CHECK(!gp_auxiliary_decoder_snapshot(&d,&out)&&!out.kind);
    reset(&f);push(&f,REPORT);
    for(i=1;i<256;i++)push(&f,ABS(0,99));
    CHECK(pump(&d,&f)==GP_SNAPSHOT_OK&&f.offset==256&&!f.reads);
    CHECK(!gp_auxiliary_decoder_snapshot(&d,&out));
    CHECK(pump(&d,&f)==GP_SNAPSHOT_OK&&f.reads==1&&f.resyncs==1&&f.frames==1);
    CHECK(gp_auxiliary_decoder_snapshot(&d,&out));
    if(kind==GP_AUX_MOTION)CHECK(out.state.motion.axes[0].value==0);
    else CHECK(out.state.touch.contacts[0].tracking_id==-1);
    reset(&f);push(&f,DROPPED);push(&f,REPORT);
    if(kind==GP_AUX_MOTION)f.fresh.state.motion.axes[0].resolution++;
    else f.fresh.state.touch.xmax--;
    CHECK(pump(&d,&f)==GP_SNAPSHOT_GONE&&!gp_auxiliary_decoder_snapshot(&d,&out));
    CHECK(pump(&d,&f)==GP_SNAPSHOT_INVALID);
    CHECK(gp_auxiliary_decoder_init(&d,&f.fresh));
    reset(&f);push(&f,DROPPED);push(&f,REPORT);f.rc=GP_SNAPSHOT_PERMISSION;
    CHECK(pump(&d,&f)==GP_SNAPSHOT_PERMISSION&&!gp_auxiliary_decoder_snapshot(&d,&out));
    CHECK(gp_auxiliary_decoder_init(&d,&f.fresh));f.fail=true;
    CHECK(pump(&d,&f)==GP_SNAPSHOT_GONE&&!gp_auxiliary_decoder_snapshot(&d,&out));
}
int main(void)
{
    exercise(GP_AUX_MOTION);exercise(GP_AUX_TOUCH);
    puts("Auxiliary reader: partial frames, bounded loss drain, rebaseline, schema and I/O failures passed");
    return 0;
}
