#ifndef GP_DS3_BT_SESSION_H
#define GP_DS3_BT_SESSION_H
#include "ds3_bt_recovery.h"

/* Private single-use operator session. Startup pinning is separate from
 * manager consent. The client cannot choose a different target or report. */
typedef struct {
    bool armed;
    gp_ds3_bt_candidate pinned;
    gp_ds3_bt_recovery recovery;
    char token[33];
} gp_ds3_bt_session;

bool gp_ds3_bt_session_arm(gp_ds3_bt_session *,const gp_ds3_bt_candidate *);
bool gp_ds3_bt_session_available(const gp_ds3_bt_session *,const gp_ds3_bt_candidate *,size_t);
bool gp_ds3_bt_session_prepare(gp_ds3_bt_session *,const gp_ds3_bt_io *,const char *address,const char *instance,const char *nonce);
bool gp_ds3_bt_session_confirm(gp_ds3_bt_session *,const gp_ds3_bt_io *,const char *token,bool confirmed,bool scope);
bool gp_ds3_bt_session_verify(gp_ds3_bt_session *,const gp_ds3_bt_io *,const char *token);
bool gp_ds3_bt_session_cancel(gp_ds3_bt_session *,const char *token);
void gp_ds3_bt_session_invalidate(gp_ds3_bt_session *);
bool gp_ds3_bt_session_json(const gp_ds3_bt_session *,FILE *);
#endif
