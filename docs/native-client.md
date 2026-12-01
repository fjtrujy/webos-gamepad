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
The optional diagnostic USB report decoder (`gamepad/ds3_input.h`) is
also portable and performs no I/O. It requires the caller to identify
the transport and device, accepts only the exact 49-byte report-ID-1
layout, and does not replace Linux evdev or interpret sensor calibration.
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
with older glibc; the production inventory helper remains libc-only. The SDK smoke
consumer exercises the monotonic auxiliary reader and permits librt.

### Mapping

The optional four-player owner `gp_multiplayer_create` provides explicit
assignment, rotating bounded pumps, per-slot status and snapshots, and
inventory reconciliation. Pass only a complete successful inventory;
on failure or suspend call `gp_multiplayer_suspend`. Duplicate event
nodes, HID parents or reported addresses cannot occupy different slots.
Reconciliation conservatively invalidates an ambiguous selected interface
(including multiple candidates with one reported address); it never
automatically selects an alternate or a newly plugged-in controller.
Disconnected reservations are held until explicitly released or assigned.
Use zero-based indices 0..3, clear gameplay state on loss/disconnect,
and call `gp_multiplayer_destroy` to close all readers.

Sixteen logical buttons match the manager editor's action order.
Four centered axes normalize to -32767..32767, two trigger axes to
0..32767; explicit ranges, center, inversion and rescaled deadzone
are validated. No guessed model-specific mapping, input injection,
global remapping or SDL2 dependency. The game owns player assignment
and mapping structs. The manager's button mapping preview has an
explicit **Export native button profile** action for identified,
unambiguous controllers. Copy its text exactly into a file consumed by
the native game. The export includes the reported controller address,
so keep it private if appropriate. It does not write a file or change
kernel mappings.

The `WGP-BUTTONS-1` format uses LF line endings and a final newline:

```text
WGP-BUTTONS-1
02:00:00:00:00:01/5/1356/616/1/304,305
0 304
1 305
END
```

The second line is address/bus/vendor/product/version/sorted button
codes (decimal numbers). Subsequent lines bind action indices from
`gp_action` to physical button codes. Read at most
`GP_BUTTON_PROFILE_MAX` bytes, call `gp_button_profile_parse`, then
`gp_button_profile_map` with the selected device and current
snapshot. The parser rejects invalid versions, identities, duplicate
bindings, malformed numbers, truncation and trailing data. Applying
requires the exact controller identity and button set; the caller must
resolve live identity conflicts.

The complete native profile export uses a separate versioned format:

```text
WGP-PAD-1
02:00:00:00:00:01/5/1356/616/1/304,305
P 2
B 0 304
B 1 305
A 0 0 -32768 32767 -12 5 1
A 4 2 0 255 0 0 0
END
```

`P` is the suggested logical player reservation (0 unassigned, 1..4).
`B` binds a logical button index to a physical code. `A` binds a
logical axis index (0..5), physical code, minimum, maximum, center,
deadzone percent and inversion flag. Trigger roles 4 and 5 are
unipolar and require center 0. Stick roles use explicit saved
compatible calibration or default center. Axis choices can be saved
in the manager for the exact identity, transport and full axis/button
capability signature. Export remains explicit. The C functions `gp_controller_profile_parse` and
`gp_controller_profile_map` validate the identity, button set and
bound axis ranges. The consumer must explicitly resolve player conflicts
and apply the mapping; no profile automatically assigns a player.

For digital D-pads reported as Linux HAT axes, the export becomes
`WGP-PAD-2` and may include roles 6 (horizontal) and 7 (vertical):

```text
A 6 16 -1 1 0 0 0
A 7 17 -1 1 0 0 0
```

These records require an exact HAT code 16..23, range -1..1, flat 0,
center 0 and deadzone 0. Optional inversion swaps the two directions.
They populate existing logical Left/Right and Up/Down button bits,
not new analog channels; diagonals are supported. Direct button
assignments for either direction of a mapped pair are mutually exclusive.
A malformed live HAT value invalidates the native mapped state. The UI
leaves an invalid pair unavailable rather than guessing. Profiles without
HAT bindings still export WGP-PAD-1, and both older formats remain readable.
Rebuild native clients against this SDK: gp_mapping has room for eight
bindings, while gp_mapped_state retains six analog channels and sixteen
logical buttons.

