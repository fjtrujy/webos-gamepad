#include "ds3_bt_recovery.h"
#include <string.h>

static int hex(unsigned char c)
{
    if(c>='0'&&c<='9')return c-'0';
    if(c>='A'&&c<='F')return c-'A'+10;
    if(c>='a'&&c<='f')return c-'a'+10;
    return -1;
}
bool gp_ds3_bt_address_parse(const char *s,gp_bt_address *out)
{
    size_t i;
    if(!s||!out||strlen(s)!=17)return false;
    for(i=0;i<6;i++){
        int hi=hex((unsigned char)s[i*3]),lo=hex((unsigned char)s[i*3+1]);
        if(hi<0||lo<0||(i<5&&s[i*3+2]!=':'))return false;
        out->bytes[i]=(uint8_t)(hi*16+lo);
    }
    return gp_bt_address_valid(out);
}
static bool equal_address(const gp_bt_address *a,const gp_bt_address *b)
{return !memcmp(a->bytes,b->bytes,6);}

bool gp_ds3_bt_instance(const char *name)
{
    size_t i,n;
    if(!name)return false;
    n=strlen(name);
    if(n<19||n>=GP_DS3_BT_INSTANCE_SIZE||strncmp(name,"0005:054C:0268.",15))return false;
    for(i=15;i<n;i++)if(hex((unsigned char)name[i])<0)return false;
    return true;
}

bool gp_ds3_bt_parse(FILE *f,const char *instance,gp_ds3_bt_driver driver,
    uint64_t filesystem,uint64_t inode,gp_ds3_bt_candidate *out)
{
    gp_ds3_bt_candidate c={0};char line[256];unsigned seen=0,lines=0;
    if(!out)return false;
    memset(out,0,sizeof *out);
    if(!f||!gp_ds3_bt_instance(instance)||!inode||driver<GP_DS3_BT_UNBOUND||driver>GP_DS3_BT_OTHER)return false;
    while(fgets(line,sizeof line,f)){
        unsigned bit=0;size_t n=strlen(line);
        if(++lines>32||!n||line[n-1]!='\n')return false;
        line[n-1]=0;
        if(!strncmp(line,"HID_ID=",7)){
            bit=1;if(strcmp(line+7,"0005:0000054C:00000268"))return false;
        }else if(!strncmp(line,"HID_NAME=",9)){
            bit=2;if(strcmp(line+9,"MTK HID"))return false;
        }else if(!strncmp(line,"HID_PHYS=",9)){
            bit=4;if(!gp_ds3_bt_address_parse(line+9,&c.physical))return false;
        }else if(!strncmp(line,"HID_UNIQ=",9)){
            bit=8;if(!gp_ds3_bt_address_parse(line+9,&c.unique))return false;
        }
        if(seen&bit)return false;
        seen|=bit;
    }
    if(ferror(f)||seen!=15)return false;
    /* Permit display order or the observed MTK reversed byte order, never
     * an unrelated reported address. Activation uses physical only. */
    if(!equal_address(&c.physical,&c.unique)){
        size_t i;for(i=0;i<6;i++)if(c.physical.bytes[i]!=c.unique.bytes[5-i])return false;
    }
    strcpy(c.instance,instance);c.filesystem=filesystem;c.inode=inode;c.driver=driver;
    *out=c;return true;
}

static bool valid(const gp_ds3_bt_candidate *c)
{
    size_t i;
    if(!c||!memchr(c->instance,0,sizeof c->instance)||!gp_ds3_bt_instance(c->instance)||!c->inode||
       !gp_bt_address_valid(&c->physical)||!gp_bt_address_valid(&c->unique)||
       c->driver<GP_DS3_BT_UNBOUND||c->driver>GP_DS3_BT_OTHER)return false;
    if(equal_address(&c->physical,&c->unique))return true;
    for(i=0;i<6;i++)if(c->physical.bytes[i]!=c->unique.bytes[5-i])return false;
    return true;
}
bool gp_ds3_bt_same(const gp_ds3_bt_candidate *a,const gp_ds3_bt_candidate *b)
{
    return valid(a)&&valid(b)&&a->inode==b->inode&&a->filesystem==b->filesystem&&
        !strcmp(a->instance,b->instance)&&equal_address(&a->physical,&b->physical)&&equal_address(&a->unique,&b->unique);
}

