#include "gamepad/mapping_template.h"
#include "gamepad/button_profile.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
static const unsigned modern_buttons[]={304,305,307,308,310,311,312,313,314,315,316,317,318};
static gp_snapshot modern(void)
{
    gp_snapshot s={0};unsigned i;
    for(i=0;i<sizeof modern_buttons/sizeof modern_buttons[0];i++)CHECK(gp_snapshot_add_button(&s,modern_buttons[i],false));
    for(i=0;i<6;i++)CHECK(gp_snapshot_add_axis(&s,i,128,0,255,0));
    CHECK(gp_snapshot_add_axis(&s,16,0,-1,1,0)&&gp_snapshot_add_axis(&s,17,0,-1,1,0));return s;
}
static gp_snapshot legacy(void)
{
    gp_snapshot s={0};unsigned i;
    for(i=288;i<=303;i++)CHECK(gp_snapshot_add_button(&s,i,false));
    for(i=0;i<=62;i++)if(i<3||i==5||i>=40)CHECK(gp_snapshot_add_axis(&s,i,128,0,i>=59?1023:255,0));
    return s;
}
static void same_mapping(const gp_mapping *a,const gp_mapping *b)
{
    size_t i;
    CHECK(a->button_count==b->button_count&&a->axis_count==b->axis_count);
    for(i=0;i<a->button_count;i++)CHECK(a->buttons[i].code==b->buttons[i].code&&a->buttons[i].action==b->buttons[i].action);
    for(i=0;i<a->axis_count;i++){
        const gp_axis_binding *x=&a->axes[i],*y=&b->axes[i];
        CHECK(x->code==y->code&&x->logical_axis==y->logical_axis&&x->mode==y->mode&&x->deadzone_percent==y->deadzone_percent&&x->inverted==y->inverted&&x->minimum==y->minimum&&x->maximum==y->maximum&&x->center==y->center);
    }
}
int main(int argc,char **argv)
{
    gp_device d={.bus=5,.vendor=1356,.product=3302,.version=32769,.unique="02:00:00:00:00:01"};
    gp_snapshot s=modern(),r;gp_mapping m,first;gp_controller_profile profile;gp_mapped_state mapped;unsigned i;
    FILE *f;char text[GP_BUTTON_PROFILE_MAX+1];size_t n;
    CHECK(argc==2&&(f=fopen(argv[1],"rb")));n=fread(text,1,sizeof text,f);CHECK(!ferror(f));fclose(f);
    CHECK(gp_controller_profile_parse(text,n,&profile));
    CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_STANDARD_LINUX);same_mapping(&m,&profile.controls.mapping);
    CHECK(gp_map_snapshot(&m,&s,&mapped)&&mapped.axes_available==63);
    CHECK(mapped.buttons_available==65535&&!mapped.buttons_pressed);
    first=m;r=s;
    for(i=0;i<s.button_count;i++)r.buttons[i]=s.buttons[s.button_count-1-i];
    for(i=0;i<s.axis_count;i++)r.axes[i]=s.axes[s.axis_count-1-i];
    CHECK(gp_mapping_suggest(&d,&r,&m)==GP_TEMPLATE_STANDARD_LINUX);same_mapping(&m,&first);
    d.version=1;CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_STANDARD_LINUX&&m.axis_count==6&&m.axes[4].logical_axis==GP_DPAD_X);
    d.version=32769;CHECK(gp_snapshot_add_button(&s,544,false));
    CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_STANDARD_LINUX&&m.axis_count==5&&m.axes[4].logical_axis==GP_DPAD_X);
    s=modern();s.axes[0].minimum=INT32_MIN;s.axes[0].maximum=INT32_MAX;
    CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_STANDARD_LINUX&&m.axes[0].center==0&&m.axis_count==6);
    s.axes[0].minimum=0;s.axes[0].maximum=1;
    CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_STANDARD_LINUX&&m.axes[0].logical_axis==GP_RIGHT_X&&m.axis_count==4);
    s=modern();s.buttons[1]=s.buttons[0];CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_NONE&&!m.button_count&&!m.axis_count);
    s=modern();d.vendor=0x045e;d.product=0x028e;
    CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_NONE);d.bus=3;
    CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_STANDARD_LINUX&&m.axis_count==6);
    d.vendor=0x057e;d.product=0x2009;CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_STANDARD_LINUX&&m.axis_count==6);
    d.vendor=1;CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_NONE&&!m.button_count);
    d.vendor=0x054c;d.product=0x0268;s=legacy();
    CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_LEGACY_DS3_USB&&m.button_count==16&&m.axis_count==4);
    CHECK(m.buttons[14].code==302&&m.buttons[14].action==GP_SOUTH&&m.axes[2].code==2&&m.axes[3].code==5);
    CHECK(gp_map_snapshot(&m,&s,&mapped)&&mapped.buttons_available==65535&&mapped.axes_available==15);
    d.bus=5;CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_NONE);d.bus=3;
    s.axes[26].maximum=255;CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_NONE);s=legacy();
    CHECK(gp_snapshot_add_button(&s,304,false)&&gp_snapshot_add_button(&s,305,false)&&gp_snapshot_add_button(&s,307,false)&&gp_snapshot_add_button(&s,308,false));
    CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_NONE);
    d.bus=5;d.version=0x0100;strcpy(d.name,"MTK HID");s=legacy();
    for(i=0;i<s.axis_count;i++){s.axes[i].maximum=255;s.axes[i].flat=15;}
    CHECK(gp_snapshot_add_axis(&s,63,205,0,255,15));
    CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_LEGACY_DS3_MTK_BT&&m.button_count==16&&m.axis_count==4);
    CHECK(m.buttons[14].code==302&&m.buttons[14].action==GP_SOUTH&&m.axes[2].code==2&&m.axes[3].code==5);
    CHECK(gp_map_snapshot(&m,&s,&mapped)&&mapped.axes_available==15);
    first=m;r=s;for(i=0;i<s.axis_count;i++)r.axes[i]=s.axes[s.axis_count-1-i];
    CHECK(gp_mapping_suggest(&d,&r,&m)==GP_TEMPLATE_LEGACY_DS3_MTK_BT);same_mapping(&first,&m);
    d.version=0x0101;CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_NONE);d.version=0x0100;
    strcpy(d.name,"other");CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_NONE);strcpy(d.name,"MTK HID");
    s.axes[27].flat=0;CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_NONE);s.axes[27].flat=15;
    s.axis_count--;CHECK(gp_mapping_suggest(&d,&s,&m)==GP_TEMPLATE_NONE);
    CHECK(gp_mapping_suggest(&d,NULL,&m)==GP_TEMPLATE_NONE&&gp_mapping_suggest(NULL,&s,&m)==GP_TEMPLATE_NONE);
    puts("Capability-gated Linux templates, shared modern profile, legacy DS3 and rejected ambiguity passed");return 0;
}
