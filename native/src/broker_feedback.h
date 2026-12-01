#ifndef GP_BROKER_FEEDBACK_H
#define GP_BROKER_FEEDBACK_H
#include "gamepad/feedback_session.h"
#include <stdint.h>
#define GP_FEEDBACK_FIXTURES 4
#define GP_FEEDBACK_LEASE_MS 5000
typedef struct {
    bool connected,rumble;
    uint8_t leds;
    uint16_t strong,weak;
    unsigned duration;
} gp_feedback_fixture;
typedef struct {
    char token[33];
    int64_t deadline,last_ms;
    gp_feedback_fixture fixtures[GP_FEEDBACK_FIXTURES];
    gp_feedback_session sessions[GP_FEEDBACK_FIXTURES];
} gp_broker_feedback;
bool gp_broker_feedback_active(const gp_broker_feedback *);
void gp_broker_feedback_close(gp_broker_feedback *);
bool gp_broker_feedback_tick(gp_broker_feedback *,int64_t);
bool gp_broker_feedback_start(gp_broker_feedback *,const char *,int64_t);
bool gp_broker_feedback_access(gp_broker_feedback *,const char *,int64_t);
gp_feedback_result gp_broker_feedback_pulse(gp_broker_feedback *,unsigned,unsigned,unsigned,unsigned,bool,int64_t);
gp_feedback_result gp_broker_feedback_player(gp_broker_feedback *,unsigned,unsigned,bool);
gp_feedback_result gp_broker_feedback_disconnect(gp_broker_feedback *,unsigned);
bool gp_broker_feedback_json(const gp_broker_feedback *,FILE *);
#endif
