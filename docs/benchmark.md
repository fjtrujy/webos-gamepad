# Synthetic native benchmark

Build and run locally without controllers or TV:

```sh
cmake -S . -B build/benchmark -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=OFF -DGAMEPAD_BUILD_BENCHMARKS=ON
cmake --build build/benchmark --parallel
build/benchmark/gamepad-benchmark
build/benchmark/gamepad-benchmark 2
build/benchmark/gamepad-benchmark 3
```

By default, three runs of one million interleaved frames each, four independent
streams, 16 logical buttons and six axes per controller. Every frame
contains one button update, six axis updates, SYN_REPORT, snapshot
and full mapping. The benchmark checks the assigned button state and
availability masks and accumulates a deterministic checksum. It uses
process CPU time, not wall-clock or physical input latency. Peak RSS
is for the whole benchmark process, including runtime/loader.

## Baseline (2026-11-30)

Apple M1 Max, ARM64 macOS, AppleClang 17 release build:

| Run | CPU seconds | Frames/s | CPU microseconds/frame |
|---|---:|---:|---:|
| 1 | 0.309764 | 3,228,264 | 0.310 |
| 2 | 0.310441 | 3,221,224 | 0.310 |
| 3 | 0.309329 | 3,232,804 | 0.309 |

Linux aarch64, node:24-bookworm container, host Mac, GCC -O3:

| Run | CPU seconds | Frames/s | CPU microseconds/frame |
|---|---:|---:|---:|
| 1 | 0.350467 | 2,853,336 | 0.350 |
| 2 | 0.351432 | 2,845,501 | 0.351 |
| 3 | 0.349752 | 2,859,169 | 0.350 |

Both platforms: snapshot 1440 bytes, stream 2904 bytes, mapping
200 bytes, mapped state 24 bytes. Peak RSS: macOS 1344 KiB, Linux
1280 KiB. Checksum 176086349019 in both environments.

No performance threshold is asserted in CI; the benchmark is
opt-in and not shipped in the IPK. Results are not representative
of the TV's ARMv7 processor or real evdev, Bluetooth, LS2 or
graphical rendering latency. The eventual target benchmark must
measure those separately.

## Offline scaling check (2026-11-30)

ARM64 macOS release build; three runs per configuration, 250,000
frames per controller per run. Median results:

| Players | Frames/run | Mapped frames/s | CPU microseconds/frame | Peak RSS (KiB) |
|---:|---:|---:|---:|---:|
| 2 | 500,000 | 3,163,516 | 0.316 | 1,344 |
| 3 | 750,000 | 3,175,652 | 0.315 | 1,344 |
| 4 | 1,000,000 | 3,176,650 | 0.315 | 1,344 |

Checksums: 88043798223, 132063752289 and 176086349019 respectively.
The fixed-size stream array accounts for the identical allocation bound.
These are synthetic mapping throughput measurements, not controller
polling frequencies or end-to-end TV latency. The broker chroot workload
is a separate concurrency/selection-isolation test, not a benchmark of
actual controller event delivery.
