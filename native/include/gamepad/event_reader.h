#ifndef GAMEPAD_EVENT_READER_H
#define GAMEPAD_EVENT_READER_H
#include "gamepad/events.h"

/* Notifications carry committed state only; LOST has a NULL snapshot.
 * Snapshot pointers are borrowed for the duration of the callback.
 * Do not reenter, close, or mutate the reader from its callback. */
typedef void (*gp_frame_fn)(void *context, gp_event_result kind, const gp_snapshot *state);
typedef struct gp_linux_event_reader gp_linux_event_reader;

/* Read-only native client API. Open revalidates the selected procfs
 * candidate and exact sysfs/character-device identity. One owner per handle.
 * No grab, injection, configuration or automatic reopen. */
gp_snapshot_result gp_linux_event_open(const gp_device *selected, gp_linux_event_reader **out);
int gp_linux_event_fd(const gp_linux_event_reader *reader);
/* Nonblocking, bounded to 256 events per call. Call when readable and
 * periodically check device removal; a busy stream may need another pump.
 * On failure the handle is invalidated and must be closed. */
gp_snapshot_result gp_linux_event_pump(gp_linux_event_reader *reader, gp_frame_fn callback, void *context);
bool gp_linux_event_snapshot(const gp_linux_event_reader *reader, gp_snapshot *out);
void gp_linux_event_close(gp_linux_event_reader *reader);
#endif
