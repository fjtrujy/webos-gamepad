#include "gamepad/mapping_template.h"
#include "gamepad/events.h"
#include <string.h>

/* Keep these role/code tables aligned with app/src/lib/mapping-template.ts.
 * These are Linux input vocabulary suggestions, not hardware identity. */
static const gp_button_binding standard[]={
    {304,GP_SOUTH},{305,GP_EAST},{308,GP_WEST},{307,GP_NORTH},
    {310,GP_L1},{311,GP_R1},{312,GP_L2},{313,GP_R2},
    {317,GP_L3},{318,GP_R3},{315,GP_START},{314,GP_SELECT},
    {544,GP_UP},{545,GP_DOWN},{546,GP_LEFT},{547,GP_RIGHT}
};
static const gp_button_binding legacy[]={
    {288,GP_SELECT},{289,GP_L3},{290,GP_R3},{291,GP_START},
    {292,GP_UP},{293,GP_RIGHT},{294,GP_DOWN},{295,GP_LEFT},
    {296,GP_L2},{297,GP_R2},{298,GP_L1},{299,GP_R1},
    {300,GP_NORTH},{301,GP_EAST},{302,GP_SOUTH},{303,GP_WEST}
};
static bool supported(const gp_device *d)
{
    if(!d||(d->bus!=3&&d->bus!=5))return false;
    if(d->vendor==0x054c)return d->product==0x0268||d->product==0x05c4||d->product==0x09cc||d->product==0x0ce6||d->product==0x0df2;
    if(d->vendor==0x045e&&d->bus==3)return d->product==0x028e||d->product==0x02d1||d->product==0x02ea||d->product==0x0b12;
    return d->vendor==0x057e&&d->product==0x2009;
}
static bool button(const gp_snapshot *s,unsigned code)
{size_t i;for(i=0;i<s->button_count;i++)if(s->buttons[i].code==code)return true;return false;}
static const gp_axis *axis(const gp_snapshot *s,unsigned code)
{size_t i;for(i=0;i<s->axis_count;i++)if(s->axes[i].code==code)return &s->axes[i];return NULL;}
static bool legacy_shape(const gp_device *d,const gp_snapshot *s)
{
    unsigned i;const gp_axis *a;
    if(d->bus!=3||d->vendor!=0x054c||d->product!=0x0268||s->button_count!=16||s->axis_count!=27)return false;
    for(i=288;i<=303;i++)if(!button(s,i))return false;
    for(i=0;i<=62;i++)if(i<3||i==5||i>=40){a=axis(s,i);if(!a||a->minimum!=0||a->maximum!=(i>=59?1023:255))return false;}
    return true;
}
/* Observed retail MTK Bluetooth capability signature. The associations
 * remain provisional suggestions; no sensor or pressure role is inferred. */
static bool legacy_bt_shape(const gp_device *d,const gp_snapshot *s)
{
    unsigned i;const gp_axis *a;
    if(d->bus!=5||d->vendor!=0x054c||d->product!=0x0268||d->version!=0x0100||
       memcmp(d->name,"MTK HID",sizeof "MTK HID")||s->button_count!=16||s->axis_count!=28)return false;
    for(i=288;i<=303;i++)if(!button(s,i))return false;
    for(i=0;i<=63;i++)if(i<3||i==5||i>=40){a=axis(s,i);if(!a||a->minimum!=0||a->maximum!=255||a->flat!=15)return false;}
    return true;
}
static bool hat(const gp_axis *a)
{return a&&a->code>=16&&a->code<=23&&a->minimum==-1&&a->maximum==1&&!a->flat;}
static bool modern_shape(const gp_device *d,const gp_snapshot *s)
{
    static const unsigned codes[]={304,305,307,308,310,311,312,313,314,315,316,317,318};
    unsigned i;const gp_axis *a;
    if(d->vendor!=0x054c||d->product==0x0268||!(d->version&0x8000)||s->button_count!=13||s->axis_count!=8)return false;
    for(i=0;i<sizeof codes/sizeof codes[0];i++)if(!button(s,codes[i]))return false;
    for(i=0;i<6;i++){a=axis(s,i);if(!a||a->minimum||a->maximum!=255||a->flat)return false;}
    return hat(axis(s,16))&&hat(axis(s,17));
}
static void add_axis(gp_mapping *m,unsigned role,const gp_axis *a,gp_axis_mode mode)
{
    int32_t center=0;
    if(mode==GP_AXIS_CENTERED)center=(int32_t)((int64_t)a->minimum+((int64_t)a->maximum-a->minimum+1)/2);
    m->axes[m->axis_count++]=(gp_axis_binding){a->code,(uint8_t)role,(uint8_t)mode,0,false,a->minimum,a->maximum,center};
}
static void stick(gp_mapping *m,const gp_snapshot *s,unsigned role,unsigned x,unsigned y)
{
    const gp_axis *a=axis(s,x),*b=axis(s,y);
    if(!a||!b||(int64_t)a->maximum-a->minimum<2||(int64_t)b->maximum-b->minimum<2)return;
    add_axis(m,role,a,GP_AXIS_CENTERED);add_axis(m,role+1,b,GP_AXIS_CENTERED);
}
gp_mapping_template gp_mapping_suggest(const gp_device *d,const gp_snapshot *s,gp_mapping *out)
{
    gp_event_stream validation;gp_mapping result={0};bool old,bt;unsigned i;
    const gp_button_binding *table;
    if(!out)return GP_TEMPLATE_NONE;
    memset(out,0,sizeof *out);
    if(!supported(d)||!gp_event_stream_init(&validation,s))return GP_TEMPLATE_NONE;
    bt=legacy_bt_shape(d,s);old=legacy_shape(d,s)||bt;
    if(!old){
        if(d->vendor==0x054c&&d->product==0x0268)for(i=288;i<=303;i++)if(button(s,i))return GP_TEMPLATE_NONE;
        if(!button(s,304)||!button(s,305)||!button(s,307)||!button(s,308))return GP_TEMPLATE_NONE;
    }
    table=old?legacy:standard;
    for(i=0;i<GP_ACTION_COUNT;i++)if(button(s,table[i].code))result.buttons[result.button_count++]=table[i];
    stick(&result,s,GP_LEFT_X,0,1);stick(&result,s,GP_RIGHT_X,old?2:3,old?5:4);
    if(!old){
        if(modern_shape(d,s)){add_axis(&result,GP_LEFT_TRIGGER,axis(s,2),GP_AXIS_UNIPOLAR);add_axis(&result,GP_RIGHT_TRIGGER,axis(s,5),GP_AXIS_UNIPOLAR);}
        if(hat(axis(s,16))&&!button(s,546)&&!button(s,547))add_axis(&result,GP_DPAD_X,axis(s,16),GP_AXIS_HAT);
        if(hat(axis(s,17))&&!button(s,544)&&!button(s,545))add_axis(&result,GP_DPAD_Y,axis(s,17),GP_AXIS_HAT);
    }
    *out=result;return bt?GP_TEMPLATE_LEGACY_DS3_MTK_BT:old?GP_TEMPLATE_LEGACY_DS3_USB:GP_TEMPLATE_STANDARD_LINUX;
}