The manager also supports importing these formats into the selected
controller's mapping preview. Paste the original LF text, validate,
then explicitly replace the unsaved preview. Identity and ranges must
match; stored mappings remain unchanged until explicitly saved. The
player reservation is informational and a button-only import retains
existing axis choices.

Controllers lacking a reliable persistent identity can preview and edit
button and axis assignments within the current session, but cannot save
or export an identity-scoped profile. Preview mappings are invalidated
when the selected interface or corresponding capabilities change.

**Export session mapping** produces `WGP-SESSION-1`, also importable into
the unsaved preview for any explicitly selected compatible interface.
It deliberately omits address, event node, device name, live input and
player reservation. The header records the reported transport/model,
sorted complete button set (`K`) and every axis's code, minimum,
maximum and flat (`S`), including unbound axes. For example:

```text
WGP-SESSION-1
3/1356/616/1
K 304,305
S 0 0 255 4
B 0 304
A 0 0 0 255 128 5 0
END
```

The 4096-byte bounded format uses the same logical B/A records as the
identity-scoped profile, including optional HAT bindings.
`gp_session_profile_parse` validates the complete schema and mapping;
`gp_session_profile_map` checks the reported model and exact capability
set, independently of order. Neither treats these as unique identity.
Verify physical controls even when the schema matches. The game input
owner's `gp_game_input_assign_session` performs this check on the pinned
opening snapshot before accepting a mapping. No automatic selection,
storage, persistent association or global remapping is performed.

### Four-player game-loop example

For new games, `gamepad/game_input.h` combines explicit multiplayer
ownership, mapping and the action/motion/touch accumulators. Construct
an empty `gp_multiplayer` (with the auxiliary constructor only when
needed), then borrow it exclusively via `gp_game_input_create`. Assign
an empty slot using `gp_game_input_assign` and a validated exported
profile, or `gp_game_input_assign_mapping` for an explicitly selected
session-only mapping. No address-based persistence is inferred for the
latter. A failed initial mapping closes that slot; replacement requires
an explicit release. The wrapper copies the mapping.

`gamepad/mapping_template.h` exposes `gp_mapping_suggest` for editable
session-only suggestions based on reported model and actual capabilities,
matching the app's template policy. It requires the complete standard
face-button cluster or the exact legacy DS3 USB capability shape. Stick
pairs must both exist; hat directions never conflict with direct D-pad
buttons. Triggers are only suggested for the exact modern PlayStation
signature, never for a generic device or legacy DS3 pressure axes. A
shared exported fixture checks C/TypeScript parity. These suggestions
are not hardware authentication or verified physical button layouts.
`gp_game_input_assign_suggested` is an explicit opt-in that evaluates
the template on the pinned initial snapshot, not an earlier cached one.
The live example accepts `--suggest` instead of a profile filename for
each explicitly chosen event interface; no template is applied by default.

Pump using `gp_game_input_pump_ready` (primary channels first), or
`gp_game_input_pump` for all channels, and consume one `gp_game_frame`
per player per game tick via `gp_game_input_take`. The three transport
statuses are independent of their consumer-ready flags: an invalid HAT
value can invalidate a mapped frame without physical disconnection.
Check readiness, discontinuity and saturation before using accumulated
edges. Explicit auxiliary enable seeds a fresh baseline; a primary
disconnect invalidates both sensors. A sensor failure leaves the other
channels intact. Neither loss nor reconnect causes implicit assignment.
Use `gp_game_input_wait` and `gp_game_input_lost` with the readiness
deadlines described below, and reconcile complete inventories. Suspend
when inventory cannot be obtained. Destroy the wrapper before destroying
its borrowed manager. No feedback writes, device injection or threads.

The installed SDK includes `four-player-game.c`. Build the examples
with `find_package(WebOSGamepad CONFIG REQUIRED)`, then run:

```sh
gamepad-four-player --self-test
# On the target, with explicitly selected event nodes and exported profiles:
gamepad-four-player 10 event7 player1.txt event8 player2.txt
```

