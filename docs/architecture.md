# Architecture

The fork retains the upstream GPL-3.0 Svelte/TypeScript application and Vite 3.
The development app ID is now `com.fjtrujy.webosgamepad` and its service is
`com.fjtrujy.webosgamepad.service`, so the original Superd22 GamePads
installation is not overwritten. The current target is webOS 4.x /
Chromium 53. webOS 3.x and a possible SDL2 frontend are deferred.

## Baseline audit (2026-11-29)

Baseline: `alpha` at `0b3a0edeec2e1406c8da73d829d86db65f868c77`.
The dashboard filters by Bluetooth bond state; native USB devices and stale
Bluetooth cache entries are not represented. Card and discovery components call
Bluetooth2 directly. Some subscriptions/timers have no cancellation, pairing
confirmation has no UI, and connect success is not evidence of HID input.

The original service was bundled with Node 0.10 as its declared target. A read-only
target inventory confirmed Node v0.12.2, ARMv7l, glibc 2.24 and
`/lib/ld-linux.so.3`. The external `webos-service` ABI and target service
execution remain unverified. `services.json` advertises
`inputs/list` and `inputs/get`, but decorators register `input/init`,
`input/ensure`, `input/registerWeb`, `input/list`, `web/keydown`, and a test
endpoint. The test interval and input subscriptions are not cleaned up.
The procfs parser assumes well-formed input records and `InputEvent.Keyboard`
does not model full gamepad input. Do not deploy the baseline service: its
`input/init` can remove event nodes, and `input/ensure` can change permissions.
Neither is an acceptable recovery strategy for a household TV.

## Current boundary

The UI now talks only to the initial typed `GamepadManager` API in
`app/src/lib/management.ts`. `BluetoothGamepadManager` maps calls to an
injectable `LunaTransport`; `WebOSService` uses real Luna and `MockLuna`
implements the same transport in Vite mock mode. Production
must not silently fall back to mock data. The C core begins with portable
procfs inventory parsing and a read-only Linux CLI. Later it will own device
identity, capabilities and operation state; native Linux/webOS adapters own
validated hardware I/O. Bluetooth bond, transport,
HID readiness, activation and recent input are distinct facts, not synonyms.

No destructive recovery, firmware changes, privileged startup, or unverified
hardware writes are needed for local development.

The planned webOS 22 target adds an explicit unrooted Developer Mode
deployment path. Prefer the TV's own Bluetooth and input stack whenever
possible; PADMAN must detect capabilities and expose only operations
available to the actual jailed caller. The separate privileged broker is
optional, not a prerequisite for standard controller use. See
[unrooted webOS 22 validation](webos22-devmode.md) for the proposed
standard/advanced capability split and DS3 acceptance gates. This is a
design goal, not an implemented compatibility guarantee.

Bluetooth operations initially use addresses and Bluetooth device records.
The dashboard admits Bluetooth peripheral joystick
and gamepad class codes, rather than exposing arbitrary remote/keyboard
pairing and unpairing operations. The target's read-only Bluetooth2 status
query returned one adapter and 14 cached devices, none matching this class
filter at the time of the query. A later read-only procfs snapshot contained
a Bluetooth 054c:0268 gamepad with a joystick handler. The LGE RCU advertised
almost all key bits and was initially a false positive; the parser now
requires gamepad buttons plus a joystick handler, or paired ABS axes
without keyboard/mouse handlers. The regression fixture and actual snapshot
both exclude that remote. The dashboard now reconciles matching reported
addresses and includes native-only records. Conflicting addresses or
unidentified USB devices remain separate session identities.

The UI uses stable keyed card ordering, cancellable subscriptions, bounded
discovery and pairing operations, and distinguishes pairing from HID
connection requests. The standard pairing wizard supports confirmation,
display and entered PIN/passkey events using the documented Bluetooth2
API; entered codes are transient and supplied only to the selected device.
The numeric keypad is navigable without a physical keyboard. Retail API
semantics remain a hardware test requirement.
A read-only Native input inventory modal uses the same
typed API and mock/real transports. It reports USB/BT candidates, not proven
input, and does not issue controller writes. USB-assisted DS3 pairing
and driver readiness remain pending.
The controller tester samples button and axis state for a selected native
interface. An explicit event-window mode additionally counts complete
frames, changed frames, button transitions and dropped markers, so brief
presses can be detected inside a window. Neither mode guarantees
continuous monitoring between requests. It pauses when hidden.
The separate native C client library now implements framed evdev reads,
overflow recovery and normalized button/axis mapping. The LS2 tester
uses the reader for bounded windows. See [native client](native-client.md).

The app's versioned localStorage profile document reserves up to four
logical player slots by reported, non-conflicting Bluetooth address. No
session-only identity is persisted, no slot is silently stolen or released
on disconnect, and malformed storage requires explicit reset. Preferences
do not alter actual kernel ordering, physical LEDs or pairing state.
Two occupied logical reservations can be explicitly swapped in a single
validated document update without evicting either controller. A stale
editor compares the saved document with its opening/current baseline
before writing and offers an explicit reload if it differs. This is an
optimistic check, not an atomic compare-and-swap between browser windows.
Confirmed reset also refuses to overwrite a newly repaired valid document.
The tester has optional per-axis centered calibration preview. Settings
are stored separately in a bounded versioned document, scoped to reported
controller address, transport, VID/PID/version and axis code. Saved
calibration is used only when the reported axis range matches; otherwise
the tester defaults safely. No global input transformation is installed.
Button mapping profiles use a separate versioned document, with a
stable reported address, transport, model/version and button-set
signature. The tester maps physical button codes to one-to-one logical
actions and previews sampled state. Duplicate assignments and changed
capabilities are rejected; ambiguous interfaces remain session-only.
The mapping editor includes a scalable logical controller diagram
with mapped/pressed/unmapped buttons and calibrated stick/trigger
values. It does not infer a physical layout from the reported family.
The four-player tester loads unambiguous saved reservations and permits
temporary explicit assignments. Its rotating sequential sweep matches
fresh native inventory before sampling each selected instance. Raw
values remain visible even without mappings; hidden state is cleared.
Each temporary test position can explicitly apply a capability-gated
suggestion or import an anonymous WGP-SESSION-1 mapping. Overrides are
local to that position and modal, checked against the exact selection
and complete schema, and invalidated by loss, changed inventory,
read failure or visibility suspension. An invalidated override does not
silently fall back to a stored mapping until explicitly cleared.

