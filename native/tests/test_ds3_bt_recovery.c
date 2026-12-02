#include "ds3_bt_recovery.h"
#include "ds3_bt_session.h"
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);} }while(0)
static const char instance[]="0005:054C:0268.0002";
static const char uevent[]="HID_ID=0005:0000054C:00000268\nHID_NAME=MTK HID\n"
    "HID_PHYS=02:11:22:33:44:55\nHID_UNIQ=55:44:33:22:11:02\n"
    "MODALIAS=hid:b0005g0000v0000054Cp00000268\n";
static const gp_bt_address selected={{2,0x11,0x22,0x33,0x44,0x55}};

static bool parse(const char *text,const char *name,gp_ds3_bt_driver driver,gp_ds3_bt_candidate *c)
{
    FILE *f=tmpfile();bool ok;
    CHECK(f);CHECK(fputs(text,f)>=0);rewind(f);
    ok=gp_ds3_bt_parse(f,name,driver,1,7,c);fclose(f);return ok;
}
typedef struct {
    gp_ds3_bt_candidate c,second;
    int64_t now;
    size_t count;
    unsigned scans,reservations,binds,activations,verifications;
    bool connected,active,scan_error,bind_error,activate_error,verify_error,pressed;
    bool replace_on_bind,disconnect_on_bind,cancel_on_bind,replace_on_verify,expire_on_verify;
    bool scan_error_on_verify,disconnect_on_verify,cancel_on_scan,expire_on_scan;
    bool reserved,deny_reservation,replace_on_reserve,cancel_on_reserve,distinct_second;
} fixture;
static gp_result scan(void *ctx,gp_ds3_bt_candidate *out,size_t cap,size_t *count)
{
    fixture *f=ctx;++f->scans;
    if(f->cancel_on_scan)f->active=false;
    if(f->expire_on_scan)f->now+=GP_DS3_BT_CONSENT_MS+1;
    if(f->scan_error)return GP_IO_ERROR;
    CHECK(f->count<=cap);*count=f->count;
    for(size_t i=0;i<f->count;i++)out[i]=i&&f->distinct_second?f->second:f->c;
    return GP_OK;
}
static bool connected(void *ctx,const gp_bt_address *a)
{fixture *f=ctx;CHECK(!memcmp(a->bytes,selected.bytes,6));return f->connected;}
static bool active(void *ctx){return ((fixture *)ctx)->active;}
static int64_t clock_ms(void *ctx){return ((fixture *)ctx)->now;}
static bool reserve_attempt(void *ctx,const gp_ds3_bt_candidate *c)
{
    fixture *f=ctx;CHECK(gp_ds3_bt_same(c,&f->c));CHECK(!f->binds&&!f->activations);
    ++f->reservations;
    if(f->reserved||f->deny_reservation)return false;
    f->reserved=true;
    if(f->replace_on_reserve)++f->c.inode;
    if(f->cancel_on_reserve)f->active=false;
    return true;
}
static bool bind_generic(void *ctx,const gp_ds3_bt_candidate *c)
{
    fixture *f=ctx;CHECK(gp_ds3_bt_same(c,&f->c));CHECK(c->driver==GP_DS3_BT_UNBOUND);
    CHECK(f->reserved&&f->reservations==1);
    CHECK(f->binds++==0);if(f->bind_error)return false;
    f->c.driver=GP_DS3_BT_GENERIC;
    if(f->replace_on_bind)++f->c.inode;
    if(f->disconnect_on_bind)f->connected=false;
    if(f->cancel_on_bind)f->active=false;
    return true;
}
static bool activate(void *ctx,const gp_ds3_bt_candidate *c,const uint8_t *report,size_t size)
{
    static const uint8_t expected[]={0xf4,0x42,3,0,0};fixture *f=ctx;
    CHECK(gp_ds3_bt_same(c,&f->c));CHECK(c->driver==GP_DS3_BT_GENERIC);
    CHECK(size==sizeof expected&&!memcmp(report,expected,size));CHECK(f->activations++==0);
    return !f->activate_error;
}
static bool verify(void *ctx,const gp_ds3_bt_candidate *c,bool *pressed)
{
    fixture *f=ctx;CHECK(gp_ds3_bt_same(c,&f->c));++f->verifications;
    if(f->replace_on_verify)++f->c.inode;
    if(f->expire_on_verify)f->now+=GP_DS3_BT_CONSENT_MS+1;
    if(f->scan_error_on_verify)f->scan_error=true;
    if(f->disconnect_on_verify)f->connected=false;
    *pressed=f->pressed;return !f->verify_error;
}
static void reset(fixture *f,gp_ds3_bt_recovery *r)
{
    memset(f,0,sizeof *f);memset(r,0,sizeof *r);
    CHECK(parse(uevent,instance,GP_DS3_BT_UNBOUND,&f->c));
    f->now=1000;f->count=1;f->connected=f->active=true;
}
static void prepared(fixture *f,gp_ds3_bt_recovery *r,const gp_ds3_bt_io *io)
{reset(f,r);CHECK(gp_ds3_bt_prepare(r,io,&selected)==GP_DS3_BT_PREPARED);CHECK(!f->binds&&!f->activations);}