The self-test needs no input devices. The live example accepts one to
four explicit WGP-PAD-1 or WGP-PAD-2 files (at most 1024 bytes each), or
WGP-SESSION-1 files (at most 4096 bytes each). Argument order
selects player slots, regardless of the suggested reservation in the
profile. It verifies the complete inventory, selected identity and
profile capabilities before using input, then periodically reconciles
the inventory and pumps each reader. Missing or lost input clears the
action baseline, without automatically reopening another device.

The live sample uses `gp_game_input` and a simple fixed-step movement/action loop and prints
positions and accumulated rising-edge counts. A per-player
`gp_action_tracker` (include `gamepad/action_tracker.h`) is fed every
validated mapped frame, including a complete press/release between
game ticks. Initialize the tracker to zero and feed the initial mapped
snapshot as a baseline. Consume with `gp_action_tracker_take`; it
returns current mapped state and per-action press/release counts since
the last take. Counters saturate and flag overflow. A NULL or invalid
frame clears pending edges and current state, flags discontinuity, and
requires a new baseline. Availability changes also invalidate the old
edge batch. Reset the tracker when changing mappings or selected devices.
The example discards discontinuous or saturated batches; this avoids
guessing actions across gaps, not reconstruction of lost events.

Its 60 Hz sleep is illustrative, not a real-time scheduler; processing
overhead adds to the interval. The tracker captures transitions delivered
by the reader, not events already lost in the kernel. It is single-owner
and allocation-free; it does not preserve the exact ordering of edges
within the consumed batch. The example does not render graphics, change
Bluetooth settings or write to devices.
The source is included in the SDK, not a new executable in the IPK.

### Reader limitations

The reader validates fresh procfs and sysfs identity, FD metadata,
read-only ioctl capabilities and exact selected instance. The caller
must stop on disconnect; no auto-reopen. Reads are bounded at 256 events
per pump and loss recovery drains queued events before a fresh ioctl
snapshot; events arriving during ioctls can race a baseline (evdev does
not provide an atomic snapshot+stream barrier). No guarantee of lossless
input across overflow, startup or suspend. Physical driver behavior
and on-TV performance are untested. The LS2 manager offers snapshots
and optional bounded event windows; no persistent continuous IPC
endpoint is enabled.

### Multi-controller capture accumulator

`gamepad/capture.h` provides a caller-owned zero-initialized capture over an
empty dedicated `gp_multiplayer` manager. Begin opens all selected readers
transactionally; pump accumulates per-slot frame, change, transition and loss
counters, saturating instead of wrapping. End closes readers and clears state.
The caller must not otherwise mutate the manager while capture borrows it.
`gp_linux_capture_window` is a Linux-only 500 ms shared polling window; the
app's broker uses it for `input/capture`. No persistence between IPC requests.

### Experimental feedback safety session

`gamepad/feedback_session.h` provides a portable, injected-adapter policy
for bounded motor pulses (100–2000 ms) and four verified player LEDs.
It requires explicit confirmation, independently advertised rumble slots
and a verified LED mapping, not just a controller model or LED count.
It preserves the initial LED mask and restores it only if the owned handle
is still valid and the readback has not been changed by another owner.
Identity failure is latched. An uncertain operation blocks further commands;
cleanup consumes the session without retrying an uncertain stop. The future
adapter must enforce duration in the kernel/hardware and own its effect ID.
There is no physical write adapter or LS2 feedback endpoint yet. All positive
feedback tests use injected fixtures; hardware support is not established.

### Linux force feedback and DS3 player LED adapters (experimental)

The private feedback adapters now implement the Linux ABI and per-channel
ownership policy. The hardware-facing entry points in
`native/src/linux_ff_internal.h` and `native/src/linux_leds_internal.h` are
compiled only with `GAMEPAD_EXPERIMENTAL_FEEDBACK=ON`; default builds return
unsupported. They are intentionally not installed as public API headers and
are not accessible through the broker, LS2 or the UI. The normal IPK and
SDK build keep this flag off. The experimental build is compiled for the
legacy ARM toolchain and exercised with injected I/O, not live controllers.

