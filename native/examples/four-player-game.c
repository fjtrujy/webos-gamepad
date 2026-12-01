#define _POSIX_C_SOURCE 200809L
#include "gamepad/multiplayer.h"
#include "gamepad/button_profile.h"
#include "gamepad/action_tracker.h"
#include "gamepad/game_input.h"
#include "gamepad/game_clock.h"
#include <inttypes.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Minimal fixed-step game loop. Explicit profile and event selection;
 * no SDL, grabs, injection, automatic reassignment or feedback writes. */
typedef struct {
    gp_device device;
    gp_controller_profile profile;
    int32_t x, y;
    unsigned actions;
    bool ready;
    gp_action_tracker input;
} player;

static int32_t clamp(int32_t value)
{ return value < 0 ? 0 : value > 10000 ? 10000 : value; }

static void feed(player *p,const gp_snapshot *state)
{
    gp_mapped_state mapped;
    if(!state||!gp_controller_profile_map(&p->profile,&p->device,state,&mapped))
        gp_action_tracker_feed(&p->input,NULL);
    else gp_action_tracker_feed(&p->input,&mapped);
}

static void consume(player *p,const gp_action_frame *input)
{
    gp_mapped_state mapped;
    int32_t x=0,y=0;
    if(!input||!input->ready){p->ready=false;return;}
    mapped=input->state;
    p->ready=true;
    /* The game consumes confirmed transitions even when a short pulse
     * has ended before this tick. Discard a discontinuous edge batch. */
    if(!input->discontinuity&&!input->saturated){
        unsigned n=input->presses[GP_SOUTH];
        p->actions=n>UINT_MAX-p->actions?UINT_MAX:p->actions+n;
    }
    if (mapped.axes_available & (UINT32_C(1) << GP_LEFT_X)) x = mapped.axes[GP_LEFT_X] / 512;
    else {
        if (mapped.buttons_pressed & (UINT32_C(1) << GP_LEFT)) x -= 64;
        if (mapped.buttons_pressed & (UINT32_C(1) << GP_RIGHT)) x += 64;
    }
    if (mapped.axes_available & (UINT32_C(1) << GP_LEFT_Y)) y = mapped.axes[GP_LEFT_Y] / 512;
    else {
        if (mapped.buttons_pressed & (UINT32_C(1) << GP_UP)) y -= 64;
        if (mapped.buttons_pressed & (UINT32_C(1) << GP_DOWN)) y += 64;
    }
    p->x = clamp(p->x + x); p->y = clamp(p->y + y);
}

static void step(player *p)
{
    gp_action_frame input;
    consume(p,gp_action_tracker_take(&p->input,&input)?&input:NULL);
}

static void frame(void *context,unsigned index,gp_player_status status,const gp_snapshot *state)
{
    player *players=context;
    feed(&players[index],status==GP_PLAYER_READY?state:NULL);
}

static bool read_inventory(gp_device *devices, size_t *count)
{
    FILE *f = fopen("/proc/bus/input/devices", "r");
    gp_result result;
    if (!f) return false;
    result = gp_inventory_read(f, sizeof(unsigned long) * CHAR_BIT, devices, GP_MAX_DEVICES, count);
    fclose(f);
    return result == GP_OK;
}

#define NS_PER_MS INT64_C(1000000)
#define NS_PER_SECOND INT64_C(1000000000)
static int64_t monotonic_ns(void)
{
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts)||ts.tv_sec<0||ts.tv_nsec<0||ts.tv_nsec>=NS_PER_SECOND||
       (uint64_t)ts.tv_sec>(uint64_t)(INT64_MAX-ts.tv_nsec)/NS_PER_SECOND)return -1;
    return (int64_t)ts.tv_sec*NS_PER_SECOND+ts.tv_nsec;
}
static int64_t minimum(int64_t a,int64_t b){return a<b?a:b;}
static void report(const player *players,unsigned count)
{
    for(unsigned i=0;i<count;i++)printf("P%u %s x=%ld y=%ld actions=%u\n",i+1,
        players[i].ready?"ready":"unavailable",(long)players[i].x,(long)players[i].y,players[i].actions);
}

