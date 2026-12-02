# Resume webOS Gamepad Manager — Build the definitive controller manager for LG webOS

Continue working directly on my Mac using @Codexify_Projects in:

`/Users/fjtrujy/Projects/webos-gamepad`

Read `PLAN.md` in full before making changes. It is the authoritative roadmap, includes the inspected upstream baseline, prior hardware findings, compatibility requirements, architecture, safety guardrails, local testing strategy and acceptance gates.

This is my existing fork of Superd22/webos-gamepad, not a greenfield project. Initial branch is `alpha`, initial commit `0b3a0edeec2e1406c8da73d829d86db65f868c77`, origin is `git@github.com:fjtrujy/webos-gamepad.git`. Verify current state rather than assuming it has not changed. Respect GPL-3.0 and upstream attribution.

## Objective

Create the most useful, reliable and comprehensive webOS gamepad manager possible: a TV-native user experience for discovering, pairing, activating, testing, configuring, assigning, reconnecting, disconnecting and forgetting gamepads, without manual SSH or per-game workarounds.

Reuse and improve the existing Svelte/TypeScript application and its packaging/service infrastructure. Implement the native controller/protocol core in C with CMake/CTest and small platform adapters. Do not rewrite the entire application prematurely. Prefer C to Python for native tools and tests.

## Development priorities

1. Start with M0 in PLAN.md: audit the actual repository, reproduce the upstream build and IPK, document the baseline, and fix only necessary build issues. Do not install or run the upstream destructive input-node recovery paths.
2. Establish M1 immediately afterwards: a real shared API and mock Luna/service backend, local Vite development, reproducible simulated controllers and automated UI/service tests. The browser UI should work on my Mac without any TV connection.
3. Build the portable native C core and safe webOS bridge incrementally; use injectable IO, deterministic fixtures, host CTest and Linux sanitizer tests. Retain the existing Chromium 53 production target and verify the primary TV’s actual service runtime/ABI compatibility. Keep UI-independent APIs so SDL2 can be evaluated later without rewriting the management core.
4. First physical target is complete DualShock 3 USB/BT pairing, activation, per-device LED, disconnect/forget and reconnect, including two independent pads. Expand to DS4, DualSense, Xbox, Switch and other gamepads as evidence and hardware permit.
5. Provide persistent configuration, opt-in startup/reconnect, diagnostics, profiles, robust recovery, and native application compatibility. Do not claim universal player slot ordering or browser Gamepad API support before validating them.

## Hardware and tools

- LG 65UK6950PLB, rooted webOS 4.4.3, Linux 4.4.84-636.glacier.26, ARMv7, proprietary Bluetooth2 service. SSH alias `lgtv-root` is configured on the Mac; verify availability before use.
- Future target (deferred): LG 55UH650V (2016), originally webOS 3.0 / Chromium 38. Its actual firmware, native ABI, Bluetooth APIs, root status and SSH access are unknown. Do not let speculative requirements for this TV block or alter the current architecture. Revisit after a read-only inventory when specifically requested.
- Keep the existing web frontend for now. SDL2 is a possible native frontend/tester, but not a replacement for platform-specific pairing, activation and HID management. Defer the frontend choice for the older TV until evidence establishes a need; preserve a UI-independent C core and API.
- Homebrew Channel installed, upstream GamePads alpha.5 already installed. Keep a rollback path and preferably use a separate development application/service ID once audited.
- Existing Docker image `ghcr.io/fjtrujy/webosdev:latest` was validated for native ARM webOS builds of Micro Machines 2. Inspect/pin it for reproducible packaging; prefer Alpine if introducing new containers.
- Earlier work proved an original DS3 can be paired via USB host-address feature report and activated over Bluetooth2 with feature report [244,66,3,0,0]. A scoped generic HID binding was needed on this old kernel. Another DS3 worked over USB with sony driver and LED control. Two physical controllers worked simultaneously in MM2 after its separate SDL multiplayer fix. Full details and caveats are in PLAN.md.
- Protect Magic Remote and other TV input. Do not apply generic device cleanup, global permission/driver changes, adapter resets, firmware changes, or privileged persistence without specific authorization. Use read-only TV investigation first.

## Working method

Work in small verified increments. Prefer local host/browser testing to repeated TV deployments. Inspect all relevant code rather than guessing; keep a clear compatibility matrix and record actual results. Update PLAN.md checkboxes and progress notes, and maintain concise architecture/testing documentation. Use English for source comments, commit messages and project documentation. Keep unrelated repositories and existing user changes untouched. Do not claim tests were run or hardware features work unless observed. Do not push or publish without authorization.