bool gp_ds3_bt_select(const gp_ds3_bt_candidate *c,size_t count,const gp_bt_address *address,
    bool exclusive,gp_ds3_bt_candidate *out)
{
    size_t i,j;const gp_ds3_bt_candidate *found=NULL;
    if(!out||!c||!gp_bt_address_valid(address)||!count||count>GP_DS3_BT_MAX||
       (exclusive&&count!=1))return false;
    for(i=0;i<count;i++){
        if(!valid(&c[i]))return false;
        for(j=0;j<i;j++)if(!strcmp(c[i].instance,c[j].instance)||
            (c[i].filesystem==c[j].filesystem&&c[i].inode==c[j].inode)||
            equal_address(&c[i].physical,&c[j].physical)||equal_address(&c[i].unique,&c[j].unique))return false;
        if(equal_address(&c[i].physical,address))found=&c[i];
    }
    if(!found||(found->driver==GP_DS3_BT_UNBOUND&&count!=1))return false;
    *out=*found;return true;
}

bool gp_ds3_bt_status_json_ex(FILE *out,const gp_ds3_bt_candidate *c,size_t count,const gp_ds3_bt_candidate *target)
{
    static const char *const drivers[]={"unbound","generic","sony","other"};size_t i,j;
    if(!out||count>GP_DS3_BT_MAX||(count&&!c))return false;
    for(i=0;i<count;i++){
        if(!valid(&c[i]))return false;
        for(j=0;j<i;j++)if(!strcmp(c[i].instance,c[j].instance))return false;
    }
    if(target){
        gp_ds3_bt_candidate selected;
        if(!gp_ds3_bt_select(c,count,&target->physical,false,&selected)||
           !gp_ds3_bt_same(target,&selected)||target->driver!=selected.driver||
           (selected.driver!=GP_DS3_BT_UNBOUND&&selected.driver!=GP_DS3_BT_GENERIC))return false;
    }
    fputs("{\"returnValue\":true,\"writeEnabled\":false,",out);
    if(target){
        fputs("\"recoveryAvailable\":true,",out);
        if(target->driver==GP_DS3_BT_GENERIC)fprintf(out,"\"activationTarget\":\"%s\",",target->instance);
    }
    fputs("\"candidates\":[",out);
    for(i=0;i<count;i++){
        fprintf(out,"%s{\"instance\":\"%s\",\"address\":\"",i?",":"",c[i].instance);
        for(j=0;j<6;j++)fprintf(out,"%s%02X",j?":":"",(unsigned)c[i].physical.bytes[j]);
        fprintf(out,"\",\"driver\":\"%s\"}",drivers[c[i].driver]);
    }
    fputs("]}\n",out);return !ferror(out);
}
bool gp_ds3_bt_status_json(FILE *out,const gp_ds3_bt_candidate *c,size_t count)
{return gp_ds3_bt_status_json_ex(out,c,count,NULL);}

static bool numbered(const char *value,const char *prefix)
{
    size_t n=strlen(prefix);const char *p;
    if(strncmp(value,prefix,n)||!value[n])return false;
    for(p=value+n;*p;p++)if(*p<'0'||*p>'9')return false;
    return true;
}
bool gp_ds3_bt_match_input(const gp_ds3_bt_candidate *c,const gp_device *devices,
    size_t count,gp_device *out)
{
    char parent[GP_SYSFS_SIZE],prefix[GP_SYSFS_SIZE];size_t i,n=0;
    gp_device found={0};
    if(!out)return false;
    memset(out,0,sizeof *out);
    if(!valid(c)||c->driver!=GP_DS3_BT_GENERIC||!devices||count>GP_MAX_DEVICES)return false;
    snprintf(parent,sizeof parent,"/devices/virtual/misc/uhid/%s/",c->instance);
    snprintf(prefix,sizeof prefix,"/devices/virtual/misc/uhid/%s/input/input",c->instance);
    for(i=0;i<count;i++){
        const gp_device *d=&devices[i];gp_bt_address phys,uniq;
        bool under,physical,unique;
        if(!memchr(d->sysfs,0,sizeof d->sysfs)||!memchr(d->physical,0,sizeof d->physical)||
           !memchr(d->unique,0,sizeof d->unique)||!memchr(d->name,0,sizeof d->name)||
           !memchr(d->event,0,sizeof d->event)||!memchr(d->joystick,0,sizeof d->joystick))return false;
        under=!strncmp(d->sysfs,parent,strlen(parent));
        physical=gp_ds3_bt_address_parse(d->physical,&phys)&&equal_address(&phys,&c->physical);
        unique=gp_ds3_bt_address_parse(d->unique,&uniq)&&equal_address(&uniq,&c->unique);
        if(!under&&!(d->bus==5&&(physical||unique)))continue;
        if(!under||!physical||!unique||d->bus!=5||d->vendor!=0x054c||d->product!=0x0268||
           d->version!=0x0100||strcmp(d->name,"MTK HID")||!numbered(d->sysfs,prefix)||
           !numbered(d->event,"event")||!numbered(d->joystick,"js")||++n!=1)return false;
        found=*d;
    }
    if(n!=1||!gp_inventory_unique_match(&found,devices,count,NULL))return false;
    *out=found;return true;
}

