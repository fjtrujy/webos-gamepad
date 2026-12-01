#include "gamepad/mapping.h"
#include "gamepad/event_reader.h"
#include "gamepad/multiplayer.h"
#include "gamepad/auxiliary_stream.h"
#include "gamepad/linux_auxiliary.h"
#include "gamepad/action_tracker.h"
#include "gamepad/auxiliary_mapping.h"
#include "gamepad/auxiliary_tracker.h"
#include "gamepad/game_input.h"
#include "gamepad/mapping_template.h"

/* External SDK consumer smoke test; requires no input devices. */
int main(void)
{
    gp_snapshot initial = {0}, current;
    gp_event_stream stream;
    gp_mapping map = {0};
    gp_mapped_state result;
    gp_linux_event_reader *reader = NULL;
    gp_multiplayer *players;
    if (!gp_snapshot_add_button(&initial, 304, false) ||
        !gp_event_stream_init(&stream, &initial)) return 1;
    if(gp_mapping_suggest(NULL,&initial,&map)!=GP_TEMPLATE_NONE||map.button_count)return 20;
    map.button_count = 1;
    map.buttons[0] = (gp_button_binding){304, GP_SOUTH};
    gp_event_stream_feed(&stream, (gp_event){GP_EV_KEY,304,1});
    gp_event_stream_feed(&stream, (gp_event){GP_EV_SYN,GP_SYN_REPORT,0});
    if (!gp_event_stream_snapshot(&stream, &current) ||
        !gp_map_snapshot(&map, &current, &result) ||
        result.buttons_pressed != (UINT32_C(1) << GP_SOUTH)) return 2;
    /* Link the platform adapter without opening an actual device. */
    if (gp_linux_event_fd(reader) != -1) return 3;
    gp_linux_event_close(reader);
    players = gp_multiplayer_create();
    if (!players) return 4;
    if (gp_multiplayer_status(players, 0) != GP_PLAYER_EMPTY ||
        gp_multiplayer_fd(players, 0) != -1) return 5;
    {
        gp_game_input *input=gp_game_input_create(players);
        gp_game_frame frame;
        gp_multiplayer_ready ready;
        if(!input||!gp_game_input_take(input,0,&frame)||frame.primary_status!=GP_PLAYER_EMPTY||frame.actions.ready)return 18;
        if(gp_game_input_wait(input,0,&ready)!=0||ready.primary||ready.auxiliary)return 19;
        gp_game_input_pump(input);
        gp_game_input_destroy(input);
    }
    gp_multiplayer_destroy(players);
    players = gp_multiplayer_create_with_auxiliary();
    if (!players) return 12;
    if (gp_multiplayer_aux_status(players, 0, GP_AUX_MOTION) != GP_PLAYER_EMPTY ||
        gp_multiplayer_aux_fd(players, 0, GP_AUX_TOUCH) != -1 ||
        gp_multiplayer_aux_enable(players, 0, GP_AUX_MOTION) != GP_SNAPSHOT_GONE) return 13;
    {
        gp_multiplayer_ready ready;
        if(gp_multiplayer_wait(players,0,&ready)!=0||ready.primary||ready.auxiliary)return 14;
        ready=gp_multiplayer_lost(players);if(ready.primary||ready.auxiliary)return 15;
    }
    gp_multiplayer_destroy(players);
    {
        gp_touch_stream touch;
        gp_touch_state state={.slots=1,.xmin=0,.xmax=1919,.ymin=0,.ymax=1079};
        gp_motion_state motion;
        gp_normalized_touch normalized;
        gp_linux_auxiliary_reader *aux=NULL;
        gp_auxiliary_sample aux_sample;
        gp_action_tracker tracker={0};
        gp_action_frame frame;
        gp_touch_tracker touch_tracker={0};
        gp_touch_frame touch_frame;
        gp_motion_tracker motion_tracker={0};
        gp_motion_frame motion_frame;
        state.contacts[0].tracking_id=-1;
        if(gp_linux_motion_snapshot(NULL,&motion)!=GP_SNAPSHOT_UNSUPPORTED||motion.mask)return 8;
        if(gp_linux_auxiliary_open(NULL,GP_AUX_MOTION,&aux)!=GP_SNAPSHOT_UNSUPPORTED||aux)return 9;
        if(gp_linux_auxiliary_fd(aux)!=-1||gp_linux_auxiliary_snapshot(aux,&aux_sample)||aux_sample.kind)return 10;
        gp_linux_auxiliary_close(aux);
        if(!gp_touch_init(&touch,&state)||!gp_touch_snapshot(&touch,&state))return 6;
        if(!gp_normalize_touch(&state,&normalized)||normalized.slots!=1||normalized.active)return 11;
        if(!gp_touch_tracker_feed(&touch_tracker,&state)||
           !gp_touch_tracker_take(&touch_tracker,&touch_frame)||!touch_frame.ready)return 16;
        if(gp_motion_tracker_feed(&motion_tracker,NULL)||
           !gp_motion_tracker_take(&motion_tracker,&motion_frame)||
           motion_frame.ready||!motion_frame.discontinuity)return 17;
        if(!gp_action_tracker_feed(&tracker,&result)||!gp_action_tracker_take(&tracker,&frame)||!frame.ready)return 7;
    }
    return 0;
}