Force feedback opens only a fresh inventory-classified evdev gamepad with
an owned file description, checks the event and sysfs input inode, verifies
identity/capabilities and requires advertised `FF_RUMBLE` plus effect slots.
It uploads only a new `FF_RUMBLE` effect (`id=-1`) with bounded replay length
and independently scaled motors, sends a single start, and stops/erases only
the returned effect ID. Invalid IDs including global gain/autocenter codes
are rejected; no retries of partial writes, arbitrary events, global gain,
other owners' effects, or grabs. Closing the FD is the final kernel cleanup
boundary. A caller must finish its feedback session before closing it.

The read-only `gamepad/ds3_leds.h` mapping follows the existing Linux v4.4
`drivers/hid/hid-sony.c` reference: exact 054c:0268 HID instance, bound sony
driver, direct instance-owned `HIDNAME::sony1` through `sony4` LED class
entries, max brightness one and binary brightness. No DS4/DS5 lightbar or
arbitrary LED inference. The optional `playerLedMask` capability is shown
as driver-reported state only, and omitted for incomplete or unknown maps.
The experimental Linux writer pins each brightness FD, verifies sysfs
filesystem type, inode, real path and live selected input, and writes only
binary brightness to those four handles. The per-channel policy compares
all four bits before/after each individual change and stops on external
changes, identity loss or uncertain writes. Restore original brightness
only through the feedback session while ownership remains verifiable.
A multi-channel update is not atomic; partial updates may remain after a
failure. Brightness readback cannot establish the physical LED state or
preserve hardware blink patterns. Do not enable the actual write adapters
until these limitations and live hardware behavior have been reviewed.

### Legacy DualShock 4 lightbar metadata

The optional read-only `gamepad/ds4_lightbar.h` mapping requires a Sony
054c:05c4 or 054c:09cc USB/Bluetooth HID instance bound to the legacy sony
driver, with exact owned `HIDNAME:red`, `:green`, `:blue` and `:global`
LED class entries. RGB channels must advertise 255 maximum brightness;
the global channel must be binary. All four values must be readable or
the mapping is omitted. DS3 and DS4 share the exact parent/channel guard.
The capability response optionally includes `lightbar` with RGB and global
enabled state; the service checks the selected model, exact fields and
ranges, and strips unsolicited capability fields. The UI shows driver
readback only. This does not establish physical brightness, actual colors,
blink patterns, or support for other drivers. DualSense is deliberately
excluded. No RGB write adapter or feedback IPC is enabled.

The native fixture models a legacy 054c:05c4 Bluetooth controller and checks
channel aliases, missing entries, wrong driver and out-of-range values;
other supported IDs and transports still require hardware validation.
The development SDK's gp_capabilities struct is extended; rebuild native
clients against the matching SDK headers and library.

### Modern DualSense LED metadata

Linux v6.6 `drivers/hid/hid-playstation.c` uses the `playstation` HID
driver, the exact gamepad input device name (`inputN`), a multicolor
`inputN:rgb:indicator` LED and five `inputN:white:player-N` binary LEDs.
References: https://github.com/torvalds/linux/blob/v6.6/drivers/hid/hid-playstation.c,
https://github.com/torvalds/linux/blob/v6.6/drivers/leds/led-class-multicolor.c,
https://github.com/torvalds/linux/blob/v6.6/include/dt-bindings/leds/common.h.
The optional `gp_read_dualsense_leds` helper accepts Sony 054c:0ce6/0df2
only, requires the modern driver and exact HID/input ownership, and
checks parent and input directory identities before and after reads.
RGB intensity uses the names in `multi_index` rather than assuming order,
requires exactly three distinct RGB components in 0..255, and reports
separate global brightness. The white pattern is mapped only if all five
binary channels are available. Either group may be reported independently.
It is not a player-number assignment, inferred physical color, or proof
of hardware feedback. LS2 validates the selected model and the complete
bounded fields; the optional `dualsenseLeds` metadata is read-only.