static bool assign_profile(const char *path,gp_game_input *input,unsigned slot,player *p)
{
    char text[GP_SESSION_PROFILE_MAX + 1];
    gp_session_profile session;
    FILE *f = fopen(path, "rb");
    size_t n;
    bool ok;
    if (!f) return false;
    n = fread(text, 1, sizeof(text), f);
    ok = !ferror(f) && n <= GP_SESSION_PROFILE_MAX;
    fclose(f);
    if(!ok)return false;
    if(gp_session_profile_parse(text,n,&session)){
        fprintf(stderr,"Player %u: using explicit anonymous mapping; verify physical controls\n",slot+1);
        return gp_game_input_assign_session(input,slot,&p->device,&session)==GP_SNAPSHOT_OK;
    }
    return gp_controller_profile_parse(text,n,&p->profile)&&gp_game_input_assign(input,slot,&p->device,&p->profile)==GP_SNAPSHOT_OK;
}

static int self_test(void)
{
    player p[GP_PLAYER_COUNT] = {0};
    gp_snapshot state[GP_PLAYER_COUNT] = {0};
    unsigned i, n;
    for (i = 0; i < GP_PLAYER_COUNT; ++i) {
        char text[256];
        int size;
        p[i].device.bus = 5; p[i].device.vendor = 1356;
        p[i].device.product = 616; p[i].device.version = 1;
        snprintf(p[i].device.unique, sizeof(p[i].device.unique), "02:00:00:00:00:%02X", i + 1);
        size = snprintf(text, sizeof(text), "WGP-PAD-1\n%s/5/1356/616/1/304,547\nP %u\nB 0 304\nB 15 547\nEND\n",
            p[i].device.unique, i + 1);
        if (size < 0 || (size_t)size >= sizeof(text) ||
            !gp_controller_profile_parse(text, (size_t)size, &p[i].profile) ||
            !gp_snapshot_add_button(&state[i], 304, false) ||
            !gp_snapshot_add_button(&state[i], 547, false)) return 1;
    }
    for (n = 0; n < 1000; ++n) {
        unsigned selected = n % GP_PLAYER_COUNT;
        for (i = 0; i < GP_PLAYER_COUNT; ++i) {
            state[i].buttons[0].pressed = i == selected;
            state[i].buttons[1].pressed = i == selected;
            feed(&p[i], &state[i]);
            step(&p[i]);
        }
    }
    for (i = 0; i < GP_PLAYER_COUNT; ++i) {
        if (p[i].x != 10000 || p[i].y != 0 || p[i].actions != (i == 0 ? 249u : 250u)) return 2;
        frame(p, i, GP_PLAYER_INPUT_LOST, NULL);
        state[i].buttons[0].pressed = true;
        n = p[i].actions;
        feed(&p[i], &state[i]);step(&p[i]);
        if (p[i].actions != n) return 3;
        /* A complete press/release between game ticks must still count. */
        state[i].buttons[0].pressed=false;feed(&p[i],&state[i]);
        state[i].buttons[0].pressed=true;feed(&p[i],&state[i]);
        state[i].buttons[0].pressed=false;feed(&p[i],&state[i]);step(&p[i]);
        if(p[i].actions!=n+1)return 4;
        feed(&p[i],NULL);step(&p[i]);
        if (p[i].ready) return 5;
    }
    puts("Four-player game loop: isolated movement, action edges and loss reset passed");
    return 0;
}

