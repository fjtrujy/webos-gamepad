#ifndef GP_BROKER_PILOT_LAB_H
#define GP_BROKER_PILOT_LAB_H
#include "feedback_pilot.h"
typedef struct {
    gp_feedback_pilot pilot;
    bool opened,motor;
    uint8_t leds;
} gp_broker_pilot_lab;
bool gp_pilot_lab_active(const gp_broker_pilot_lab *);
int gp_pilot_lab_dispatch(gp_broker_pilot_lab *,int,char **,FILE *,
    int64_t limit,int64_t (*clock)(void *),bool (*nonce)(void *,char [33]));
#endif