The fixture reproduces the Bluetooth 054c:0ce6 modern Linux layout;
USB and Edge variants still need physical validation. Older webOS drivers
may not expose these entries at all; missing entries remain unknown.
No driver installation, write operation, or native feedback IPC is added.
The public gp_capabilities struct grew again: rebuild clients using the
matching SDK headers/library.

### Modern PlayStation firmware/hardware versions

For exact DS4, DualSense and DualSense Edge HID instances bound to
`hid-playstation` (driver name `playstation`), capability reads may
include `playstationVersions.firmware` and/or `hardware` as canonical
eight-digit hexadecimal strings. The source is the driver's cached
read-only sysfs attributes `firmware_version` and `hardware_version`;
the manager does not issue HID requests or perform updates. Both values
are optional and independent. The helper requires direct instance-owned
attributes and checks the parent/input directory identity and driver
again after reading. See Linux v6.6 `drivers/hid/hid-playstation.c`,
`firmware_version_show` and `hardware_version_show`. These numbers
are reported verbatim, not interpreted as marketing firmware versions.
Legacy drivers may expose neither. Recompile SDK consumers because
`gp_capabilities` now includes the optional metadata.

### Motion and touchpad discovery

The optional auxiliary metadata reports positive driver capabilities only.
For DS4/DualSense/Edge on modern hid-playstation (Linux v6.6 reference),
scan at most 64 direct input directory entries under the exact HID parent.
Require the primary identity and name, matching sibling bus/vendor/product/
version, exact Motion Sensors or Touchpad name suffix, input property and
axis capability bits. Ambiguous sibling matches do not advertise that group.
Motion requires INPUT_PROP_ACCELEROMETER and individual complete XYZ or
RX/RY/RZ groups. Touchpad requires INPUT_PROP_BUTTONPAD and MT slot,
position X/Y and tracking ID. Legacy Linux v4.4 hid-sony DS4 registers MT
slots on the primary input: advertise integrated touchpad only when the
full MT capability mask is present. DS3 auxiliary axes remain uninterpreted.
Sysfs bitmap word width is assumed to match the native process/kernel
unsigned-long width (as on the target ARMv7). No auxiliary event readers,
coordinates, orientation values, gestures, or physical validation are added.
Missing data is unknown, not absence. The diagnostic export includes only
these positive flags, never device names or paths. Rebuild consumers of
updated gp_capabilities. See drivers/hid/hid-playstation.c in Linux v6.6
and drivers/hid/hid-sony.c in v4.4.

### Portable motion and multitouch streams

`gamepad/auxiliary_stream.h` supplies allocation-free, single-owner
`gp_motion_stream` and `gp_touch_stream` for separate verified input
interfaces. Motion retains raw signed driver values, nominal range and
resolution (0 unknown) for complete XYZ/RX-RY-RZ groups. No orientation
or physical unit conversion is inferred. Touch supports Linux MT type B
with one/two slots, tracking ID, known X/Y coordinates and BTN_LEFT click.
A new ID may reuse known slot coordinates (kernel duplicate suppression).
Active slots require complete coordinates and unique IDs. Values are
committed at SYN_REPORT, not at each individual event.
SYN_DROPPED or malformed relevant touch event invalidates the exported
state until a fresh verified baseline is supplied at the resync boundary.
Resync requires unchanged capabilities, and never reconstructs events
from a gap. On device removal discard the stream. The portable decoder
has no OS/device access or IPC. SDK smoke links the new entry points;
200000 synthetic touch frames and 1031 injected loss boundaries tested.

### Read-only Linux auxiliary snapshots

The installed `gamepad/linux_auxiliary.h` offers explicit
`gp_linux_motion_snapshot` and `gp_linux_touch_snapshot` for a selected
primary gamepad. These resolve only separate modern hid-playstation
siblings, require a unique event child and canonical input class links,
match primary unique identity and sibling ioctl identity, and pin the
node and sysfs inode. Revalidate discovery, primary inventory and inode
before returning. No externally supplied sibling path, integrated legacy
touchpad access, generic pointer input, hardware writes or IPC.
The motion reader queries complete accelerometer/gyro groups with
EVIOCGABS range/resolution. Values are sequential observations, not an
atomic six-axis frame. The touch reader uses EVIOCGMTSLOTS and BTN_LEFT;
it accepts at most two contacts, validates tracking IDs and coordinates,
and requires two identical consecutive observations. Rapid movement may
return an error rather than inconsistent coordinates. Injected ioctl and
synthetic sysfs tests cover wrong identity/properties, alias event nodes,
partial axes, unsupported slots, unstable/invalid touch data and errors.
No physical auxiliary device has been opened on the TV.

