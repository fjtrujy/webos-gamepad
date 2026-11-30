# Native client library (development)

The C99 core is usable independently of the Svelte manager and does not
require SDL2. These are development APIs, not a stable ABI commitment.
Use the same compiler/ABI as the consumer (ARM EABI5 soft-float on the
primary webOS target). GPL license and upstream attribution remain.

## Build and link

With the project's pinned webOS SDK CMake toolchain, configure with
`-DGAMEPAD_REQUIRE_EVDEV=ON -DBUILD_TESTING=OFF`, build, and run
`cmake --install build --prefix /path/to/sdk`. The output contains
`lib/libgamepad_core.a`, public headers, and a CMake config. A CMake
consumer can use `find_package(WebOSGamepad CONFIG REQUIRED)` and
`target_link_libraries(my_game PRIVATE WebOSGamepad::core)`.
Non-Linux builds provide portable state/mapping logic but not live evdev.
The development CI archive also includes the SDK alongside the IPK;
the archive checksum and exact source commit are included in the same
artifact. Installed example sources are a standalone CMake consumer.

## Read-only event lifecycle

1. Parse fresh procfs inventory using `gp_inventory_read`.
2. Select an exact controller interface and open `gp_linux_event_open`.
3. Keep the handle associated with that instance, not its event number.
4. Poll the borrowed FD and call `gp_linux_event_pump` on readiness and
   periodically (including after a full bounded batch). Use the callback
   for each complete frame, including brief presses/releases.
5. On LOST, invalidate game input until resynchronized; on any failed
   pump, clear player state and close. Re-enumerate before explicit
   reassignment; never move the previous state to a reused event number.
6. Pass the current snapshot and explicit `gp_mapping` to
   `gp_map_snapshot`. Check availability masks; no unavailable control
   is treated as a supported neutral control. On failure clear state.

The optional `GAMEPAD_BUILD_EXAMPLES=ON` target builds
`gamepad-monitor eventN [seconds]`, a bounded read-only sample. It is
not shipped or started by the manager. Do not run it on the TV until
hardware validation is authorized.
The standalone monitor uses monotonic timing and may depend on librt
with older glibc; the production inventory helper and client smoke
binary remain libc-only.

### Mapping

Sixteen logical buttons match the manager editor's action order.
Four centered axes normalize to -32767..32767, two trigger axes to
0..32767; explicit ranges, center, inversion and rescaled deadzone
are validated. No guessed model-specific mapping, input injection,
global remapping or SDL2 dependency. The game owns player assignment
and mapping structs. UI localStorage profiles are not yet exported to
native consumers.

### Limitations

The reader validates fresh procfs and sysfs identity, FD metadata,
read-only ioctl capabilities and exact selected instance. The caller
must stop on disconnect; no auto-reopen. Reads are bounded at 256 events
per pump and loss recovery drains queued events before a fresh ioctl
snapshot; events arriving during ioctls can race a baseline (evdev does
not provide an atomic snapshot+stream barrier). No guarantee of lossless
input across overflow, startup or suspend. Physical driver behavior
and on-TV performance are untested. The LS2 manager remains on its
existing bounded snapshot API; no continuous IPC endpoint is enabled.