Current state (2026-11-29): M0 baseline/build gate passed; M1 mock and M2
native inventory, unified dashboard and sampled input tester implemented.
Read the latest PLAN.md progress and docs/test-matrix.md. User authorized
incremental commits and non-force pushes to origin/alpha for CI. Verify current Git state. The development
IPK uses separate com.fjtrujy.webosgamepad app/service IDs and the pinned
existing ARM64 Alpine image; npm run package:ci builds committed HEAD.
Unsafe upstream recovery code and Parcel were removed. The JS service is
ES5 CommonJS, exposing health, manager-only input/list and input/snapshot,
with native ARM helper and verified package execution against fake LS2.
19 contract and 6 browser tests passed, native CTest and Linux sanitizer
fixtures passed.
Actual TV procfs snapshot correctly excludes LGE RCU and reports a BT DS3
candidate missed by the Bluetooth cache. No TV installation or privileged
recovery. First hosted CI run 46312237646 passed; downloaded artifact checksum
verified. Tester CI run 46312614240 also passed. Portable C DS3 report codec
and fake-I/O pairing transaction pass local tests (docs/ds3.md); continue
physical read-only USB inspection validation, verified write adapter,
guided pairing and lifecycle. Four logical player reservations persist in
validated localStorage; hosted CI 46313496900 passed. Native API v3
has manager-only ds3/inspect with exact USB HID-parent/driver/hidraw
checks and read-only F2/F5 reports. 24 contract and 9 browser tests,
macOS CTest 4/4 and ARM IPK checks passed; no physical write endpoint.
Actual TV persistence and USB inspection pending; SSH timed out.
Guided DS3 reconnect observation uses a bounded, cancellable native
inventory poll; 25 contract and 10 browser tests passed. No discovery or
write is initiated; next implement verified host comparison and write
adapter only after physical read-only inspection is validated.
User confirmed TV is off; do not attempt SSH/deployment. Offline tester
calibration preview and scoped persistence implemented; 27 contract and
11 browser tests passed, package verified. No system-wide remapping.
DS3 backup library implements versioned CRC records and private exclusive
file creation with durable sync; macOS CTest 5/5, Debian sanitizer
backup fixture and ARM cross-build pass. Still no production pairing
write endpoint or TV deployment.
DS3 host comparison now uses strict Bluetooth2 adapter/getStatus
parsing; reconnect requires a single matching powered adapter and
revalidates it while observing. 28 contract and 11 browser tests pass.
Retail TV status schema and physical behavior still pending.
Mixed native controller families now have conservative exact-ID labels
and diagnostics (DS4, DualSense, Xbox USB, Switch Pro, generic). 29
contract and 12 browser tests pass, no hardware claims.
Standard Bluetooth PIN/passkey entry and keypad now implemented; 31
contract and 13 browser tests pass. No TV access while switched off.
Read-only native API v4 input/capabilities and UI battery/LED inspection
implemented. 33 contract, 14 browser and 6 macOS C tests pass. Unknown
metadata is not unsupported hardware; no feedback writes.
Offline DS3 activation simulation uses injected I/O, explicit confirmation,
one report attempt, bounded post-state checks, and no automatic retry.
36 contract and 15 browser tests pass. Production excludes simulation UI.
Discovery now has a serialized process-local owner. Pairing has an
absolute deadline and cancellable HID connection; visibility loss closes
the wizard. 41 contract and 15 browser tests pass. Real LS2 semantics,
standby and wake still pending.
Button mapping preview with explicit one-to-one assignments, live state,
and bounded identity/transport/model/button-set scoped persistence
implemented. 44 contract and 16 browser tests pass, IPK verified.
No native game remapping, virtual input device or TV access.
Pairing cancellation now has cross-wizard ownership and serialization;
dashboard drops stale state on visibility loss and refreshes on return.
47 contract and 18 browser tests pass, ARM IPK verified. Actual standby
and wake remain unverified.
Native C continuous event engine, bounded Linux reader, normalized
mapping, installed SDK and sample client now implemented. macOS CTest
9/9, 1M raw and 400K mapped multiplayer frames, Linux sanitizer tests
and ARM SDK consumer verification pass. UI still samples, native game
profile export and actual evdev runtime pending.
Native DS3 prepare-restore validates a backup and selected identity/host,
requires explicit ordinary commit and a fresh backup, rejects blank
restore targets and never auto-rolls back. CTest 10/10, Linux sanitizer
restore and ARM SDK checks pass. No physical write/restore UI.
Portable button profile export now connects manager mappings to the
C SDK via WGP-BUTTONS-1 text and a shared fixture. CTest 11/11,
48 contract/18 browser tests and ARM IPK/SDK checks pass. No
automatic filesystem sharing or axis/player-slot export yet.
Native four-player SDK owner now handles independent reader lifetimes,
rotating pumps, explicit assignment, loss/removal and inventory
reconciliation; no auto-reopen. Injected hotplug/lifetime tests.
API v5 input/observe now provides optional bounded event windows in
the tester; brief press/release, dropped markers and final state
reported. 13 native, 49 contract and 19 browser tests pass. No
persistent LS2 stream or physical verification yet.
Complete WGP-PAD-1 manual export/parser includes explicit stick/trigger
axis roles, compatible calibration and suggested player reservation.
Old WGP-BUTTONS-1 supported. 14 native, 50 contract, 19 browser tests
and ARM IPK/SDK passed. Axis roles session-only until export.
Graphical logical controller preview now uses explicit button/axis
mappings, calibration, availability and normalized values. 51 contract
and 19 browser tests passed, ARM IPK verified.
Axis role assignments now persist independently with full capability
signature, explicit save/remove and corrupt-storage protection.
52 contract tests and targeted browser regression passed.
Four-player graphical tester supports independent temporary assignments,
saved reservations, fresh inventory, rotating serialized reads and
visibility cleanup. 53 contracts and focused browser test passed.
Bounded opt-in reconnect policy implemented in mock only; fresh
adapter/device/HID checks, 1–3 retries, cancellation and no inferred
success. 57 contracts, 21 browser tests and ARM IPK verification pass.
Production auto-reconnect remains disabled.
Mock-only LED/rumble lab now supports four isolated fixtures, unique
player LEDs, bounded dual-motor pulses and disconnect/visibility reset.
60 contract, 22 browser and 14 native tests pass; ARM package verified.
No actual hardware feedback or production write endpoints.
RemoteNavigation now owns explicit active dashboard/modal focus,
arrow/Tab traversal, opener restoration and editable-field handling.
61 contracts and targeted browser regressions pass.
Native profile import now validates both interchange formats against
selected snapshot, requires explicit preview replacement and separate
save; suggested player is not applied. 62 contracts and browser test pass.
API v6 read-only force-feedback detection adds advertised/not-reported/
unknown rumble and effect slots from verified evdev. Fixed busy menu
focus regression; 14 native, 62 contract, 24 browser tests and Linux
ioctl sanitizer/ARM package pass. No physical writes.
Optional C benchmark records three one-million-frame mapped trials,
identical checksum across macOS/Linux, CPU time and peak RSS.
See docs/benchmark.md; not a physical TV benchmark.
Mock DS3 host transaction lab models pairing/restore confirmation,
backup failure, changed host, uncertain unplug and readback mismatch.
66 contracts and focused browser test pass. No native writes.
Versioned configuration backup/restore covers four saved settings
categories; strict prevalidation, explicit replacement, stale baseline
rejection and synchronous rollback. Not crash-atomic. 70 contracts
and browser regression pass.
Privacy-scoped diagnostic report exports allowlisted model/capability
metadata for up to four interfaces, settings counts, no raw identities
or values. 14 native, 72 contract, 27 browser tests and ARM IPK/SDK pass.
Capability-checked standard Linux mapping suggestions for recognized
families require face cluster and explicit preview confirmation; no
guessed trigger axes or automatic save. 73 contracts and browser test pass.
Localization phase 1: persistent English/Spanish selection, dashboard,
cards, pairing wizard, player reservations and inventory labels.
Advanced screens and raw errors remain English. 74 contracts pass.
Polling retains identical native inventory and snapshots; focus observer
ignores visual-only changes, retains removal recovery. 100 mutations,
zero full focus scans in browser test. Full 14 native, 75 contract,
30 browser tests and ARM IPK/SDK pass.
Native gamepad-four-player SDK example with explicit WGP-PAD-1
profiles, normalized movement, sampled action edges and loss reset.
15 native tests and external SDK self-test pass, ARM ABI verified.
Multiplayer endurance adds independent reference model with 250,000
mixed operations (270,000 total plus 40,000 steady player pumps).
macOS and Linux sanitizer fixture pass.
Spanish localization phase 2 covers advanced production screens and
family guidance; protocol formats remain language-neutral. Technical
errors and simulation labs may remain English. Full 15 native,
75 contract, 31 browser tests and ARM IPK/SDK pass.
User-authorized temporary CI ARM helper execution on the LG TV passed:
one xpad USB 045e:028e gamepad, 11 keys, eight axes, rumble advertised
with 16 slots, no battery/LED metadata. Neutral snapshots and idle
event observations succeeded. Retail Node 0.12.2: 20/20 snapshots and
10/10 observations; median 41.5/244.5 ms. All temporary files removed
and independently confirmed absent. See docs/compatibility.md.
User-confirmed button presses during 95-second capture yielded no native
input (387 successful windows, 389 neutral state samples). Independent
raw evdev/joystick read returned zero evdev records and only 19 joystick
initialization records; the user confirmed actuation in both captures.
USB configuration and power state are active, xpad bound, interrupt IN/OUT
endpoints present. No available usbmon interface; no driver changes.
Replacement USB DS3 054c:0268 (sony driver) works on the same port:
1124 native windows, 4434 changed frames, 97 transitions, zero errors/drops;
14 legacy button codes observed pressed, four stick axes span 0..255.
Raw evdev 21451 records, joystick 10373; battery 100% charging, four LEDs,
rumble not reported. Temporary helper removed and verified absent.
Next verify legacy button associations, ABS_Z/RZ right stick and auxiliary
axes before guarded DS3 mapping suggestions, then continuous SDK behavior.
Obtain approval before TV IPK installation; actual LS2 registration,
service permissions and Chromium 53 remain unverified.
Optional macOS C diagnostic (GAMEPAD_BUILD_MAC_DIAGNOSTICS=ON) added.
Local DS3 clone 054c:0268 revision 0100 repeatedly re-enumerates; IOKit
1094 valid 49-byte reports before removal, SDL 19 buttons/four axes
in short startup. Physical local input not confirmed. Stabilize USB
connection or use known-working controller; see docs/mac-diagnostics.md.
Second clone (Sony / PS3 Controller, same 054c:0268 revision 0100)
passed 90s IOKit physical capture: 14954 reports, 17 button usages
changed, four axes 1..255, 12 pressure-associated bytes changed.
Separate 45s SDL comparison stable but neutral (7481 HID reports).
Opaque HID values wider than CFIndex no longer converted to integers.
Original DS3 on Mac (Sony / PLAYSTATION(R)3 Controller) enumerates
stably but delivered zero reports in 90s passive IOKit/SDL capture.
Explicit USB F2-only activation diagnostic added; live execution
was authorized and executed: F2/F5 returned success and 18/9 bytes.
Earlier zero-report captures lacked confirmed actuation; the user clarified
no buttons were pressed. Subsequent passive 90.009s capture on same USB
instance received 874 valid reports, 11 changed button usages, four varying
stick axes, 10 pressure-associated bytes and varying motion tail bytes.
No F4/output/host/feedback writes or TV interaction. Fresh USB connection
baseline: 120s user-confirmed active passive capture yielded zero reports.
Same instance after single F2 GET_REPORT (18 bytes) yielded 3129 valid
49-byte reports, nine changed button usages, four varying stick axes,
six pressure-associated bytes and varying motion tail bytes. No F5/F4/output
after reconnect. F2 alone sufficient in this session; reports began late,
exact latency and repeatability unverified. Next compare pressure/motion,
test stable clone on webOS. Guarded legacy USB DS3 mapping preview now
implemented for the complete observed 16-button/27-axis shape, with
Z/RZ right stick and no guessed auxiliary roles. USB session-only axis
preview supported, persistence still guarded. Portable C 49-byte USB
input decoder and synthetic regression tests added; macOS diagnostic
aggregates candidate masks and first-report timing. F2 side effects now
disclosed in USB inspection. Verify actual control associations, live
app/LS2 permissions and clone compatibility before production activation.
User identifies the second clone as the same controller on Mac and TV.
TV raw USB descriptors show 045e:028e revision 0110, Sony / Controller,
ff/5d/01 interface (xpad). Moving it back to Mac reproduced 054c:0268
revision 0100, Sony / PS3 Controller, HID 03/00/00; TV port empty.
Same TV cable via Mac still yielded DS3 identity; TV reconnected and
power-cycled still XInput. User authorized temporary C probe, exact USB
fingerprint guarded, USBDEVFS_CONTROL c1/01/0100/0000/20, timeout 2s,
returned 20 bytes on two separate instances. Latest bus3/dev6 input8/event6
then yielded 1279 records, 545 frames, 152 key and 582 ABS records, eight
buttons and eight varying axes in 95s coordinated passive capture, zero
drops. Temporary files verified removed; xpad unchanged. Earlier
uninitialized active test negative. Subsequent matched experiment below
reproduces recovery; no universal compatibility claim. No
automatic writes, driver overrides or production deployment without approval.
Guarded XInput foundation implemented: `gamepad/xinput_init.h`, opt-in
`GAMEPAD_BUILD_XINPUT_DIAGNOSTIC=ON` executable, mock-only
`xinput-inactive` UI with explicit passive baseline and one-shot
confirmation. Native fingerprint matches complete 66-byte descriptor,
strings and xpad; new diagnostic validated on TV (see below). It is
not bundled in IPK, no LS2 endpoint, production passive guidance only.
See docs/xinput-initialization.md. Fresh bus3/dev7 input9/event6,
95s coordinated pre-query baseline zero records; opt-in diagnostic
fingerprint matched and result=0 attempted=1. Same-instance post-query
95s yielded 543 records, 261 frames, 134 key, 148 ABS, zero drops,
ten pressed button codes, five varying axes (eight across captures).
Temporary diagnostic directory verified absent; xpad unchanged.
Production LS2 API v7 now implements xinput/inspect and xinput/initialize
plus real Recover USB input UI (same UI in mock scenario). Shared native
adapter and per-euid private volatile /dev/shm ledger enforce one fixed
transfer attempt per boot/USB/sysfs instance across process restarts.
Service validates sender, exact selection, two confirmations, inspection
age 60s and quiet observation age 5s; consumes consent before spawn.
Local Linux 21/21, macOS 17/17, contracts 84/84, browser 33/33; ARM ELF
checks and local IPK smoke passed. TV read-only check: /dev/shm sticky
root-owned tmpfs, USB nodes mode0600 root. No TV files/commands changed
in this phase. Next verify actual installed LS2 sender/UID permissions,
Chromium runtime and recovery only with explicit deployment approval.
Do not chmod, change drivers, auto-init or touch persistent host state.
Actually run builds and tests, report exact results and limitations, and ask
for physical interaction only when specific hardware validation requires it.

