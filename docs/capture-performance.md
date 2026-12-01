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

## Twelve-channel native SDK scheduling (2026-12-01)

The optional `gamepad-multiplayer-benchmark` uses twelve private pipes
and the real multiplayer readiness/dispatch APIs, with four primary,
four motion and four touch channels. It feeds committed synthetic
samples into the auxiliary trackers and verifies sequence numbers,
every expected frame, touch/click edge counts and motion sample counts.
It does not emulate evdev decoding, hardware latency, sysfs checks or
the complete broker; it is not installed or shipped in the IPK.

    cmake -S . -B build/capture-perf -DGAMEPAD_BUILD_BENCHMARKS=ON -DCMAKE_BUILD_TYPE=Release
    cmake --build build/capture-perf --target gamepad-multiplayer-benchmark
    for load in idle active mixed; do
      for mode in tick ready; do
        build/capture-perf/gamepad-multiplayer-benchmark "$mode" "$load" 500
      done
    done

500 cycles, ~4 seconds per run, 125 frames/s per active channel;
mixed is staggered primary/motion at 125 Hz and touch at 25 Hz.
Idle sends nothing. Tick pumps all channels every ~10ms, ready polls
only ready descriptors plus a 250ms full sweep. CPU is consumer process
time, latency ends after dispatch/tracker feed. Single local release-build
samples, not hard thresholds or physical performance guarantees:

| Host | Load | Frames | Tick / ready pumps | Tick / ready CPU ms | Tick / ready p95 ms |
| --- | --- | ---: | ---: | ---: | ---: |
| macOS | idle | 0 | 3924 / 192 | 6.565 / 0.621 | — |
| macOS | active | 6000 | 3960 / 6171 | 10.399 / 18.827 | 11.677 / 0.052 |
| macOS | mixed | 4400 | 4032 / 4584 | 8.464 / 47.296 | 11.552 / 0.025 |
| Linux ARM64 container | idle | 0 | 3972 / 192 | 20.851 / 0.983 | — |
| Linux ARM64 container | active | 6000 | 3912 / 6180 | 20.280 / 23.708 | 11.851 / 0.090 |
| Linux ARM64 container | mixed | 4400 | 3972 / 4589 | 12.946 / 62.012 | 11.646 / 0.065 |

Readiness lowers idle work and synthetic dispatch latency substantially,
but can increase consumer CPU under staggered loads. No adaptive policy
or event coalescing is selected based on these measurements. CI performs
short correctness runs of both modes and all workloads without asserting
timing. Physical ARMv7 CPU, event rate and latency remain unmeasured.

## Compact full snapshots and adaptive diagnostic polling

The broker advertises `encoding: compact-v1` when starting a persistent
capture. A matching LS2 service requests `--capture-read-compact`; a
broker without that field continues using the original `--capture-read`.
An unexpected encoding or malformed tuple fails closed, never retries a
native operation or falls back to local readers. The legacy command and
LS2 response shape remain unchanged. The compact wire carries the same
complete snapshots: button tuples `[code, pressed01]`, axis tuples
`[code, value, minimum, maximum, flat]`, and unchanged player counters.
Disconnected/lost state is null. The service validates exact tuple lengths,
ordered unique codes, numeric bounds and status, then expands to the
existing app-facing objects. No cached metadata or delta reconstruction.

Run `gamepad-capture-benchmark encode` for the four-player serialization
fixture (16 buttons, 6 axes per player, 10,000 serializations to /dev/null).
Linux ARM64: 4,113 bytes/read legacy vs 1,737 compact (57.8% less payload),
7.598 vs 7.727 CPU us/read. macOS: 14.064 vs 12.710 CPU us/read. This is
native serialization only, not a measured total IPC speedup. The LS2-to-UI
response still contains full objects. One client process is still spawned
per request; no persistent privileged connection or new transport is added.

The persistent diagnostic screen polls at 200 ms when active, 400 ms after
three quiet reads and 800 ms after six. Cumulative frame counts alone do
not reset the backoff. Changes in button transitions, changed-frame count,
state, loss, saturation or status do; a lost reader stays at 200 ms.
Identical snapshots keep their reference, and identical full readings do
not replace the UI array. Counter regression, saturation regression and
resurrection of a disconnected slot stop the session. Capture continues
at the broker during UI backoff. The slower display refresh is intentional
for the diagnostic, not a game-input latency target. No more than 800 ms
is deliberately waited between completed reads; the broker's existing
5s lease still fails closed on slow transport. A service restart invalidates
the token. All performance measurements on real webOS remain pending.

## Pinned device identity

The reader now establishes canonical sysfs path and major/minor agreement
at open, pins the input-directory and event-device inode and filesystem
identity, and rechecks the fd, current node, exact input directory and
class target before pumping. This catches event-number reuse and node
replacement while avoiding per-pump realpath and dev-attribute parsing.
Kernel device-number metadata is immutable for a live input instance;
this is not a guarantee against a malicious privileged host or arbitrary
changes between checks. Direct snapshot reads also verify inventory and
pinned identity before/after. No new privileges or hardware writes.

The opt-in Linux gamepad-identity-benchmark models both syscall
sequences using a private regular-filesystem fixture and /dev/null
opened read-only. Three runs (100,000 checks each, Linux ARM64 container,
release build): old 5.969/6.740/5.960 CPU us/check, pinned
2.950/3.382/2.933 us/check. Approximately 50% lower in this fixture;
not a measurement of sysfs, evdev, whole broker or target ARMv7.