### Persistent motion and multitouch input

`gamepad/linux_auxiliary.h` also provides `gp_linux_auxiliary_open`,
`gp_linux_auxiliary_fd`, `gp_linux_auxiliary_pump`,
`gp_linux_auxiliary_snapshot` and `gp_linux_auxiliary_close`.
Select the primary inventory device, then choose `GP_AUX_MOTION` or
`GP_AUX_TOUCH`. The library resolves a uniquely owned modern
PlayStation auxiliary interface; it never accepts arbitrary event paths.
The descriptor is read-only and nonblocking. Pump on readiness and at
least every 250 ms to check for removal, including while idle. Each pump
processes at most 256 records, and a busy caller may need further pumps.
A loss callback has no sample; no snapshot is available until queued
records have drained and a fresh compatible baseline has been acquired.
The resync callback is not a new input frame. Callbacks are single-owner,
borrowed, and must not reenter or close the reader. On a pump error,
discard the handle and any consumer state (callbacks already delivered
during that pump cannot be withdrawn). Reopening is explicit.
Motion values are raw driver units, not normalized orientation.
Initial/resync motion samples use sequential ioctls; touch requires
two identical observations. A concurrent input transition may prevent
a consistent baseline; the reader fails closed rather than fabricating one.
No integrated legacy touchpad, force feedback, or device configuration
is enabled by these APIs. Physical support on the target TV is unverified.

The opt-in examples now include `gamepad-aux-monitor eventN motion|touch|both
[seconds]` (1–60 seconds). The installed SDK consumer builds it too.
It takes a primary inventory event name, opens only the requested
verified auxiliary interfaces, polls with rotating bounded pumps, and
prints raw motion/active contacts plus loss and resync notifications.
For `both`, both handles must open before any input is displayed.
A removal or read error closes all handles; there is no automatic
reconnection. It is not a latency benchmark (stdout may block), not
included in the manager IPK, and must not be run on the TV until
hardware validation is authorized.

### Optional auxiliary range mapping

`gamepad/auxiliary_mapping.h` provides allocation-free, integer-only
`gp_normalize_motion` and `gp_normalize_touch` for validated snapshots.
Motion maps each present nominal driver range to -32767..32767 with
zero near its midpoint, clamping values beyond that range. Inspect
`available` before using an axis. This is not a physical calibration:
zero does not establish zero acceleration or angular velocity, and
the mapping does not compensate for gravity, bias, orientation or
sensor resolution. Raw readings remain available through the stream API.

Touch maps each active slot to unsigned 0..65535 coordinates in the
original driver orientation. Use `active` rather than coordinate zero
to distinguish an inactive slot. Slot order and click state are preserved;
tracking IDs are not included in the normalized result. Invalid snapshots
clear the output and return false. A caller must still invalidate its own
saved state after reader loss or removal.

### Optional four-player auxiliary ownership

Native games that need sensors as well as buttons can use
`gp_multiplayer_create_with_auxiliary()` instead of the primary-only
constructor. This explicitly links the platform sensor adapter (which may
require librt on the target). The normal constructor retains its original
dependency profile. Neither constructor opens input devices on creation.

After explicit primary assignment, call `gp_multiplayer_aux_enable` for
each desired `GP_AUX_MOTION` or `GP_AUX_TOUCH` channel. The owner checks
the pinned primary before and after the sensor open, and opens no
unrequested channels. There are up to eight independent channels over
four players. `gp_multiplayer_aux_fd` is a borrowed descriptor; use
`gp_multiplayer_aux_pump_ready` (bit `2*player + kind-1`) for readiness,
and `gp_multiplayer_aux_pump` for periodic checks at least every 250ms.
Pump primary readers first. Each auxiliary pump rotates the starting
channel and processes at most the underlying reader's 256-record batch.