The foreground battery overview reads at most four unambiguous native
controllers, prioritizing saved player reservations. Operations are
serialized and identity-checked before/after each sample, then checked
against final inventory before publication. Readings expire separately
after 30 seconds; pause, suspension, removal and read errors never expose
old percentages. No background service or system notification is added.

## Native service and package

- `native/` provides a portable C99 core and CMake/CTest fixtures; the helper
  reads the fixed `/proc/bus/input/devices` metadata file. For a selected
  controller snapshot it opens only a matching event node read-only,
  validates the FD's identity/capabilities and samples ioctl state, then
  checks the kernel instance again. The optional observation command
  opens the verified reader for four bounded pumps (up to 50 ms poll
  waits each), returns counters and a final snapshot, then closes it.
  No grabs, writes, or shell commands in these observation operations.
  Metadata identity is ephemeral and is not logged or persisted. The conservative classifier can omit
  digital-only devices without joystick handlers.
- `services/web-input/` contains a small ES5 CommonJS service exposing
  `health`, `broker/status`, `input/list`, `input/snapshot`, `input/observe`, `input/capabilities`, `ds3/inspect`, `xinput/inspect` and `xinput/initialize`. All device methods and broker status require the
  manager's LS2 sender. It invokes the adjacent ARM helper with validated
  arguments, a 3-second timeout, 256 KiB output bound and at most one
  in-flight operation; subscription and caller-supplied path/argument
  requests are rejected. Destructive legacy commands, event readers and
  test subscriptions were removed. The remaining service requires actual
  LS2 registration/permissions and Node 0.12.2 execution validation on TV.
- DS3 inspection uses an explicitly selected USB candidate and an exact
  HID-parent/hidraw/driver match. It only reads F2/F5 feature reports from
  a read-only FD; no write, activation or pairing command is exposed.
- API v7 adds the explicit XInput recovery operation for the exact tested
  USB fingerprint. It binds a fresh inspection and quiet observation to
  the selected kernel instance, consumes consent before the helper call,
  and uses a private volatile attempt ledger to prevent duplicate USB
  transfers across service restarts. Only the fixed vendor IN request is
  supported. No driver, global permissions, pairing or firmware changes.
  See [XInput initialization](xinput-initialization.md) for the production
  boundary and pending on-TV permission validation.
- API v8 adds on-demand authenticated broker readiness (absent, passive,
  recovery, or unavailable/incompatible), protocol v2 and remaining pilot
  time. The app does not start or restart privileged processes. The
  diagnostic export retains mode/version only. See [broker pilot](input-broker.md).
- TypeScript compilation replaces Parcel, which incorrectly rewrote the
  installed helper path. No runtime Node package is bundled; webOS provides
  `webos-service`. The IPK verifier executes extracted JS with a fake
  LS2 registrar and adjacent host fixture, in addition to static syntax,
  namespace, service, and ARM executable checks.
- `scripts/webos-image.txt` pins the existing ARM64 Alpine webOSdev image.
  The SDK's CMake toolchain supplies the correct sysroot. The ARMv7 ELF
  must be EABI5 soft-float, use ld-linux.so.3, depend only on libc.so.6,
  contain no RPATH/RUNPATH and require no glibc symbol newer than 2.24.
- `npm run package:ci` builds committed HEAD in the image. GitHub Actions
  runs host native/JS/browser tests before uploading an IPK and provenance.
  Hosted run 46312237646 passed, and the downloaded artifact checksum matched.
  Release publication is disabled during development. The current
  development namespace is not advertised through the upstream feed.

### Guided button mapping

The single-controller tester can build a mapping preview through an explicit
wizard. It waits for release, accepts one previously unassigned button, and
requires confirmation or skip for each logical action. Multiple or already
assigned buttons are rejected. Loss, identity or capability changes invalidate
the wizard. Completion does not alter the previous preview until the user
explicitly replaces it; ordinary profile saving remains separate.

Centered-axis calibration also offers an explicit rest measurement in
snapshot mode. Twelve fresh reads (including unchanged values) establish
a median center and observed noise envelope. A proposed deadzone covers
that envelope with two additional percentage points; the driver's range
and selected inversion remain unchanged. Unstable samples, extreme
resting positions or schema changes invalidate the proposal. This is a
short sampled observation, not a drift guarantee or hardware calibration.
The user confirms the preview and separately saves it if desired.

Diagnostic report collection checks that each opening interface has a
unique event/sysfs match, and checks all selected interfaces again against
final inventory. `identity` is `matched`, `changed`, `ambiguous`, or
`unavailable`; only matched selections retain sampled capability data.
A match is inventory evidence, not a persistent hardware handle. Cached
PlayStation firmware/hardware versions and LED-support flags are allowed;
actual LED values, battery percentages, input values, names and unique
addresses remain excluded.