Latest deployment: user explicitly authorized installing CI IPK and
removing original com.superd22.bluetoothhid. Installed acbad88 from run
46518864712 artifact 15426820546 via Luna dev/install (old Mac ares-cli
Node24 incompatibility); installed helper hash matched CI; uploaded IPK
removed. Original app/service removed via dev/remove and verified absent.
New app running, health API7, unrelated sender denied. TV .129, fresh
bus3/dev4 event6 xpad. Service UID5904 GID5000 groups44/777 CapEff0;
event6 0660 root:505, USB 0600 root:root. Actual app UI/request and USB
recovery still unverified. Need narrow access design; no privilege or
permission changes without separate explicit approval. See test matrix.

Installed UI user confirms controller appears but input does not work.
Read-only diagnosis: service jail /var/palm/jail/com.fjtrujy.webosgamepad.service
sees /proc/bus/input/devices but not /dev/input/event6, /dev/bus/usb/003/007
or relevant /sys descriptors; jail /dev/shm separate mode0777 tmpfs.
Outside jail credential-drop test as UID5904/GID5000/groups44,777(+5000):
proc inventory readable, event6 and usbfs EACCES. Host chmod alone will
not solve isolation. No mutations made. Next design narrowly scoped
privileged access, require authorization before deploying; don't expose
arbitrary privileged commands, global permissions or broad jail mounts.

