#include "gamepad/mapping.h"
#include "gamepad/event_reader.h"

/* External SDK consumer smoke test; requires no input devices. */
int main(void)
{
    gp_snapshot initial = {0}, current;
    gp_event_stream stream;
    gp_mapping map = {0};
    gp_mapped_state result;
    gp_linux_event_reader *reader = NULL;
    if (!gp_snapshot_add_button(&initial, 304, false) ||
        !gp_event_stream_init(&stream, &initial)) return 1;
    map.button_count = 1;
    map.buttons[0] = (gp_button_binding){304, GP_SOUTH};
    gp_event_stream_feed(&stream, (gp_event){GP_EV_KEY,304,1});
    gp_event_stream_feed(&stream, (gp_event){GP_EV_SYN,GP_SYN_REPORT,0});
    if (!gp_event_stream_snapshot(&stream, &current) ||
        !gp_map_snapshot(&map, &current, &result) ||
        result.buttons_pressed != (UINT32_C(1) << GP_SOUTH)) return 2;
    /* Link the platform adapter without opening an actual device. */
    if (gp_linux_event_fd(reader) != -1) return 3;
    gp_linux_event_close(reader);
    return 0;
}
