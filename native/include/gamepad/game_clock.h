#ifndef GAMEPAD_GAME_CLOCK_H
#define GAMEPAD_GAME_CLOCK_H
#include <stdbool.h>
#include <stdint.h>

/* Optional clock-only helper. Times are nonnegative monotonic nanoseconds
 * supplied by the caller; no sleeps, device I/O, allocation or OS clock.
 * One simulation step per due call; overdue ticks are skipped rather than
 * replaying the latest input over an unbounded catch-up burst. */
typedef struct {
    int64_t start_ns,last_ns;
    uint64_t next_index;
    unsigned hz;
    bool valid;
} gp_game_clock;

typedef enum {GP_GAME_CLOCK_INVALID=-1,GP_GAME_CLOCK_WAIT=0,GP_GAME_CLOCK_DUE=1} gp_game_clock_result;

/* Rate 1..1000 Hz. Tick zero is due immediately at start_ns. */
bool gp_game_clock_init(gp_game_clock *,int64_t start_ns,unsigned hz);
/* Absolute deadline, rounded up to the nearest nanosecond. False if
 * uninitialized or the next deadline cannot be represented. */
bool gp_game_clock_deadline(const gp_game_clock *,int64_t *deadline_ns);
/* On DUE, return number of older ticks skipped and advance the deadline.
 * On WAIT, no tick is consumed. Backwards time invalidates the clock. */
gp_game_clock_result gp_game_clock_take(gp_game_clock *,int64_t now_ns,uint64_t *skipped);
#endif
