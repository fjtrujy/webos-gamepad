# Native persistent capture performance

## Scheduler

Previously the broker waited on the IPC socket in 10 ms increments and
pumped every selected reader even if none was ready. The new scheduler
polls the control socket together with the four owned input descriptors.
Only readable/error/hangup slots are pumped, with the original rotating
order and 256-record-per-reader bound. A 250 ms full sweep preserves
periodic identity and inventory checks. A separate 10 ms timer is armed
only while at least one player is in input-lost state, so resync can
complete after an exactly full read batch even without further events.
Lease, broker lifetime and control-request deadlines bound the wait.
No changes to LS2 or the existing fixed 500 ms capture-window path.
No additional device permission or hardware writes.

## Reproduce

On macOS or Linux:

    cmake -S . -B build/capture-perf -DGAMEPAD_BUILD_BENCHMARKS=ON -DCMAKE_BUILD_TYPE=Release
    cmake --build build/capture-perf --parallel --target gamepad-capture-benchmark
    for workload in idle active staggered; do
      for mode in tick ready batch; do
        build/capture-perf/gamepad-capture-benchmark "$mode" "$workload" 4 500
      done
    done

The standalone C benchmark forks a producer with nonblocking pipes and
sends three event records per frame (button, axis, SYN_REPORT). Each
controller produces 125 frames/s. Active frames are simultaneous;
staggered frames are separated by 2 ms for four players. Idle sends
no input. A separate control pipe triggers periodic JSON reads at
about 250 ms. The consumer uses the real event pump, multiplayer
manager and capture counters. Each active run checks every player's
frame/transition count against the expected count and requires zero
reported lost frames. The timestamp is taken just before writing
the frame; measured latency ends at its native frame callback.
The producer remains alive until the consumer verifies all counts.

The tick mode models the former 10 ms all-reader scheduler, and ready
uses the shared poll helper. Both include full sweeps at control reads.
The benchmark does not run the complete authenticated broker or
actual evdev/sysfs checks, LS2, rendering, USB or Bluetooth transport.
CPU time and peak RSS are for the benchmark consumer process (not the
producer), including benchmark bookkeeping; RSS is not broker RSS.
These are synthetic local measurements, not TV measurements. They
are not hard real-time guarantees or performance acceptance thresholds.

## Measurements (2026-12-01)

Release build, Linux ARM64 container on Apple Silicon Mac, 500 cycles,
four players, approximately 4 seconds per run. CPU time is ms over
the entire run. Latency is milliseconds. Each active run processed
all 2,000 frames and 2,000 button transitions. Idle processed zero.

| Workload | Mode | Poll calls | Reader pumps | CPU ms | p50 ms | p95 ms | p99 ms | Peak RSS KiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Idle | tick | 343 | 1444 | 25.249 | — | — | — | 1280 |
| Idle | ready | 33 | 136 | 3.686 | — | — | — | 1280 |
| Active | tick | 344 | 1448 | 32.428 | 5.692 | 11.363 | 12.202 | 1280 |
| Active | ready | 529 | 2132 | 31.884 | 0.079 | 0.272 | 1.235 | 1280 |
| Staggered | tick | 344 | 1448 | 31.274 | 5.752 | 11.310 | 12.343 | 1280 |
| Staggered | ready | 1933 | 2131 | 75.040 | 0.074 | 0.269 | 0.809 | 1280 |

A subsequent sequential comparison on the same host found active CPU
10.242 vs 10.896 ms and p95 11.276 vs 0.065 ms; staggered CPU 10.795
vs 23.555 ms and p95 11.170 vs 0.047 ms. Host/VM load varies, so these
single samples are directional rather than statistically stable.
Mac native measurements show the same qualitative tradeoff: idle
CPU 11.277 vs 1.759 ms, simultaneous p95 10.362 vs 0.135 ms, and
staggered CPU 20.343 vs 45.147 ms. No RSS reduction demonstrated.

The benchmark-only batch mode waits up to 3 ms after partial readiness,
unless a control request or maintenance is due, and then collects
newly ready slots. In the repeated staggered four-player run its CPU
was 23.249 ms versus ready 23.555 ms, while p95 increased from 0.047
to 3.913 ms. It is not enabled in the production broker. We retain
immediate readiness for the low-latency path; staggered CPU overhead
requires actual ARMv7 evdev profiling before further tuning.

Two- and three-player runs (250 cycles, staggered) also accounted for
all 500/750 frames in both tick and ready modes. The deterministic
pipe regression additionally checks simultaneous control readiness,
selective round robin, a 256-record loss boundary, loss-only recovery,
hangup and expiry without pumping a closed lease. CI builds the
benchmark and verifies counts for 2/3/4 players in all three modes,
without asserting timing metrics on shared runners.

## Next measurements

On the target TV, after explicit permission for a temporary broker
pilot: use the same selected physical controllers, compare idle and
active CPU/RSS and real event counts, measure sysfs identity-check
cost and end-to-end LS2/UI latency, and characterize loss/recovery
under burst load. Preserve the current identity and lifetime guards.
No benchmark process, physical broker or new package has been run
on the TV.