bool gp_ds3_bt_press_evidence(const gp_capture_player *p,bool *pressed)
{
    size_t i;bool seen=false;
    if(!pressed)return false;
    *pressed=false;
    if(!p||p->status!=GP_PLAYER_READY||p->lost||p->saturated||p->button_count!=16||
       p->state.button_count!=16)return false;
    for(i=0;i<16;i++){
        if(p->button_codes[i]!=288+i||p->state.buttons[i].code!=p->button_codes[i])return false;
        if(p->presses[i])seen=true;
    }
    *pressed=seen;return true;
}
static bool io_valid(const gp_ds3_bt_io *io)
{return io&&io->scan&&io->connected&&io->active&&io->clock_ms&&io->reserve_attempt&&io->bind_generic&&io->activate&&io->verify_press;}
static gp_ds3_bt_stage stage(gp_ds3_bt_recovery *r,gp_ds3_bt_stage s)
{if(r)r->stage=s;return s;}
typedef enum { CHECK_MATCH, CHECK_CHANGED, CHECK_UNAVAILABLE } identity_check;
static identity_check fresh_identity(const gp_ds3_bt_io *io,const gp_bt_address *selected,bool exclusive,gp_ds3_bt_candidate *out)
{
    gp_ds3_bt_candidate candidates[GP_DS3_BT_MAX];size_t n=0;
    if(io->scan(io->context,candidates,GP_DS3_BT_MAX,&n)!=GP_OK||n>GP_DS3_BT_MAX)return CHECK_UNAVAILABLE;
    for(size_t i=0;i<n;i++)if(!valid(&candidates[i]))return CHECK_UNAVAILABLE;
    return gp_ds3_bt_select(candidates,n,selected,exclusive,out)?CHECK_MATCH:CHECK_CHANGED;
}
static bool fresh(const gp_ds3_bt_io *io,const gp_bt_address *selected,bool exclusive,gp_ds3_bt_candidate *out)
{
    return fresh_identity(io,selected,exclusive,out)==CHECK_MATCH&&io->connected(io->context,selected);
}
static identity_check check_current(const gp_ds3_bt_recovery *r,const gp_ds3_bt_io *io,gp_ds3_bt_driver driver)
{
    gp_ds3_bt_candidate c;
    identity_check checked=fresh_identity(io,&r->selected.physical,!r->activation_only,&c);
    if(checked!=CHECK_MATCH)return checked;
    if(!gp_ds3_bt_same(&r->selected,&c)||c.driver!=driver)return CHECK_CHANGED;
    /* A false connection query conflates an unavailable service with a
     * disconnected profile. Neither is sufficient for input verification. */
    return io->connected(io->context,&r->selected.physical)?CHECK_MATCH:CHECK_UNAVAILABLE;
}
static bool current(const gp_ds3_bt_recovery *r,const gp_ds3_bt_io *io,gp_ds3_bt_driver driver)
{
    gp_ds3_bt_candidate c;
    return fresh(io,&r->selected.physical,!r->activation_only,&c)&&gp_ds3_bt_same(&r->selected,&c)&&c.driver==driver;
}
static bool within(int64_t start,int64_t now)
{return start>=0&&now>=start&&now-start<=GP_DS3_BT_CONSENT_MS;}