User approved the privileged native broker architecture and requested implementation/pilot. Start with read-only, time-limited Unix socket broker, authenticate dedicated service UID and jail identity, strict framed request allowlist. No persistent startup or permission changes. Add USB activation only after broker-side consent is enforced and separately tested. Current host and jail /dev/shm both mode0777, not sticky; /tmp currently sticky. Do not rely on earlier mount observations without rechecking.

Passive broker pilot code implemented (see docs/input-broker.md). Build
with GAMEPAD_BUILD_BROKER=ON; shared dispatcher, abstract socket, strict
passive allowlist, UID/GID and jail inode auth, bounded requests and lifetime.
Local Docker chroot/peer test successful, 18 macOS and 22 Linux sanitizer
native tests passed, ARM build verified. TV SSH .129 timed out before
transfer, so no root pilot executed or files copied. Next verify actual
service UID/GID and namespaces, transfer temporary checksum-verified binary,
run passive probe and remove. Actual LS2 integration and USB activation
not implemented in broker; no persistent startup or access policy changes.

Offline progress: LS2 passive routing integrated. Separate client-only
binary in IPK, fixed versioned abstract socket wgp-pilot-7767700000000001;
broker root peer and dedicated service jail/UID/GID checked. Only exit 3
(no listener) falls back to local unprivileged helper; USB operations stay
local. Separate CI broker artifact with SHA-256; no privileged binary in IPK.
Actual client in disposable Linux chroot and wire/authentication tests pass;
23 Linux sanitizer, 87 contracts, 33 browser, eight ARM ELF checks and
extracted IPK smoke passed. User cannot access TV for hours; no SSH or
deployment attempted. Next temporary TV passive pilot and verify LS2
connectivity, then broker-owned XInput consent and volatile ledger.

Latest offline milestone: broker now supports opt-in --serve-recovery,
default --serve remains passive. XInput operations exclusively through
broker; C owns native inspection, monotonic consent, same-instance quiet
windows and one extra observation before transfer. Root ledger /tmp must
be root-owned sticky tmpfs; legacy root /dev/shm ledger blocks migration.
Typed injected recovery tests and chroot negative tests, no physical USB
through broker. User explicitly wants to postpone TV execution as far as
possible. Continue offline readiness/status, lifecycle design and
multiplayer/performance tests. No TV access or persistent startup changes.

