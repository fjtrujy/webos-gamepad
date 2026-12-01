#include "gamepad/game_input.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    gp_mapping mapping;
    gp_action_tracker actions;
    gp_motion_tracker motion;
    gp_touch_tracker touch;
} game_slot;
struct gp_game_input {gp_multiplayer *manager;game_slot slots[GP_PLAYER_COUNT];};

static bool valid_slot(const gp_game_input *g,unsigned player)
{return g&&player<GP_PLAYER_COUNT;}
static bool valid_kind(gp_auxiliary_kind kind)
{return kind==GP_AUX_MOTION||kind==GP_AUX_TOUCH;}
static void invalidate_aux(game_slot *s,gp_auxiliary_kind kind)
{
    if(kind==GP_AUX_MOTION)gp_motion_tracker_feed(&s->motion,NULL);
    else gp_touch_tracker_feed(&s->touch,NULL);
}
static void sync_slot(gp_game_input *g,unsigned player)
{
    game_slot *s=&g->slots[player];
    if(gp_multiplayer_status(g->manager,player)!=GP_PLAYER_READY&&s->actions.pending.ready)
        gp_action_tracker_feed(&s->actions,NULL);
    if(gp_multiplayer_aux_status(g->manager,player,GP_AUX_MOTION)!=GP_PLAYER_READY&&s->motion.pending.ready)
        invalidate_aux(s,GP_AUX_MOTION);
    if(gp_multiplayer_aux_status(g->manager,player,GP_AUX_TOUCH)!=GP_PLAYER_READY&&s->touch.pending.ready)
        invalidate_aux(s,GP_AUX_TOUCH);
}
static void sync_all(gp_game_input *g)
{unsigned i;for(i=0;i<GP_PLAYER_COUNT;i++)sync_slot(g,i);}