Auxiliary `GP_PLAYER_INPUT_LOST` and `GP_PLAYER_DISCONNECTED` callbacks
carry NULL; READY carries a borrowed sample. Clear cached consumer state
on any non-READY status. A failed pump can follow previously delivered
frames; discard those from the current consumer batch. An auxiliary
failure closes just that channel. Primary event loss is not removal;
primary disconnect, replacement, release or suspend closes both owned
channels. Check auxiliary status after primary operations (these only
deliver primary callbacks), including failed enable due to primary
identity change. Reassignment resets auxiliary selections; re-enabling
requires an explicit call. No automatic reconnect, sensor permission
change, hardware write, or physical support claim is implied.

For a combined readiness loop, `gp_multiplayer_wait` polls all owned
primary and auxiliary descriptors together (maximum 12). It returns two
bitmasks, including error/hangup readiness, without reading or dispatching
events. A timeout is at most 250ms; handle EINTR and check the monotonic
deadline before pumping. Use `gp_multiplayer_lost` to retry only lost
readers at most 10ms later even if their queues are no longer readable.
Perform a complete inventory reconciliation and pump all channels at
least every 250ms. Always service the primary mask first so a removed
primary closes its sensors before an auxiliary readiness bit is used.

The optional installed example `gamepad-multiplayer-monitor` shows this
pattern without recording any sensor values:

```sh
gamepad-multiplayer-monitor 10 event7 both event8 none
```

Each of one to four explicitly selected primary interfaces must open;
sensor requests are `none`, `motion`, `touch`, or `both`. A requested
sensor that cannot open aborts initialization, rather than silently
falling back. During monitoring, disconnection is isolated and no reader
is reopened automatically. The example reports per-channel frame, loss
and rebaseline counts, not hardware latency, calibrated measurements or
an assertion of lossless capture. It is not in the IPK or started by it.

### Auxiliary game-tick consumption

`gamepad/auxiliary_tracker.h` adds independent, zero-initialized
`gp_touch_tracker` and `gp_motion_tracker` consumers. Seed each tracker
with the current snapshot before processing committed frames. Feed every
committed frame, not just the latest sample at the render tick. A touch
tracker preserves per-slot begin/end and click edges even if a complete
tap occurs between ticks; replacing a tracking ID counts an end and a
begin. Motion tracks the latest normalized state and the extrema of
delivered frames since the previous take, excluding the baseline.
It does not estimate orientation, velocity, timing or physical units.

Call `gp_touch_tracker_take` or `gp_motion_tracker_take` once per game
tick to consume counters and flags while retaining the current baseline.
No tracking IDs appear in the returned touch frame. A saturated flag
indicates that an increment exceeded a counter's representable range.
An invalid sample, loss, or incompatible axis/coordinate schema clears
pending counters and signals discontinuity; the next valid baseline
does not manufacture edges or motion extrema. Check `ready` and
`discontinuity` before using a frame. Feed NULL on loss/removal and
reset the appropriate tracker when replacing a controller or disabling
a channel. Do not retain earlier callbacks from a failed pump: invalidate
the corresponding consumer before taking its frame. These APIs require
single-owner, nonconcurrent use and perform no allocation or device I/O.

### Optional game clock and readiness-driven example

`gamepad/game_clock.h` is a pure scheduling helper: the caller supplies
nonnegative monotonic nanoseconds and a frequency from 1 to 1000 Hz.
Tick zero is due immediately. `gp_game_clock_deadline` returns the next
absolute rational deadline, and `gp_game_clock_take` consumes at most
one tick while reporting how many older simulation ticks were skipped.
It does not sleep, access devices or choose an engine's catch-up policy.
Reinitialize after clock invalidation; backwards time and unrepresentable
deadlines are rejected. The four-player example uses this helper at 60 Hz,
waits on input readiness until the earliest simulation/inventory/recovery
deadline, reconciles complete inventory every 250 ms and retries lost
channels at 10 ms. It reports skipped simulation ticks separately from
input loss; timing on a physical TV has not been measured. Engines with
an existing clock may continue to use only `game_input.h`.
