#include "ds3_bt_webos.h"
#include <string.h>
#include <unistd.h>

/* This executable only exposes a read-only preparation probe. The actual
 * recovery adapter is linked for validation, but no CLI mutation or IPC
 * command is available. The next integration must own explicit consent. */
int main(int argc,char **argv)
{
    gp_ds3_bt_webos context={0};gp_ds3_bt_io io;
    gp_ds3_bt_candidate candidates[GP_DS3_BT_MAX];gp_ds3_bt_recovery transaction={0};
    size_t count=0;int64_t now;
    if(argc!=2||(strcmp(argv[1],"--inspect")&&strcmp(argv[1],"--inspect-system-transport"))||geteuid()!=0){
        fputs("Usage: gamepad-ds3-bt-pilot --inspect | --inspect-system-transport (read-only, root operator)\n",stderr);return 2;
    }
    now=gp_ds3_bt_webos_clock(NULL);if(now<0)return 1;
    context.deadline_ms=now+2000;context.operator_transport=!strcmp(argv[1],"--inspect-system-transport");io=gp_ds3_bt_webos_io(&context);
    if(io.scan(io.context,candidates,GP_DS3_BT_MAX,&count)!=GP_OK||count!=1){
        puts("{\"returnValue\":false,\"reason\":\"missing-or-ambiguous\",\"writeEnabled\":false}");return 1;
    }
    if(gp_ds3_bt_prepare(&transaction,&io,&candidates[0].physical)!=GP_DS3_BT_PREPARED||
       !gp_ds3_bt_same(candidates,&transaction.selected)){
        printf("{\"returnValue\":false,\"reason\":\"%s\",\"lunaError\":%d,\"writeEnabled\":false}\n",context.failure?context.failure:"not-eligible",context.luna_error);return 1;
    }
    /* No ledger reservation, no binding or report. Only preparation. */
    return gp_ds3_bt_status_json(stdout,&transaction.selected,1)?0:1;
}
