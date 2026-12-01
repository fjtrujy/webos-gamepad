#ifndef GP_LED_OWNER_H
#define GP_LED_OWNER_H
#include "gamepad/feedback_session.h"

typedef struct {
    void *context;
    bool (*check)(void *);
    bool (*read)(void *,unsigned,bool *);
    bool (*write)(void *,unsigned,bool);
} gp_led_io;
typedef struct {
    gp_led_io io;
    uint8_t expected;
    bool opened,blocked,identity_lost;
} gp_led_owner;
bool gp_led_owner_open(gp_led_owner *,const gp_led_io *,uint8_t verified_mask);
bool gp_led_owner_check(void *);
bool gp_led_owner_read(void *,uint8_t *);
bool gp_led_owner_set(void *,uint8_t);
#endif
