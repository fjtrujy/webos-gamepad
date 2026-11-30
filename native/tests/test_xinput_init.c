#include "gamepad/xinput_init.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%d: %s\n",__LINE__,#x); exit(1); } } while (0)
static const uint8_t descriptor[] = {
    0x12,0x01,0x00,0x02,0xff,0xff,0xff,0x40,0x5e,0x04,0x8e,0x02,0x10,0x01,0x01,0x02,
    0x00,0x01,0x09,0x02,0x30,0x00,0x01,0x01,0x00,0xa0,0xfa,0x09,0x04,0x00,0x00,0x02,
    0xff,0x5d,0x01,0x00,0x10,0x21,0x10,0x01,0x01,0x24,0x81,0x14,0x03,0x00,0x03,0x13,
    0x01,0x08,0x03,0x00,0x07,0x05,0x81,0x03,0x20,0x00,0x04,0x07,0x05,0x01,0x03,0x20,0x00,0x08
};
typedef struct { unsigned checks, queries; bool valid, remove; int count; } fixture;
static bool check(void *ctx) { fixture *f=ctx; ++f->checks; return f->valid; }
static int query(void *ctx,uint8_t data[GP_XINPUT_INIT_LENGTH]) {
    fixture *f=ctx; ++f->queries; memset(data,0xab,GP_XINPUT_INIT_LENGTH);
    if (f->remove) f->valid=false;
    return f->count;
}
int main(void) {
    gp_device d={.bus=3,.vendor=0x045e,.product=0x028e,.version=0x0110};
    uint8_t altered[sizeof descriptor]; size_t i;
    fixture f={0,0,true,false,20}; gp_xinput_init_io io={&f,check,query};
    gp_xinput_init_attempt a={0};
    CHECK(gp_xinput_clone_fingerprint(&d,"Sony","Controller","xpad",descriptor,sizeof descriptor));
    for(i=0;i<sizeof descriptor;i++) {
        memcpy(altered,descriptor,sizeof altered); altered[i]^=1;
        CHECK(!gp_xinput_clone_fingerprint(&d,"Sony","Controller","xpad",altered,sizeof altered));
        CHECK(!gp_xinput_clone_fingerprint(&d,"Sony","Controller","xpad",descriptor,i));
    }
    CHECK(!gp_xinput_clone_fingerprint(&d,"Microsoft","Controller","xpad",descriptor,sizeof descriptor));
    CHECK(!gp_xinput_clone_fingerprint(&d,"Sony","PS3 Controller","xpad",descriptor,sizeof descriptor));
    CHECK(!gp_xinput_clone_fingerprint(&d,"Sony","Controller","hid-generic",descriptor,sizeof descriptor));
    d.bus=5; CHECK(!gp_xinput_clone_fingerprint(&d,"Sony","Controller","xpad",descriptor,sizeof descriptor)); d.bus=3;
    d.version=1; CHECK(!gp_xinput_clone_fingerprint(&d,"Sony","Controller","xpad",descriptor,sizeof descriptor));
    CHECK(gp_xinput_initialize(&io,&a,false)==GP_XINPUT_INIT_CONFIRMATION_REQUIRED && !f.checks && !f.queries);
    f.valid=false; CHECK(gp_xinput_initialize(&io,&a,true)==GP_XINPUT_INIT_CHANGED && !a.attempted && !f.queries);
    f.valid=true; CHECK(gp_xinput_initialize(&io,&a,true)==GP_XINPUT_INIT_OK && f.queries==1 && a.attempted);
    CHECK(gp_xinput_initialize(&io,&a,true)==GP_XINPUT_INIT_ALREADY_ATTEMPTED && f.queries==1);
    for (int n=-1;n<=21;n++) if(n!=20) {
        a=(gp_xinput_init_attempt){0}; f=(fixture){0,0,true,false,n};
        CHECK(gp_xinput_initialize(&io,&a,true)==GP_XINPUT_INIT_UNCERTAIN && a.attempted && f.queries==1);
        CHECK(gp_xinput_initialize(&io,&a,true)==GP_XINPUT_INIT_ALREADY_ATTEMPTED && f.queries==1);
    }
    a=(gp_xinput_init_attempt){0}; f=(fixture){0,0,true,true,20};
    CHECK(gp_xinput_initialize(&io,&a,true)==GP_XINPUT_INIT_UNCERTAIN && a.attempted && f.queries==1);
    puts("XInput clone fingerprint and one-shot transaction passed"); return 0;
}