int main(int argc, char **argv)
{
    gp_device *devices;
    player players[GP_PLAYER_COUNT] = {0};
    gp_multiplayer *manager = NULL;
    gp_game_input *input = NULL;
    size_t count = 0, selected, matches, j;
    unsigned i, limit, seconds;
    char *end;
    unsigned long requested;
    int result = 1;
    if (argc == 2 && !strcmp(argv[1], "--self-test")) return self_test();
    if (argc == 2 && !strcmp(argv[1], "--help")) {
        puts("Usage: gamepad-four-player seconds eventN profile.txt|--suggest [eventN profile.txt|--suggest ...]\n"
             "1..60 seconds; one to four explicit WGP-PAD-1, WGP-PAD-2 or WGP-SESSION-1 profiles, or opt-in Linux layout suggestions.\n"
             "Player numbers by argument order; suggestions require physical verification.\n"
             "Read-only; --self-test requires no devices.");
        return 0;
    }
    if (argc < 4 || argc > 10 || argc % 2) return 2;
    errno = 0; requested = strtoul(argv[1], &end, 10);
    if (errno || *end || requested < 1 || requested > 60) return 2;
    seconds = (unsigned)requested;
    limit = (unsigned)(argc - 2) / 2;
    devices = calloc(GP_MAX_DEVICES, sizeof(*devices));
    manager = gp_multiplayer_create();
    input = gp_game_input_create(manager);
    if (!devices || !input || !read_inventory(devices, &count)) goto done;
    for (i = 0; i < limit; ++i) {
        selected = matches = 0;
        for (j = 0; j < count; ++j)
            if (!strcmp(devices[j].event, argv[2 + i * 2])) { selected = j; ++matches; }
        if (matches != 1) goto done;
        players[i].device = devices[selected];
        if(!strcmp(argv[3+i*2],"--suggest")){
            gp_mapping_template kind;
            if(gp_game_input_assign_suggested(input,i,&players[i].device,&kind)!=GP_SNAPSHOT_OK)goto done;
            fprintf(stderr,"Player %u: using explicit %s suggestion; verify physical controls\n",i+1,kind==GP_TEMPLATE_LEGACY_DS3_USB?"legacy DS3 USB":kind==GP_TEMPLATE_LEGACY_DS3_MTK_BT?"provisional MTK Bluetooth DS3":"standard Linux");
        }else{
            if(!assign_profile(argv[3+i*2],input,i,&players[i]))goto done;
            if(players[i].profile.player&&players[i].profile.player!=i+1)
                fprintf(stderr,"Player %u: explicit argument order overrides suggested reservation\n",i+1);
        }
        players[i].x = players[i].y = 5000;
    }
    /* Poll input between absolute 60 Hz simulation deadlines, rather
     * than sleeping a relative frame duration after doing work. */
    {
        gp_game_clock clock;
        int64_t start=monotonic_ns(),now,previous,stop,full,loss,next,wake,report_due;
        uint64_t ticks=0,skipped_total=0,skipped;
        if(start<0||start>INT64_MAX-62*NS_PER_SECOND||!gp_game_clock_init(&clock,start,60))goto done;
        stop=start+(int64_t)seconds*NS_PER_SECOND;
        full=loss=report_due=previous=start;
        for(;;){
            gp_multiplayer_ready ready,pending;
            gp_game_clock_result step_result;
            int rc,timeout;
            now=monotonic_ns();if(now<previous)goto done;previous=now;
            if(now>=stop)break;
            if(!gp_game_clock_deadline(&clock,&next))goto done;
            pending=gp_game_input_lost(input);
            wake=minimum(stop,minimum(full,next));
            if(pending.primary||pending.auxiliary)wake=minimum(wake,loss);
            timeout=wake<=now?0:(int)((wake-now+NS_PER_MS-1)/NS_PER_MS);
            rc=gp_game_input_wait(input,timeout,&ready);
            if(rc<0){if(errno==EINTR)continue;goto done;}
            now=monotonic_ns();if(now<previous)goto done;previous=now;
            if(now>=stop)break;
            if(now>=full){
                if(!read_inventory(devices,&count)||!gp_game_input_reconcile(input,devices,count)){
                    gp_game_input_suspend(input);goto done;
                }
                now=monotonic_ns();if(now<previous)goto done;previous=now;
                if(now>=stop)break;
                ready.primary=(1u<<GP_PLAYER_COUNT)-1u;ready.auxiliary=(1u<<GP_PLAYER_AUX_COUNT)-1u;
                full=now+GP_PLAYER_WAIT_MAX_MS*NS_PER_MS;
            }
            if(now>=loss){
                pending=gp_game_input_lost(input);ready.primary|=pending.primary;ready.auxiliary|=pending.auxiliary;
                loss=now+GP_PLAYER_LOSS_RETRY_MS*NS_PER_MS;
            }
            gp_game_input_pump_ready(input,ready);
            now=monotonic_ns();if(now<previous)goto done;previous=now;
            if(now>=stop)break;
            step_result=gp_game_clock_take(&clock,now,&skipped);
            if(step_result==GP_GAME_CLOCK_INVALID)goto done;
            if(step_result==GP_GAME_CLOCK_DUE){
                ++ticks;skipped_total+=skipped;
                for(i=0;i<limit;i++){
                    gp_game_frame state;
                    consume(&players[i],gp_game_input_take(input,i,&state)?&state.actions:NULL);
                }
                if(now>=report_due){report(players,limit);report_due=now+NS_PER_SECOND;}
                if(ferror(stdout))goto done;
            }
        }
        report(players,limit);
        printf("Simulation ticks=%" PRIu64 " skipped=%" PRIu64 " (not an input-loss counter)\n",ticks,skipped_total);
        if(ferror(stdout))goto done;
    }
    result = 0;
done:
    if (result) fputs("Unable to initialize or continue selected gamepad session\n", stderr);
    gp_game_input_destroy(input);
    gp_multiplayer_destroy(manager);
    free(devices);
    return result;
}
