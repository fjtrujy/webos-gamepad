#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include "gamepad/events.h"
#include "gamepad/mapping.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/resource.h>

/* Synthetic CPU benchmark. No inventory, actual devices or IPC. */
int main(int argc,char **argv)
{
    gp_snapshot initial = {0}, state;
    gp_event_stream streams[4];
    gp_mapping mapping = {0};
    gp_mapped_state output;
    unsigned run, i, j, n, players=4;
    const unsigned rounds = 250000;
    uint64_t checksum = 0;
    struct rusage usage;
    if(argc==2&&strlen(argv[1])==1&&argv[1][0]>='2'&&argv[1][0]<='4')players=(unsigned)(argv[1][0]-'0');
    else if(argc!=1){fputs("Usage: gamepad-benchmark [2|3|4]\n",stderr);return 2;}
    for (i = 0; i < GP_ACTION_COUNT; ++i) {
        if (!gp_snapshot_add_button(&initial, 0x130 + i, false)) return 1;
        mapping.buttons[i] = (gp_button_binding){(uint16_t)(0x130 + i), (uint8_t)i};
    }
    mapping.button_count = GP_ACTION_COUNT;
    for (i = 0; i < GP_LOGICAL_AXIS_COUNT; ++i) {
        int32_t minimum = i < 4 ? -32768 : 0;
        if (!gp_snapshot_add_axis(&initial, i, 0, minimum, 32767, 0)) return 1;
        mapping.axes[i] = (gp_axis_binding){(uint16_t)i, (uint8_t)i,
            i < 4 ? GP_AXIS_CENTERED : GP_AXIS_UNIPOLAR, 5, false, minimum, 32767, 0};
    }
    mapping.axis_count = GP_LOGICAL_AXIS_COUNT;
    printf("%u players, 16 buttons + 6 axes each; %u frames/run\n",players,rounds*players);
    printf("Snapshot: %zu bytes; stream: %zu bytes; mapping: %zu bytes; mapped state: %zu bytes\n",
        sizeof(gp_snapshot), sizeof(gp_event_stream), sizeof(gp_mapping), sizeof(gp_mapped_state));
    for (run = 0; run < 3; ++run) {
        clock_t start, finish;
        double elapsed;
        for (i = 0; i < players; ++i)
            if (!gp_event_stream_init(&streams[i], &initial)) return 1;
        start = clock();
        if (start == (clock_t)-1) return 1;
        for (n = 0; n < rounds; ++n)
            for (i = 0; i < players; ++i) {
                unsigned code = (n + i) % GP_ACTION_COUNT;
                bool pressed = ((n / GP_ACTION_COUNT + i) & 1) != 0;
                if (gp_event_stream_feed(&streams[i], (gp_event){GP_EV_KEY, (uint16_t)(0x130 + code), pressed}) != GP_EVENT_PENDING)
                    return 2;
                for (j = 0; j < GP_LOGICAL_AXIS_COUNT; ++j) {
                    int32_t value = (int32_t)((n * 17u + i * 31u + j * 7u) & 32767u);
                    if (j < 4 && ((n + i) & 1)) value = -value;
                    if (gp_event_stream_feed(&streams[i], (gp_event){GP_EV_ABS, (uint16_t)j, value}) != GP_EVENT_PENDING)
                        return 2;
                }
                if (gp_event_stream_feed(&streams[i], (gp_event){GP_EV_SYN, GP_SYN_REPORT, 0}) != GP_EVENT_FRAME ||
                    !gp_event_stream_snapshot(&streams[i], &state) ||
                    !gp_map_snapshot(&mapping, &state, &output)) return 2;
                if (output.buttons_available != 0xffffu || output.axes_available != 63u ||
                    ((output.buttons_pressed >> code) & 1u) != (unsigned)pressed) return 2;
                checksum += output.buttons_pressed + (uint16_t)output.axes[n % GP_LOGICAL_AXIS_COUNT];
            }
        finish = clock();
        if (finish == (clock_t)-1 || finish <= start) return 1;
        elapsed = (double)(finish - start) / CLOCKS_PER_SEC;
        printf("Run %u: %.6f CPU seconds, %.0f frames/s, %.3f us/frame\n",
            run + 1, elapsed, (rounds * players) / elapsed, elapsed * 1e6 / (rounds * players));
    }
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
#ifdef __APPLE__
        printf("Process peak RSS: %.1f KiB\n", (double)usage.ru_maxrss / 1024);
#else
        printf("Process peak RSS: %ld KiB (Linux)\n", usage.ru_maxrss);
#endif
    }
    printf("Checksum: %llu\n", (unsigned long long)checksum);
    return 0;
}