Offline readiness milestone: protocol v2 --status and LS2 API v8
broker/status, diagnostic screen check and redacted report. Tests distinguish
absent/passive/recovery/unavailable. Linux disposable chroot verifies
duplicate start, stop, restart, expiry, 225 requests from 2/3/4 concurrent
clients using distinct stale selections. CI adds isolated Ubuntu container
wire/lifecycle gate. Mac CPU benchmark now accepts 2/3/4, medians 3.16–3.18M
frames/s; synthetic only. Actual simultaneous input delivery, persistent
privileged lifecycle and physical TV tests are still pending. User wants
continued autonomous offline work; do not connect to TV.

Offline capture milestone: native gamepad/capture.h borrows a dedicated
multiplayer manager, transactional open, rotating pumps, independent
saturating counters, loss/resync and disconnect invalidation. Linux 500 ms
simultaneous window via broker --capture-window and LS2 API v9 input/capture
(1–4 exact numbered identities); UI opt-in and no silent sequential fallback.
1.8M simulated frames, 21 Mac/26 Linux native tests, 93 contracts, 36 browser,
8 ARM checks and extracted IPK verified. No physical capture or TV access.
Gaps between windows are not monitored. Next: persistent session scheduling
and native bounded feedback safety policy with injected I/O; no real writes
or persistent root startup before authorized physical validation.

Native feedback safety foundation: gamepad/feedback_session.h and injected
adapter implementation. Explicit confirmation, 100–2000 ms two-motor
pulses, independent rumble capability and verified LED mask, original LED
readback/conditional restore, latched identity failure and uncertain stop
consumption. No real adapter or LS2 feedback writes. Continue offline with
persistent capture session design and owned kernel feedback adapter fixtures.

Latest offline work: persistent capture sessions (API v10), broker-only
start/read/stop with opaque random token, five-second renewable lease,
10 ms maximum polling wait during socket I/O and 250 ms reconciliation.
UI starts explicitly, locks selections, stops on hide/exit, no automatic
restart on failure. Broker retains readers between calls; no intentional
gaps, no guarantee of lossless or real-time capture. Unrelated native
sampling/recovery blocked during capture. Tests simulate positive reader
path; actual on-TV event delivery remains pending. Continue without TV
with native force-feedback ownership adapter and verified LED mapping.

Latest offline special-functions milestone: private Linux FF_RUMBLE and
DS3 sysfs LED adapters, GAMEPAD_EXPERIMENTAL_FEEDBACK=ON only (default
OFF; no broker or LS2 write routes). Injected Linux ABI tests cover owned
IDs, finite duration, partial writes, disconnect, erase and cleanup.
DS3 exact legacy sony driver ::sony1..4 mapping, binary brightness;
optional read-only playerLedMask shown in capabilities UI. Per-channel
LED owner tests cover external interference, partial updates, restoration
and four independent players. Actual hardware behavior and blink state
unknown; do not activate write paths. Next offline broker-owned feedback
session design and mock IPC integration; TV remains unnecessary.

Native feedback lab milestone: --serve-feedback-simulation is a separate
broker mode (no actual device selection or I/O). Four fixed memory
fixtures reuse gp_feedback_session, random token and 5s renewable lease;
independent pulse/LED state, duplicate LED rejection, removal and cleanup.
LS2 API v11 feedback/simulation, strict synthetic-only responses and
no fallback; diagnostic lab appears only after matching broker status.
Native C, chroot wire, contracts and browser fixture tests passed. Real
hardware adapters remain compile-gated OFF, no TV access. Next design
physical broker adapter ownership using injected I/O, DS4/DS5 read-only
capability detection and scheduler performance. Do not deploy to TV.

Shared feedback architecture: native/src/feedback_group.{h,c} owns up to
8 independent resources with transactional acquisition, identity/alias
checks, token/lease, per-feature retirement and one-shot cleanup. The
broker synthetic lab uses this group. Private linux_feedback_provider
composes the FF/DS3 sysfs adapters but is not exposed by IPC; production
write gate remains OFF. Native fixture tests cover all 16 partial-open
failure cases and isolated runtime failures; uncertain LED reservations
are retained. Next continue offline DS4 read-only RGB capability discovery,
physical pilot contracts and capture scheduler profiling. No TV access.

Legacy DS4 RGB discovery milestone: gp_read_ds4_lightbar requires exact
054c:05c4/09cc Sony HID identity, bound legacy sony driver and four owned
RGB/global channels with exact brightness bounds. Optional lightbar
capability is validated against the selected model and displayed read-only.
DS3 and DS4 share discovery guards; DualSense mapping is not inferred.
Native SDK gp_capabilities grew; rebuild against matched headers/library.
No physical writes, RGB adapter or TV execution. Continue offline physical
pilot contract and fault validation, battery and reconnection architecture.

Physical feedback pilot offline milestone: private feedback_pilot C state
machine and gp_linux_feedback_inspect (read-only exact inventory and
input/node inode fingerprint, advertised capability). One device/action,
30s one-shot challenge, separate session token, nonrenewable max 5s lease,
fixed 25%/500ms FF or one DS3 LED assignment, fresh identity and adapter
boundary deadline checks, cancellation/cleanup status and quarantine.
Injected fault tests only. No wire/LS2/CLI/UI physical command or deployment;
normal GAMEPAD_EXPERIMENTAL_FEEDBACK=OFF remains. See
docs/physical-feedback-pilot.md for proposed dispatcher contract and future
authorized hardware test checklist. Continue offline with dispatcher
contract fixtures and capability/battery/reconnection work.