gp_game_input *gp_game_input_create(gp_multiplayer *manager)
{
    gp_game_input *g;unsigned i;
    if(!manager)return NULL;
    for(i=0;i<GP_PLAYER_COUNT;i++)if(gp_multiplayer_status(manager,i)!=GP_PLAYER_EMPTY)return NULL;
    g=calloc(1,sizeof *g);if(g)g->manager=manager;return g;
}
void gp_game_input_release(gp_game_input *g,unsigned player)
{
    game_slot *s;
    if(!valid_slot(g,player))return;
    s=&g->slots[player];
    if(gp_multiplayer_status(g->manager,player)!=GP_PLAYER_EMPTY)gp_action_tracker_feed(&s->actions,NULL);
    if(gp_multiplayer_aux_status(g->manager,player,GP_AUX_MOTION)!=GP_PLAYER_EMPTY)invalidate_aux(s,GP_AUX_MOTION);
    if(gp_multiplayer_aux_status(g->manager,player,GP_AUX_TOUCH)!=GP_PLAYER_EMPTY)invalidate_aux(s,GP_AUX_TOUCH);
    gp_multiplayer_release(g->manager,player);memset(&s->mapping,0,sizeof s->mapping);
}
void gp_game_input_destroy(gp_game_input *g)
{
    unsigned i;if(!g)return;
    for(i=0;i<GP_PLAYER_COUNT;i++)gp_game_input_release(g,i);
    free(g);
}
static gp_snapshot_result assign(gp_game_input *g,unsigned player,const gp_device *d,const gp_controller_profile *profile,const gp_session_profile *session,const gp_mapping *mapping,gp_mapping_template *suggested)
{
    gp_snapshot state;gp_mapped_state mapped;gp_snapshot_result rc;game_slot *s;
    gp_mapping candidate;gp_mapping_template kind=GP_TEMPLATE_NONE;
    if(suggested)*suggested=GP_TEMPLATE_NONE;
    if(!valid_slot(g,player)||!d||(!mapping&&!suggested)||gp_multiplayer_status(g->manager,player)!=GP_PLAYER_EMPTY)return GP_SNAPSHOT_INVALID;
    rc=gp_multiplayer_assign(g->manager,player,d);if(rc!=GP_SNAPSHOT_OK)return rc;
    s=&g->slots[player];
    if(!gp_multiplayer_snapshot(g->manager,player,&state))rc=GP_SNAPSHOT_IO;
    else {
        if(suggested){kind=gp_mapping_suggest(d,&state,&candidate);mapping=kind!=GP_TEMPLATE_NONE?&candidate:NULL;}
        if(!mapping||!(profile?gp_controller_profile_map(profile,d,&state,&mapped):session?gp_session_profile_map(session,d,&state,&mapped):gp_map_snapshot(mapping,&state,&mapped))||
           !gp_action_tracker_feed(&s->actions,&mapped))rc=GP_SNAPSHOT_INVALID;
    }
    if(rc!=GP_SNAPSHOT_OK){gp_game_input_release(g,player);return rc;}
    /* Identity and complete opening schema were checked by the owner.
     * Only the immutable logical mapping is needed on subsequent frames. */
    s->mapping=*mapping;if(suggested)*suggested=kind;return GP_SNAPSHOT_OK;
}
gp_snapshot_result gp_game_input_assign(gp_game_input *g,unsigned player,const gp_device *d,const gp_controller_profile *profile)
{return assign(g,player,d,profile,NULL,profile?&profile->controls.mapping:NULL,NULL);}
gp_snapshot_result gp_game_input_assign_mapping(gp_game_input *g,unsigned player,const gp_device *d,const gp_mapping *mapping)
{return assign(g,player,d,NULL,NULL,mapping,NULL);}
gp_snapshot_result gp_game_input_assign_session(gp_game_input *g,unsigned player,const gp_device *d,const gp_session_profile *session)
{return assign(g,player,d,NULL,session,session?&session->mapping:NULL,NULL);}
gp_snapshot_result gp_game_input_assign_suggested(gp_game_input *g,unsigned player,const gp_device *d,gp_mapping_template *suggested)
{return assign(g,player,d,NULL,NULL,NULL,suggested);}
gp_snapshot_result gp_game_input_aux_enable(gp_game_input *g,unsigned player,gp_auxiliary_kind kind)
{
    gp_player_status before;gp_snapshot_result rc;gp_auxiliary_sample sample;game_slot *s;
    if(!valid_slot(g,player)||!valid_kind(kind))return GP_SNAPSHOT_INVALID;
    before=gp_multiplayer_aux_status(g->manager,player,kind);s=&g->slots[player];
    rc=gp_multiplayer_aux_enable(g->manager,player,kind);sync_slot(g,player);
    if(rc!=GP_SNAPSHOT_OK||before==GP_PLAYER_READY||before==GP_PLAYER_INPUT_LOST)return rc;
    if(!gp_multiplayer_aux_snapshot(g->manager,player,kind,&sample)||
       !(kind==GP_AUX_MOTION?gp_motion_tracker_feed(&s->motion,&sample.state.motion):gp_touch_tracker_feed(&s->touch,&sample.state.touch))){
        gp_game_input_aux_disable(g,player,kind);return GP_SNAPSHOT_IO;
    }
    return GP_SNAPSHOT_OK;
}
void gp_game_input_aux_disable(gp_game_input *g,unsigned player,gp_auxiliary_kind kind)
{
    if(!valid_slot(g,player)||!valid_kind(kind))return;
    if(gp_multiplayer_aux_status(g->manager,player,kind)!=GP_PLAYER_EMPTY)invalidate_aux(&g->slots[player],kind);
    gp_multiplayer_aux_disable(g->manager,player,kind);
}
static void primary_frame(void *ctx,unsigned player,gp_player_status status,const gp_snapshot *state)
{
    gp_game_input *g=ctx;game_slot *s=&g->slots[player];gp_mapped_state mapped;
    if(status!=GP_PLAYER_READY||!gp_map_snapshot(&s->mapping,state,&mapped))gp_action_tracker_feed(&s->actions,NULL);
    else gp_action_tracker_feed(&s->actions,&mapped);
}
static void aux_frame(void *ctx,unsigned player,gp_auxiliary_kind kind,gp_player_status status,const gp_auxiliary_sample *sample)
{
    game_slot *s=&((gp_game_input *)ctx)->slots[player];
    if(status!=GP_PLAYER_READY||!sample)invalidate_aux(s,kind);
    else if(kind==GP_AUX_MOTION)gp_motion_tracker_feed(&s->motion,&sample->state.motion);
    else gp_touch_tracker_feed(&s->touch,&sample->state.touch);
}
void gp_game_input_suspend(gp_game_input *g)
{if(g){gp_multiplayer_suspend(g->manager,primary_frame,g);sync_all(g);}}
bool gp_game_input_reconcile(gp_game_input *g,const gp_device *devices,size_t count)
{
    if(!g)return false;
    if(!gp_multiplayer_reconcile(g->manager,devices,count,primary_frame,g)){gp_game_input_suspend(g);return false;}
    sync_all(g);return true;
}
int gp_game_input_wait(const gp_game_input *g,int timeout,gp_multiplayer_ready *out)
{return gp_multiplayer_wait(g?g->manager:NULL,timeout,out);}
gp_multiplayer_ready gp_game_input_lost(const gp_game_input *g)
{return gp_multiplayer_lost(g?g->manager:NULL);}
void gp_game_input_pump_ready(gp_game_input *g,gp_multiplayer_ready masks)
{
    if(!g)return;
    gp_multiplayer_pump_ready(g->manager,masks.primary,primary_frame,g);sync_all(g);
    gp_multiplayer_aux_pump_ready(g->manager,masks.auxiliary,aux_frame,g);sync_all(g);
}
void gp_game_input_pump(gp_game_input *g)
{gp_game_input_pump_ready(g,(gp_multiplayer_ready){(1u<<GP_PLAYER_COUNT)-1u,(1u<<GP_PLAYER_AUX_COUNT)-1u});}
bool gp_game_input_take(gp_game_input *g,unsigned player,gp_game_frame *out)
{
    game_slot *s;
    if(!out)return false;
    memset(out,0,sizeof *out);if(!valid_slot(g,player))return false;
    sync_slot(g,player);s=&g->slots[player];
    out->primary_status=gp_multiplayer_status(g->manager,player);
    out->motion_status=gp_multiplayer_aux_status(g->manager,player,GP_AUX_MOTION);
    out->touch_status=gp_multiplayer_aux_status(g->manager,player,GP_AUX_TOUCH);
    return gp_action_tracker_take(&s->actions,&out->actions)&&gp_motion_tracker_take(&s->motion,&out->motion)&&gp_touch_tracker_take(&s->touch,&out->touch);
}
