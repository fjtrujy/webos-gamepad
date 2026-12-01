#include "gamepad/button_profile.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
#define BIT(x) (UINT32_C(1)<<(x))
int main(int argc,char **argv)
{
    char text[GP_SESSION_PROFILE_MAX+1],bad[GP_SESSION_PROFILE_MAX+1];
    gp_session_profile p;gp_mapped_state out;gp_snapshot s={0};
    gp_device d={.bus=3,.vendor=1356,.product=616,.version=1};
    FILE *f;size_t n,i;int used;
    CHECK(argc==2&&(f=fopen(argv[1],"rb"))!=NULL);
    n=fread(text,1,GP_SESSION_PROFILE_MAX,f);CHECK(!ferror(f));fclose(f);text[n]=0;
    CHECK(gp_session_profile_parse(text,n,&p));
    CHECK(p.schema.button_count==2&&p.schema.axis_count==3);
    CHECK(gp_snapshot_add_button(&s,305,false)&&gp_snapshot_add_button(&s,304,true));
    CHECK(gp_snapshot_add_axis(&s,63,0,INT32_MIN,INT32_MAX,INT32_MAX));
    CHECK(gp_snapshot_add_axis(&s,16,-1,-1,1,0)&&gp_snapshot_add_axis(&s,0,255,0,255,4));
    CHECK(gp_session_profile_map(&p,&d,&s,&out)&&out.buttons_pressed==(BIT(GP_SOUTH)|BIT(GP_RIGHT))&&out.axes[0]==32767);
    s.axes[0].flat=0;CHECK(!gp_session_profile_map(&p,&d,&s,&out)&&!out.buttons_pressed&&!out.axes_available);s.axes[0].flat=INT32_MAX;
    d.version=2;CHECK(!gp_session_profile_map(&p,&d,&s,&out));d.version=1;
    s.axes[0]=s.axes[1];CHECK(!gp_session_profile_map(&p,&d,&s,&out));
    for(i=0;i<n;i++)CHECK(!gp_session_profile_parse(text,i,&p));
    strcpy(bad,text);strstr(bad,"K 304,305")[6]='4';CHECK(!gp_session_profile_parse(bad,n,&p));
    strcpy(bad,text);strstr(bad,"S 16")[2]='0';CHECK(!gp_session_profile_parse(bad,n,&p));
    strcpy(bad,text);strstr(bad,"A 0 0 0 255")[10]='4';CHECK(!gp_session_profile_parse(bad,n,&p));
    strcpy(bad,text);strstr(bad,"S 16 -1 1 0")[10]='1';CHECK(!gp_session_profile_parse(bad,n,&p));
    strcpy(bad,text);strcat(bad,"X");CHECK(!gp_session_profile_parse(bad,n+1,&p));
    CHECK(!gp_session_profile_parse(text,GP_SESSION_PROFILE_MAX+1,&p));
    used=snprintf(bad,sizeof bad,"WGP-SESSION-1\n3/65535/65535/65535\nK 304\n");
    for(i=0;i<64;i++)used+=snprintf(bad+used,sizeof bad-(size_t)used,"S %zu -2147483648 2147483647 2147483647\n",i);
    used+=snprintf(bad+used,sizeof bad-(size_t)used,"B 0 304\nEND\n");
    CHECK(used>1024&&used<GP_SESSION_PROFILE_MAX&&gp_session_profile_parse(bad,(size_t)used,&p)&&p.schema.axis_count==64);
    puts("Anonymous profile: exact complete schema, strict parser, maximum axes and rejection passed");return 0;
}