One-shot feedback rehearsal: API v12 feedback/pilot-simulation and
--feedback-pilot-* commands restricted to existing feedback-simulation
broker mode, mutually exclusive with group lab. broker_pilot_lab uses
the actual private feedback_pilot state machine with only memory-backed
fixture, server clock and random tokens. Separate inspection/arm/fire
UI, cancel and lease cleanup; strict synthetic-only result validation.
No physical route, selection, Linux provider call or TV access.
Continue offline with battery/reconnection and capture performance.

Battery/reconnection milestone: capability-monitor.ts checks exact
inventory before/after, refreshes 15s in the modal, expires after 30s,
clears on hidden/failure/removal, labels <=10% critical and <=20% low.
Native present attribute guards explicitly absent/malformed battery
packs without changing batteryPresent metadata semantics. New
ReconnectController.svelte is explicitly enabled, one foreground loss
observation (2 minutes), up to 3 retries; selected adapter/class/type
pinned and fresh paired/trusted identity/HID status checked. Cancel on
hide/close; no background or persistent automatic connection policy.
See docs/battery-reconnect.md. No TV access or feedback write IPC.
Next: capture CPU/memory profiling and DualSense capability discovery.

Native capture performance milestone: broker now polls control and
selected input FDs together, pumps ready players fairly, performs
250ms full identity sweep and 10ms loss-only resync timer. Private
capture_wait helper, capture_session deadline/mask regression, opt-in
C capture-benchmark target (tick/ready/batch, 2/3/4 players at 125Hz).
Linux ARM64 synthetic 4-pad idle CPU 25.249->3.686ms, active p95
11.363->0.272ms, all 2000 frames; staggered CPU increased. Batch
3ms had no meaningful CPU benefit and stays benchmark-only. See
docs/capture-performance.md for reproduction and limitations. Actual
TV performance remains unmeasured; no hardware feedback IPC or TV
deployment. Continue offline DualSense and transport profiling.

Capture transport milestone: optional compact-v1 advertised at capture
start, new --capture-read-compact command, LS2 validates full tuples and
normalizes to unchanged app schema; old broker uses legacy command.
Native four-player encode benchmark 4113 -> 1737 bytes, Linux CPU similar.
UI adaptive 200/400/800ms quiet polling, stable snapshots and rejects
counter regression/disconnected resurrection; actual capture independent.
No TV access. Next DualSense read-only capabilities and offline validation.

DualSense milestone: gp_read_dualsense_leds uses exact modern Linux
playstation driver (v6.6 reference), Sony 054c:0ce6/0df2, gamepad inputN
RGB multicolor channels and 5 binary white LEDs. RGB intensity follows
multi_index, global brightness separate; white pattern not player number.
Independent read-only metadata, strict LS2/model/UI validation. SDK
struct changed: rebuild clients. No TV access or driver/feedback writes.
Next: layout suggestions and hat/trigger mapping coverage offline.

Digital cruceta milestone: WGP-PAD-2 adds explicit HAT roles 6/7 mapped to
the existing four D-pad logical button bits. WGP-PAD-1 and WGP-BUTTONS-1
remain readable; exports without HAT remain v1. gp_mapping ABI expanded;
rebuild clients. Modern PlayStation trigger suggestions require exact
0x8000 version convention and full input signature. All offline.

Native game-loop milestone: gamepad/action_tracker.h offers a single-owner
allocation-free logical edge accumulator. Feed every mapped frame or NULL
on loss, take counts/state each tick. Lost/changed capabilities invalidate
pending edges; initial/resync baselines do not create presses. Four-player
example now counts short delivered pulses between game ticks. Offline.

Modern PlayStation capabilities now optionally include playstationVersions
(firmware/hardware hexadecimal u32 cached by hid-playstation). Exact
driver, parent/input directory identity and attribute ownership checked;
no HID requests. Recompile clients with the updated gp_capabilities ABI.

Auxiliary metadata: gp_read_auxiliary, positive accelerometer/gyro and
integrated/separate touchpad from exact driver-owned sysfs inputs. Modern
PlayStation siblings and legacy DS4 integrated MT slots; no raw events.
Rebuild SDK consumers. No TV access. Next capture transport and stress.

LS2 inventory shares up to eight identical authorized in-flight calls;
no cache, observation/recovery or other command coalescing. Canonical
inventory and cleanState validators redact unsolicited native data and
reject invalid button/axis shapes before consent or UI use.

Native identity uses gp_inventory_unique_match and pinned sysfs/input
node inode/rdev. Faster stat/fstat checks replace repeated realpath/dev
attribute reads on the capture hot path. Synthetic Linux identity benchmark
roughly 50% lower cost; no TV access. Next stress capture session lifecycle.

Persistent capture stress: test-capture-endurance, 1500 sessions, 235175
frames, 17345 loss injections, 3506 disconnects and 4587 matched opens/
closes; real nonblocking pipes and production capture/session code.
LS2 history checks schema/counters/terminal status; invalid read retains
cleanup-only token (no renewal); native gone clears token.
Next portable motion/touch decoder, no auxiliary device access yet.

Portable auxiliary decoder: gamepad/auxiliary_stream.h motion (complete
XYZ/RX-RY-RZ groups, raw range/resolution) and MT type B (1/2 slots,
tracking IDs, known coordinates, click), SYN_REPORT commit and loss
resync. No hardware I/O or IPC. Next verified Linux read-only adapter.

Linux auxiliary snapshots: gamepad/linux_auxiliary.h resolves modern
PlayStation siblings internally; gp_linux_motion_snapshot and
gp_linux_touch_snapshot pin and revalidate identity. Read-only ioctls,
sequential motion values, touch double-read agreement. No IPC or TV.
Next persistent native auxiliary event reader and simulated diagnostics.

Persistent auxiliary reader now wraps the portable motion and MT decoders
in a scoped read-only Linux descriptor. No physical device testing yet.
Legacy ARM headers lack INPUT_PROP_ACCELEROMETER; stable UAPI 0x06 fallback
added (9f75ce2 verified ARM package). Next: passive auxiliary diagnostics,
strict bounded protocol and UI with synthetic tests, no hardware writes.