static void two_controllers(fixture *f,gp_ds3_bt_recovery *r)
{
    reset(f,r);f->c.driver=GP_DS3_BT_GENERIC;f->second=f->c;
    strcpy(f->second.instance,"0005:054C:0268.0003");
    f->second.physical.bytes[5]=0x66;f->second.unique.bytes[0]=0x66;
    f->second.inode++;f->count=2;f->distinct_second=true;
}

static void input_evidence(void)
{
    gp_ds3_bt_candidate c;gp_device rows[2]={{0}},out;
    gp_capture_player p={0};bool pressed=true;
    CHECK(parse(uevent,instance,GP_DS3_BT_GENERIC,&c));
    rows[0]=(gp_device){.bus=5,.vendor=0x054c,.product=0x0268,.version=0x0100,
        .name="MTK HID",.physical="02:11:22:33:44:55",.unique="55:44:33:22:11:02",
        .sysfs="/devices/virtual/misc/uhid/0005:054C:0268.0002/input/input8",
        .event="event6",.joystick="js3"};
    CHECK(gp_ds3_bt_match_input(&c,rows,1,&out)&&gp_device_matches(&rows[0],&out));
    rows[1]=rows[0];CHECK(!gp_ds3_bt_match_input(&c,rows,2,&out));
    strcpy(rows[1].event,"event7");strcpy(rows[1].sysfs,"/devices/virtual/misc/uhid/0005:054C:0268.0003/input/input9");
    CHECK(!gp_ds3_bt_match_input(&c,rows,2,&out));
    strcpy(rows[1].physical,"02:11:22:33:44:66");strcpy(rows[1].unique,"66:44:33:22:11:02");
    CHECK(gp_ds3_bt_match_input(&c,rows,2,&out));
    strcpy(rows[1].event,"event6");CHECK(!gp_ds3_bt_match_input(&c,rows,2,&out));
    strcpy(rows[0].unique,"02:11:22:33:44:55");CHECK(!gp_ds3_bt_match_input(&c,rows,1,&out));
    strcpy(rows[0].unique,"55:44:33:22:11:02");
    c.driver=GP_DS3_BT_UNBOUND;CHECK(!gp_ds3_bt_match_input(&c,rows,1,&out));c.driver=GP_DS3_BT_GENERIC;
    strcat(rows[0].sysfs,"/extra");CHECK(!gp_ds3_bt_match_input(&c,rows,1,&out));
    p.status=GP_PLAYER_READY;p.button_count=16;
    for(unsigned i=0;i<16;i++){
        p.button_codes[i]=(uint16_t)(288+i);
        CHECK(gp_snapshot_add_button(&p.state,288+i,i==0));
    }
    /* Baseline held button, release alone and axis activity are not proof. */
    p.changed_frames=10;p.releases[1]=1;
    CHECK(gp_ds3_bt_press_evidence(&p,&pressed)&&!pressed);
    /* A complete press/release between snapshots remains proof. */
    p.presses[2]=p.releases[2]=1;
    CHECK(gp_ds3_bt_press_evidence(&p,&pressed)&&pressed);
    p.lost=1;CHECK(!gp_ds3_bt_press_evidence(&p,&pressed)&&!pressed);p.lost=0;
    p.saturated=true;CHECK(!gp_ds3_bt_press_evidence(&p,&pressed));p.saturated=false;
    p.status=GP_PLAYER_DISCONNECTED;CHECK(!gp_ds3_bt_press_evidence(&p,&pressed));p.status=GP_PLAYER_READY;
    p.button_codes[0]=304;CHECK(!gp_ds3_bt_press_evidence(&p,&pressed));
}

