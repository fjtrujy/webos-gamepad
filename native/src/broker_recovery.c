#include "broker_recovery.h"

static bool valid_io(const gp_broker_recovery_io *io)
{
    return io&&io->inspect&&io->observe&&io->activate&&io->clock;
}

gp_snapshot_result gp_broker_recovery_inspect(gp_broker_consent *s,
    const gp_broker_recovery_io *io,const gp_device *d,gp_xinput_session_info *info)
{
    gp_snapshot_result rc;
    gp_broker_consent_clear(s);
    if(!s||!valid_io(io)||!d||!info)return GP_SNAPSHOT_INVALID;
    rc=io->inspect(io->context,d,info);
    if(rc==GP_SNAPSHOT_OK)
        (void)gp_broker_consent_inspect(s,d,info,io->clock(io->context));
    return rc;
}

gp_snapshot_result gp_broker_recovery_observe(gp_broker_consent *s,
    const gp_broker_recovery_io *io,const gp_device *d,gp_observation *o)
{
    gp_snapshot_result rc;
    gp_xinput_session_info before,after;
    bool tracking;
    if(!s||!valid_io(io)||!d||!o){gp_broker_consent_clear(s);return GP_SNAPSHOT_INVALID;}
    tracking=s->pending&&gp_device_matches(&s->device,d);
    if(!tracking)gp_broker_consent_clear(s);
    if(tracking&&io->inspect(io->context,d,&before)!=GP_SNAPSHOT_OK){
        tracking=false;gp_broker_consent_clear(s);
    }
    rc=io->observe(io->context,d,o);
    if(rc!=GP_SNAPSHOT_OK){gp_broker_consent_clear(s);return rc;}
    if(tracking){
        if(io->inspect(io->context,d,&after)!=GP_SNAPSHOT_OK||
           before.attempted||after.attempted||
           !gp_broker_consent_observe(s,d,&before,o,io->clock(io->context))||
           !gp_broker_consent_observe(s,d,&after,o,io->clock(io->context)))
            gp_broker_consent_clear(s);
    }
    return GP_SNAPSHOT_OK;
}

gp_snapshot_result gp_broker_recovery_activate(gp_broker_consent *s,
    const gp_broker_recovery_io *io,const gp_device *d,const char *instance,
    bool confirmed,bool actuated,gp_xinput_init_result *result)
{
    gp_broker_consent saved;
    gp_xinput_session_info info;
    gp_observation observation;
    gp_snapshot_result rc;
    if(result)*result=GP_XINPUT_INIT_CONFIRMATION_REQUIRED;
    if(!s||!valid_io(io)||!d||!instance||!result){gp_broker_consent_clear(s);return GP_SNAPSHOT_INVALID;}
    /* One consent per request, regardless of failure or disconnect. */
    saved=*s;gp_broker_consent_clear(s);
    if(!saved.pending||!saved.quiet||!confirmed||!actuated)return GP_SNAPSHOT_INVALID;
    rc=io->inspect(io->context,d,&info);
    if(rc!=GP_SNAPSHOT_OK)return rc;
    if(info.attempted){*result=GP_XINPUT_INIT_ALREADY_ATTEMPTED;return GP_SNAPSHOT_OK;}
    /* Validate the original age BEFORE taking another observation. */
    {
        gp_broker_consent check=saved;
        if(!gp_broker_consent_consume(&check,d,&info,instance,confirmed,actuated,io->clock(io->context)))
            return GP_SNAPSHOT_INVALID;
    }
    rc=gp_broker_recovery_observe(&saved,io,d,&observation);
    if(rc!=GP_SNAPSHOT_OK)return rc;
    rc=io->inspect(io->context,d,&info);
    if(rc!=GP_SNAPSHOT_OK)return rc;
    if(!gp_broker_consent_consume(&saved,d,&info,instance,confirmed,actuated,io->clock(io->context)))
        return GP_SNAPSHOT_INVALID;
    /* Native adapter independently revalidates the instance and reserves
     * the attempt in its volatile ledger before the one fixed query. */
    return io->activate(io->context,d,instance,result);
}