API 13 adds explicit broker-only input/motion and input/touch observation.
Four poll/pump iterations (max 1024 records), same primary selection and
scoped auxiliary reader; strict shared validator, no fallback, no
background sampling. UI shows raw driver units, current active contacts
and loss/resync counts, never kernel tracking IDs. Physical compatibility
untested. Continue offline SDK examples and robustness checks.

Opt-in gamepad-aux-monitor example selects motion/touch/both from a
primary event name (1–60s), rotating read-only pumps and close-all on
failure. Installed SDK builds and ARM ELF verifies it; not in the IPK.

Portable gamepad/auxiliary_mapping.h provides gp_normalize_motion and
gp_normalize_touch. Uses explicit available/active masks and integer
range scaling; preserves axis orientation, no physical-unit claims.
Offline tests include int32 extremes, monotonicity and inactive slots.

Offline test matrix consolidated; CI now includes auxiliary monitor
examples and explicit production feedback OFF gate with non-null
fixture. No new hardware operation or TV access.

Observation integrity: primary and auxiliary window aggregators latch
malformed schema/ordering and over-budget faults; valid loss rebaseline
does not revive a failed window. 41 macOS and 49 Linux sanitizer tests
passed. Optional macOS sanitizer startup timed out; standard config passes.

Optional SDK multiplayer auxiliary owner uses an explicit constructor,
eight independent motion/touch channels, rotating pumps, primary instance
checks before/after opening and no automatic sensor reopen. Primary
disconnect/replacement/suspend closes owned channels; sensor-only errors
stay isolated. Primary-only binaries retain libc-only ARM verification.
Next: combined readiness scheduling and game-loop touch consumption.

Combined readiness now polls all twelve possible owned descriptors,
with separate primary/auxiliary masks and loss-only retry; installed
multiplayer monitor uses bounded monotonic scheduling. Commit edfee1f
passed 45 macOS and 53 Linux sanitizer tests and immutable IPK verification.
Portable auxiliary trackers preserve short touch/click edges and motion
extrema between game ticks, clear pending state on discontinuity and
return no tracking IDs. Physical TV acceptance still pending.

### 2026-12-01 offline continuation (no TV access)

Origin alpha now includes strict native schema/sequence validation and
shared persistent-capture validation, per-button observed press/release
counts, portable game input owner, guarded mapping templates, anonymous
WGP-SESSION-1 full-schema mappings, drift-free game clock and the
readiness-driven four-player example. The TV UI has logical slot swaps,
per-player temporary mapping, foreground battery overview, guided button
mapping, rest calibration proposals and revalidated redacted diagnostics.
50 native macOS, 58 Linux ARM64 ASan/UBSan, 133 contract and 47 full mock
browser tests pass; Svelte has zero errors/warnings (20 legacy hints).
Hosted CI success was confirmed at 79a9e6a, and local immutable f4324b7
IPK/SDK/broker verified. Later packaging work stages artifacts and verifies
the exact checksum manifest before publishing; verify HEAD and actual CI
status on resume. No target execution, install or release was performed.

When authorized to use the 2018 TV, start with passive read-only inventory
and actual app/service jail identity; preserve Magic Remote and installed
upstream app. Check checksum-verified isolated development IPK and
short-lived passive broker via the documented pilot, confirm real LS2
access, then individual native inputs and two/four independent players,
short pulses, disconnect/reconnect, battery/LED metadata and sensor
capabilities. Measure latency/CPU/RAM during games rather than infer from
synthetic host timing. Recovery, hardware outputs, persistent startup and
any driver or permission changes remain separately gated. Do not assume
2016 TV compatibility without its own inventory.

## December 1 Bluetooth recovery follow-up

The user confirmed that the runtime Bluetooth-only hid-generic dynamic ID
plus a single F4 feature report restored RetroArch after a cold-boot Sony
probe EIO. The working controller connection was left untouched throughout
the subsequent offline work. Read docs/ds3.md and docs/input-broker.md.

Private native recovery core: exact MTK UHID scan, physical address vs
reversed raw unique, instance inode, one conservative matching controller,
explicit global model/transport consent, 30s expiry, one injected bind/F4
attempt and loss-aware 500ms physical button-press proof. No live mutation
adapter or ledger yet. API 14 adds manager-only passive ds3/recovery-status
through the authenticated broker; native inventory modal includes it.

Next: physical acceptance of the read-only scanner and actual LS2 service
jail with the latest package, then a separately authorized one-shot
privileged recovery adapter. Do not disturb the current working DS3 or
Magic Remote; no automatic recovery at boot until a bounded recovery test
and multi-controller scope/rollback design are complete. USB actuation
failure and individual Bluetooth mapping roles remain unresolved.

Retail validation follow-up: actual jail UID5904/GID5000, mode0755,
root-owned ancestors. Old broker refused startup. Fixed passive-only
jail policy, retaining root-owned jail requirement for recovery/feedback
modes. Disposable chroot tests and checksum-verified ARM temporary broker
on TV passed status, DS3 HID scan, inventory, 16-button/28-axis snapshot,
500ms capture (1 frame/0 lost/0 transitions), and denied wrong-UID and
outside-jail probes. No chmod/chown, driver or pairing modifications;
temporary files removed. Installed app is still older API, no genuine
LS2 endpoint acceptance yet. Obtain explicit deployment approval before
upgrading the development IPK. See docs/input-broker.md.

API 15 is now installed from 6dc6716. User screenshot on the actual TV
confirmed Native input inventory -> Inspect Bluetooth DS3 returns the
unbound MTK HID instance 0005:054C:0268.0002 while native inventory is
empty; sysfs/dmesg independently confirm Sony probe EIO. Real LS2 and
passive broker acceptance is complete. Next implement bounded recovery
adapter/attempt ledger offline and separately authorize physical writes.
No automatic recovery or persistent privileged service yet.