int main(void)
{
    gp_ds3_bt_candidate c,d;gp_ds3_bt_recovery r;fixture f;
    gp_ds3_bt_io io={&f,scan,connected,active,clock_ms,reserve_attempt,bind_generic,activate,verify};
    char duplicate[512];
    {
        const char *token="0123456789abcdef0123456789abcdef",*addr="02:11:22:33:44:55";
        gp_ds3_bt_session session={0};
        reset(&f,&r);
        CHECK(gp_ds3_bt_session_arm(&session,&f.c));
        CHECK(gp_ds3_bt_session_available(&session,&f.c,1));
        CHECK(!gp_ds3_bt_session_available(&session,&f.c,2));
        CHECK(!gp_ds3_bt_session_prepare(&session,&io,"02:11:22:33:44:56",instance,token));
        CHECK(!gp_ds3_bt_session_prepare(&session,&io,addr,"0005:054C:0268.0003",token));
        CHECK(!gp_ds3_bt_session_prepare(&session,&io,addr,instance,"bad"));
        CHECK(gp_ds3_bt_session_prepare(&session,&io,addr,instance,token));
        CHECK(!gp_ds3_bt_session_available(&session,&f.c,1));
        CHECK(!f.reservations&&!f.binds&&!f.activations);
        CHECK(!gp_ds3_bt_session_verify(&session,&io,token));
        CHECK(!gp_ds3_bt_session_confirm(&session,&io,"ffffffffffffffffffffffffffffffff",true,true));
        CHECK(gp_ds3_bt_session_confirm(&session,&io,token,true,true));
        CHECK(session.recovery.stage==GP_DS3_BT_AWAIT_INPUT&&f.binds==1&&f.activations==1);
        CHECK(!gp_ds3_bt_session_confirm(&session,&io,token,true,true));
        CHECK(gp_ds3_bt_session_verify(&session,&io,token)&&session.recovery.stage==GP_DS3_BT_AWAIT_INPUT);
        f.pressed=true;
        CHECK(gp_ds3_bt_session_verify(&session,&io,token)&&session.recovery.stage==GP_DS3_BT_READY);
        CHECK(!gp_ds3_bt_session_verify(&session,&io,token));
        CHECK(!gp_ds3_bt_session_cancel(&session,token));
        CHECK(!gp_ds3_bt_session_prepare(&session,&io,addr,instance,token));
        {FILE *out=tmpfile();char json[512];CHECK(out);CHECK(gp_ds3_bt_session_json(&session,out));rewind(out);
         CHECK(fgets(json,sizeof json,out)&&strstr(json,"\"phase\":\"ready\"")&&strstr(json,"\"physicalVerified\":true"));fclose(out);}
        memset(&session,0,sizeof session);reset(&f,&r);
        CHECK(gp_ds3_bt_session_arm(&session,&f.c));f.c.inode++;
        CHECK(!gp_ds3_bt_session_prepare(&session,&io,addr,instance,token)&&session.recovery.stage==GP_DS3_BT_CHANGED);
        CHECK(!f.reservations&&!f.binds);
        memset(&session,0,sizeof session);reset(&f,&r);
        CHECK(gp_ds3_bt_session_arm(&session,&f.c));CHECK(gp_ds3_bt_session_prepare(&session,&io,addr,instance,token));
        CHECK(gp_ds3_bt_session_cancel(&session,token));CHECK(!gp_ds3_bt_session_confirm(&session,&io,token,true,true));
        CHECK(!f.reservations&&!f.binds);
    }
    input_evidence();
    CHECK(parse(uevent,instance,GP_DS3_BT_UNBOUND,&c));
    {FILE *out=tmpfile();char json[512];CHECK(out);
     CHECK(gp_ds3_bt_status_json(out,&c,1));rewind(out);CHECK(fgets(json,sizeof json,out));
     CHECK(!strcmp(json,"{\"returnValue\":true,\"writeEnabled\":false,\"candidates\":[{\"instance\":\"0005:054C:0268.0002\",\"address\":\"02:11:22:33:44:55\",\"driver\":\"unbound\"}]}\n"));fclose(out);}
    CHECK(!memcmp(c.physical.bytes,selected.bytes,6)&&c.unique.bytes[0]==0x55);
    CHECK(parse(uevent,instance,GP_DS3_BT_GENERIC,&d));CHECK(gp_ds3_bt_same(&c,&d));
    d.inode++;CHECK(!gp_ds3_bt_same(&c,&d));
    CHECK(!gp_ds3_bt_instance("0003:054C:0268.0002"));
    CHECK(!gp_ds3_bt_instance("0005:054C:0268.0002/../x"));
    CHECK(!gp_ds3_bt_instance("0005:054C:0268.000Z"));
    CHECK(!gp_ds3_bt_instance("0005:054C:0268.1"));
    CHECK(!parse(uevent,"0005:054C:0268.0002/",GP_DS3_BT_UNBOUND,&d));
    snprintf(duplicate,sizeof duplicate,"%sHID_PHYS=02:11:22:33:44:55\n",uevent);
    CHECK(!parse(duplicate,instance,GP_DS3_BT_UNBOUND,&d));
    CHECK(!parse("HID_ID=0005:0000054C:00000268\nHID_NAME=MTK HID\nHID_PHYS=02:11:22:33:44:55\nHID_UNIQ=02:11:22:33:44:66\n",instance,GP_DS3_BT_UNBOUND,&d));
    CHECK(!parse("HID_ID=0005:0000054C:00000268\nHID_NAME=MTK HID\nHID_PHYS=00:00:00:00:00:00\nHID_UNIQ=00:00:00:00:00:00\n",instance,GP_DS3_BT_UNBOUND,&d));
    CHECK(!parse("HID_ID=0005:0000054C:00000268\nHID_NAME=unknown\nHID_PHYS=02:11:22:33:44:55\nHID_UNIQ=02:11:22:33:44:55\n",instance,GP_DS3_BT_UNBOUND,&d));
    CHECK(!parse("HID_ID=0005:0000054C:00000268\nHID_NAME=MTK HID\nHID_PHYS=02:11:22:33:44:55\nHID_UNIQ=02:11:22:33:44:55",instance,GP_DS3_BT_UNBOUND,&d));

    reset(&f,&r);CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==GP_DS3_BT_IDLE);
    for(unsigned i=0;i<5;i++){
        reset(&f,&r);
        if(i==0)f.count=0;
        if(i==1)f.count=2;
        if(i==2)f.connected=false;
        if(i==3)f.c.driver=GP_DS3_BT_SONY;
        if(i==4)f.scan_error=true;
        CHECK(gp_ds3_bt_prepare(&r,&io,&selected)==GP_DS3_BT_CHANGED);
        CHECK(!f.binds&&!f.activations);
    }
    /* A generic-bound controller needs its own F4, not another global ID.
     * Another controller may remain connected; the selected identity is pinned. */
    {
        gp_ds3_bt_session session={0};gp_ds3_bt_candidate rows[2];
        const char *token="0123456789abcdef0123456789abcdef";
        two_controllers(&f,&r);rows[0]=f.second;rows[1]=f.c;
        CHECK(gp_ds3_bt_session_arm(&session,&f.c));
        CHECK(gp_ds3_bt_session_available(&session,rows,2));
        {FILE *out=tmpfile();char json[1024];CHECK(out);
         CHECK(gp_ds3_bt_status_json_ex(out,rows,2,&f.c));rewind(out);
         CHECK(fgets(json,sizeof json,out)&&strstr(json,"\"activationTarget\":\"0005:054C:0268.0002\""));fclose(out);}
        CHECK(!gp_ds3_bt_session_prepare(&session,&io,"02:11:22:33:44:66",f.second.instance,token));
        CHECK(gp_ds3_bt_session_prepare(&session,&io,"02:11:22:33:44:55",instance,token));
        CHECK(session.recovery.activation_only&&!f.reservations);
        CHECK(gp_ds3_bt_session_confirm(&session,&io,token,true,true));
        CHECK(session.recovery.stage==GP_DS3_BT_AWAIT_INPUT&&f.reservations==1&&!f.binds&&f.activations==1);
        f.pressed=true;
        CHECK(gp_ds3_bt_session_verify(&session,&io,token)&&session.recovery.stage==GP_DS3_BT_READY);
        {FILE *out=tmpfile();char json[512];CHECK(out);
         CHECK(gp_ds3_bt_session_json(&session,out));rewind(out);
         CHECK(fgets(json,sizeof json,out)&&strstr(json,"\"activationOnly\":true")&&strstr(json,"\"bindAttempted\":false"));fclose(out);}
        CHECK(!gp_ds3_bt_session_confirm(&session,&io,token,true,true));
    }
    for(unsigned i=0;i<5;i++){
        two_controllers(&f,&r);
        CHECK(gp_ds3_bt_prepare(&r,&io,&selected)==GP_DS3_BT_PREPARED&&r.activation_only);
        if(i==0)f.deny_reservation=true;
        if(i==1)f.c.inode++;
        if(i==2)f.second.physical=f.c.physical,f.second.unique=f.c.unique;
        if(i==3)f.c.driver=GP_DS3_BT_UNBOUND;
        if(i==4)f.replace_on_reserve=true;
        CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==(i==0?GP_DS3_BT_ATTEMPT_DENIED:GP_DS3_BT_CHANGED));
        CHECK(!f.binds&&!f.activations);
    }
    two_controllers(&f,&r);f.c.driver=GP_DS3_BT_UNBOUND;
    CHECK(gp_ds3_bt_prepare(&r,&io,&selected)==GP_DS3_BT_CHANGED&&!f.reservations);
    for(unsigned i=0;i<9;i++){
        prepared(&f,&r,&io);
        if(i==0)f.now+=GP_DS3_BT_CONSENT_MS+1;
        if(i==1)f.now--;
        if(i==2)f.c.inode++;
        if(i==3)f.count=2;
        if(i==4)f.connected=false;
        if(i==5)f.c.driver=GP_DS3_BT_GENERIC;
        if(i==6)f.active=false;
        CHECK(gp_ds3_bt_confirm(&r,&io,i!=7,i!=8)==(i>=6?GP_DS3_BT_CANCELLED:GP_DS3_BT_CHANGED));
        CHECK(!f.binds&&!f.activations);
    }
    prepared(&f,&r,&io);f.bind_error=true;
    CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==GP_DS3_BT_BIND_UNCERTAIN);
    CHECK(r.bind_attempted&&!r.activation_attempted&&f.binds==1&&!f.activations);
    CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==GP_DS3_BT_BIND_UNCERTAIN&&f.binds==1);
    for(unsigned i=0;i<4;i++){
        prepared(&f,&r,&io);
        f.deny_reservation=i==0;f.reserved=i==1;f.replace_on_reserve=i==2;f.cancel_on_reserve=i==3;
        CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==(i<2?GP_DS3_BT_ATTEMPT_DENIED:i==2?GP_DS3_BT_CHANGED:GP_DS3_BT_CANCELLED));
        CHECK(f.reservations==1&&!f.binds&&!f.activations);
        CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==r.stage&&f.reservations==1);
    }
    for(unsigned i=0;i<3;i++){
        prepared(&f,&r,&io);
        f.replace_on_bind=i==0;f.disconnect_on_bind=i==1;f.cancel_on_bind=i==2;
        CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==(i==2?GP_DS3_BT_CANCELLED:GP_DS3_BT_CHANGED));
        CHECK(f.binds==1&&!f.activations);
    }
    prepared(&f,&r,&io);f.activate_error=true;
    CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==GP_DS3_BT_ACTIVATION_UNCERTAIN);
    CHECK(r.bind_attempted&&r.activation_attempted&&f.activations==1);
    CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==GP_DS3_BT_ACTIVATION_UNCERTAIN&&f.activations==1);
    for(unsigned i=0;i<7;i++){
        prepared(&f,&r,&io);
        CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==GP_DS3_BT_AWAIT_INPUT);
        CHECK(f.binds==1&&f.activations==1&&!f.verifications);
        CHECK(gp_ds3_bt_verify(&r,&io)==GP_DS3_BT_AWAIT_INPUT);
        f.pressed=true;
        if(i==1||i==6)f.verify_error=true;
        if(i==2||i==6)f.replace_on_verify=true;
        if(i==3)f.expire_on_verify=true;
        if(i==4)f.active=false;
        if(i==5)f.now+=GP_DS3_BT_CONSENT_MS+1;
        CHECK(gp_ds3_bt_verify(&r,&io)==(i==0?GP_DS3_BT_READY:(i==2||i==6)?GP_DS3_BT_CHANGED:i==4?GP_DS3_BT_CANCELLED:GP_DS3_BT_INPUT_UNVERIFIED));
        CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==r.stage&&f.binds==1&&f.activations==1);
        CHECK(gp_ds3_bt_prepare(&r,&io,&selected)==r.stage);
    }
    /* A failed inventory/status query is not evidence of replacement.
     * Uncertainty is terminal and cannot authorize a second mutation. */
    for(unsigned i=0;i<9;i++){
        prepared(&f,&r,&io);
        CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==GP_DS3_BT_AWAIT_INPUT);
        f.pressed=true;
        if(i==0)f.scan_error=true;
        if(i==1)f.connected=false;
        if(i==2)f.scan_error_on_verify=true;
        if(i==3)f.disconnect_on_verify=true;
        if(i==4)f.c.inode++;
        if(i==5)f.count=0;
        if(i==6)f.count=2;
        if(i==7)f.cancel_on_scan=true;
        if(i==8)f.expire_on_scan=true;
        CHECK(gp_ds3_bt_verify(&r,&io)==(i<4||i==8?GP_DS3_BT_INPUT_UNVERIFIED:i==7?GP_DS3_BT_CANCELLED:GP_DS3_BT_CHANGED));
        CHECK(f.verifications==(i==2||i==3?1u:0u));
        CHECK(gp_ds3_bt_confirm(&r,&io,true,true)==r.stage);
        CHECK(f.reservations==1&&f.binds==1&&f.activations==1);
    }
    puts("DS3 Bluetooth recovery: exact MTK identity, explicit scope, single attempt and fresh press verified");
    return 0;
}
