#include "gamepad/button_profile.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
#define BIT(x) (UINT32_C(1) << (x))
int main(int argc, char **argv)
{
    char text[GP_BUTTON_PROFILE_MAX + 1], changed[GP_BUTTON_PROFILE_MAX + 1];
    gp_device d = {0};
    gp_snapshot s = {0};
    gp_controller_profile p;
    gp_mapped_state out;
    size_t n,i;
    FILE *f;
    CHECK(argc==2);
    f=fopen(argv[1],"rb"); CHECK(f);
    n=fread(text,1,GP_BUTTON_PROFILE_MAX,f); CHECK(!ferror(f)); fclose(f);
    text[n]=0;
    CHECK(gp_controller_profile_parse(text,n,&p));
    CHECK(p.player==2 && p.controls.mapping.axis_count==2);
    d.bus=5; d.vendor=1356; d.product=616; d.version=1;
    strcpy(d.unique,"02:00:00:00:00:01");
    CHECK(gp_snapshot_add_button(&s,304,true)&&gp_snapshot_add_button(&s,305,false));
    CHECK(gp_snapshot_add_axis(&s,16,-1,-1,1,0)&&gp_snapshot_add_axis(&s,17,-1,-1,1,0));
    CHECK(gp_controller_profile_map(&p,&d,&s,&out));
    CHECK(out.buttons_pressed==(BIT(GP_SOUTH)|BIT(GP_LEFT)|BIT(GP_DOWN)));
    CHECK(out.buttons_available==(BIT(GP_SOUTH)|BIT(GP_EAST)|BIT(GP_LEFT)|BIT(GP_RIGHT)|BIT(GP_UP)|BIT(GP_DOWN)));
    CHECK(!out.axes_available);
    s.axes[0].value=1;s.axes[1].value=1;
    CHECK(gp_controller_profile_map(&p,&d,&s,&out));
    CHECK(out.buttons_pressed==(BIT(GP_SOUTH)|BIT(GP_RIGHT)|BIT(GP_UP)));
    s.axes[0].value=0;s.axes[1].value=0;
    CHECK(gp_controller_profile_map(&p,&d,&s,&out)&&out.buttons_pressed==BIT(GP_SOUTH));
    s.axes[0].value=2;
    CHECK(!gp_controller_profile_map(&p,&d,&s,&out)&&!out.buttons_pressed&&!out.buttons_available);
    s.axes[0].value=0;s.axes[0].flat=1;
    CHECK(!gp_controller_profile_map(&p,&d,&s,&out));
    s.axes[0].flat=0;s.axes[0].minimum=-2;
    CHECK(!gp_controller_profile_map(&p,&d,&s,&out));
    for(i=0;i<n;++i)CHECK(!gp_controller_profile_parse(text,i,&p));
    strcpy(changed,text);changed[8]='1';CHECK(!gp_controller_profile_parse(changed,n,&p));
    strcpy(changed,text);strstr(changed,"A 7 17")[2]='6';CHECK(!gp_controller_profile_parse(changed,n,&p));
    strcpy(changed,text);strstr(changed,"A 7 17")[5]='6';CHECK(!gp_controller_profile_parse(changed,n,&p));
    /* Replace the first button with a logical D-pad direction. */
    CHECK(snprintf(changed,sizeof(changed),"WGP-PAD-2\n%s\nP 2\nB %d 304\nA 6 16 -1 1 0 0 0\nEND\n","02:00:00:00:00:01/5/1356/616/1/304,305",GP_LEFT)>0);
    CHECK(!gp_controller_profile_parse(changed,strlen(changed),&p));
    strcpy(changed,text);strstr(changed,"A 6 16 -1 1 0 0 0")[14]='1';CHECK(!gp_controller_profile_parse(changed,n,&p));
    puts("Digital hat profile, diagonal, inversion and rejection checks passed");
    return 0;
}