2026-12-01: API 16 one-shot DS3 recovery pilot implemented and offline tests
pass (51 macOS + 61 Linux sanitized + 139 contract + 49 browser). Optional
`sh scripts/build-webos-ds3-pilot.sh` builds two separate ARM executables;
regular IPK excludes both privileged binaries. Read-only root-operator
eligibility probe on the TV succeeded for the previously unbound Bluetooth
DS3; native anonymous Luna registration failed -1027. No mutation or ledger
reservation, API 16 installation or operator broker arming yet. Next physical
acceptance is explicit user approval for a model-wide temporary binding
registration, genuine manager confirmation, fresh button event and RetroArch
check. Keep Magic Remote and other controllers intact; no policy edits or
persistent startup. See docs/ds3.md and PLAN.md.

Offline follow-up: provisional exact MTK BT legacy mapping added to C and TS;
logical Bluetooth grouping uses verified physical/reversed-unique relation
without rewriting native identity. Reversed-address persistent mappings are
not migrated and remain session-only. Temporary multiplayer overrides now
invalidate on capture loss/saturation and capture-mode changes. API 16 is
installed; the privileged pilot has not passed physical acceptance.
See the latest Bluetooth priority and execution limitation below.

USB F2-only diagnostic now available as opt-in GAMEPAD_BUILD_DS3_USB_DIAGNOSTIC.
Real retail Sony DS3 .000F on second USB host responded to the single explicit
F2 query with 18 bytes, errno0, valid identity, same instance. No F5/F4/write.
Subsequent remote report capture was not executed (see `docs/ds3.md`).
Root cause and USB recovery proof remain pending; USB work is deferred.

USB F5-only follow-up: optional standalone diagnostic supports explicit
--confirmed-f5. Actual unchanged .000F returned eight bytes, errno0,
validHostFormat=false, sameInstance=true. Immediate normal host snapshot
all zero axes, LED1, temporary files absent. No output or SET_REPORT;
unknown response byte must not be replayed. The user confirmed RetroArch
still failed after F5 and PS. USB investigation is deferred. Subsequent
deployment superseded the old installation state; see below.

Latest user priority (2026-12-01): reliable Sony DS3 and compatible Bluetooth
gameplay, manual recovery each TV boot acceptable. Follow
`docs/bluetooth-acceptance.md`: original first, reconnect and three boot
cycles, compatible controller separately, then two simultaneous pads in
RetroArch/MM2. USB gameplay and permanent recovery deferred. Existing
API 16 pilot is offline-tested but not physically accepted.
Begin with current Bluetooth connection/driver state, not further USB
feature-report experiments. Do not assume same VID/PID means same quirks.

Latest Bluetooth evidence (2026-12-02): read `docs/ds3-bluetooth-probe.md`.
Static shipping-kernel and MediaTek userspace analysis identifies an
apparent UHID SET_REPORT dispatch mismatch; two independent probe failures
occurred after about five seconds. The logs do not trace the F4 transaction.
The recorded installed 87e6520 IPK includes API 16 recovery UI/client but
not either host broker. The latest recorded Bluetooth inventory is one
unbound DS3 (.0002), no native input and broker absent. The current pilot
is single-candidate and does not provide reconnect or multiplayer recovery.
Use the latest acceptance document rather than older USB next steps.
Host authorization and physical verification remain unresolved. The
execution limitation is recorded in `docs/bluetooth-acceptance.md`; the
earlier blocked privileged startup and remote capture must not be retried
or circumvented. Preserve the existing authorization requirements.

Offline extension, 2026-12-02: the activation-only path now supports one
independently operator-armed generic-bound controller among distinct connected
DS3 instances, without additional driver registration. The per-connection
activation ledger and boot-wide binding ledger are separate; confirmation
deadlines account for the full bounded service sequence. Initial registration
still requires one unbound candidate. Read-only SSH currently refuses the
connection. No physical acceptance, host provisioning or USB pairing write.
See the latest section of docs/bluetooth-acceptance.md.

Live follow-up, 2026-12-02: TV reachable at its new DHCP address with
verified SSH host key. Original Sony DS3 connected after PS without USB
on a fresh boot; Sony probe failed after 5.03 s and the instance remained
unbound. The updated ordinary IPK is now installed and API 16 health and
installed artifact hashes are verified. No host broker was started and no
physical recovery was performed. Re-pairing is not needed for this pad.

Bluetooth fix, 2026-12-02: the root cause cannot be fixed inside the app,
so the user chose boot-time root automation. `scripts/webos/gamepad-ds3-bt`
is installed by `scripts/deploy-ds3-bt-autofix.sh` to
/var/lib/webosbrew/gamepad-manager, with hook init.d/gamepad-ds3-bt. It
registers hid-generic, binds, sends F4 via luna-send (whose reply is lost
on a pipe, so it is captured through a file) and sets player LEDs via hidraw
(Bluetooth2 output reports never reply). Accepted on the UK6950PLB: cold
boot, reconnect, user-confirmed input. The F5 decoder now accepts the real
`01 00 <host>` payload. The macOS gamepad-ds3-pair-mac tool paired clone
41:42:f3:33:25:4c with the TV (20:3d:bd:95:ea:25), but the clone never
opens a Bluetooth HID channel. TV SSH: `ssh -i ~/.ssh/id_lgtv root@192.168.1.129`.
Next: a second Bluetooth-capable pad for multi-pad, RetroArch/MM2 gameplay,
standby, and app UI status for the helper.

On-TV USB pairing, 2026-12-02: the helper pairs a plugged-in sony-driver
USB DS3 through the standalone gamepad-ds3-usb-pair tool, with backup,
readback and a toast. Three official pads were then confirmed by the user
with distinct LEDs, all working; RetroArch and MM2 work with the official
pad. Known gap: a pad connecting before the helper starts keeps the Sony
quirk and has no LED until it reconnects. Focus is official Sony pads.