gp_ds3_bt_stage gp_ds3_bt_prepare(gp_ds3_bt_recovery *r,const gp_ds3_bt_io *io,const gp_bt_address *selected)
{
    gp_ds3_bt_candidate c;
    if(!r)return GP_DS3_BT_CHANGED;
    if(r->stage!=GP_DS3_BT_IDLE)return r->stage;
    if(!io_valid(io)||!gp_bt_address_valid(selected))return stage(r,GP_DS3_BT_CHANGED);
    if(!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
    if(!fresh(io,selected,false,&c)||(c.driver!=GP_DS3_BT_UNBOUND&&c.driver!=GP_DS3_BT_GENERIC))return stage(r,GP_DS3_BT_CHANGED);
    r->prepared_ms=io->clock_ms(io->context);
    if(r->prepared_ms<0)return stage(r,GP_DS3_BT_CHANGED);
    r->activation_only=c.driver==GP_DS3_BT_GENERIC;
    r->selected=c;return stage(r,GP_DS3_BT_PREPARED);
}

gp_ds3_bt_stage gp_ds3_bt_confirm(gp_ds3_bt_recovery *r,const gp_ds3_bt_io *io,bool confirmed,bool scope_acknowledged)
{
    uint8_t report[GP_DS3_ACTIVATION_LENGTH];
    gp_ds3_bt_driver initial;
    if(!r)return GP_DS3_BT_CHANGED;
    if(r->stage!=GP_DS3_BT_PREPARED)return r->stage;
    if(!io_valid(io))return stage(r,GP_DS3_BT_CHANGED);
    if(!confirmed||!scope_acknowledged||!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
    initial=r->activation_only?GP_DS3_BT_GENERIC:GP_DS3_BT_UNBOUND;
    if(!within(r->prepared_ms,io->clock_ms(io->context))||!current(r,io,initial))return stage(r,GP_DS3_BT_CHANGED);
    if(!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
    if(!within(r->prepared_ms,io->clock_ms(io->context)))return stage(r,GP_DS3_BT_CHANGED);
    if(!io->reserve_attempt(io->context,&r->selected))return stage(r,GP_DS3_BT_ATTEMPT_DENIED);
    /* Reservation can block or observe a device transition. Recheck before
     * proceeding; a consumed reservation is intentionally never refunded. */
    if(!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
    if(!within(r->prepared_ms,io->clock_ms(io->context))||!current(r,io,initial))return stage(r,GP_DS3_BT_CHANGED);
    if(!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
    if(!within(r->prepared_ms,io->clock_ms(io->context)))return stage(r,GP_DS3_BT_CHANGED);
    if(!r->activation_only){
        r->bind_attempted=true;
        /* Mark uncertain before entering external I/O, never retry on failure. */
        stage(r,GP_DS3_BT_BIND_UNCERTAIN);
        if(!io->bind_generic(io->context,&r->selected))return r->stage;
        if(!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
        if(!within(r->prepared_ms,io->clock_ms(io->context))||!current(r,io,GP_DS3_BT_GENERIC))return stage(r,GP_DS3_BT_CHANGED);
        if(!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
        if(!within(r->prepared_ms,io->clock_ms(io->context)))return stage(r,GP_DS3_BT_CHANGED);
    }
    r->selected.driver=GP_DS3_BT_GENERIC;
    gp_ds3_activation(report);r->activation_attempted=true;
    stage(r,GP_DS3_BT_ACTIVATION_UNCERTAIN);
    if(!io->activate(io->context,&r->selected,report,sizeof report))return r->stage;
    if(!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
    if(!current(r,io,GP_DS3_BT_GENERIC))return stage(r,GP_DS3_BT_CHANGED);
    r->activated_ms=io->clock_ms(io->context);
    if(r->activated_ms<r->prepared_ms)return stage(r,GP_DS3_BT_CHANGED);
    return stage(r,GP_DS3_BT_AWAIT_INPUT);
}

gp_ds3_bt_stage gp_ds3_bt_verify(gp_ds3_bt_recovery *r,const gp_ds3_bt_io *io)
{
    bool pressed=false, captured;
    identity_check checked;
    if(!r)return GP_DS3_BT_CHANGED;
    if(r->stage!=GP_DS3_BT_AWAIT_INPUT)return r->stage;
    if(!io_valid(io))return stage(r,GP_DS3_BT_CHANGED);
    if(!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
    if(!within(r->activated_ms,io->clock_ms(io->context)))return stage(r,GP_DS3_BT_INPUT_UNVERIFIED);
    checked=check_current(r,io,GP_DS3_BT_GENERIC);
    if(!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
    if(checked!=CHECK_MATCH)return stage(r,checked==CHECK_CHANGED?GP_DS3_BT_CHANGED:GP_DS3_BT_INPUT_UNVERIFIED);
    if(!within(r->activated_ms,io->clock_ms(io->context)))return stage(r,GP_DS3_BT_INPUT_UNVERIFIED);
    captured=io->verify_press(io->context,&r->selected,&pressed);
    if(!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
    checked=check_current(r,io,GP_DS3_BT_GENERIC);
    if(!io->active(io->context))return stage(r,GP_DS3_BT_CANCELLED);
    if(checked!=CHECK_MATCH)return stage(r,checked==CHECK_CHANGED?GP_DS3_BT_CHANGED:GP_DS3_BT_INPUT_UNVERIFIED);
    if(!captured||!within(r->activated_ms,io->clock_ms(io->context)))return stage(r,GP_DS3_BT_INPUT_UNVERIFIED);
    return pressed?stage(r,GP_DS3_BT_READY):r->stage;
}
