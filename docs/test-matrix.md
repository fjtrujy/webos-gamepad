# Test matrix

| Layer | Planned verification | Status |
| --- | --- | --- |
| Dependencies | Clean locked install on macOS ARM64 and pinned Alpine image | Pass; node-sass and obsolete Parcel stack removed |
| UI build | Chromium 53 legacy-only entry and syntax check | Pass static inspection; actual Chromium 53 execution pending |
| JS service | ES5 CommonJS build and extracted-IPK execution | Pass with fake LS2/helper; actual target execution pending |
| Package | Inspect IPK contents without installation | Pass |
| Local mock/service | Bluetooth flows, native USB/cache miss/error inventory and bounded service | 13/13 contract tests pass |
| Browser | Chrome navigation, management and native inventory journeys | 5/5 browser tests pass |
| Native core | CMake/CTest, Linux sanitizers, ARM ABI | Inventory fixtures pass on macOS/Linux; ARM static ABI pass |
| Target | Read-only inventory, then approved isolated hardware tests | Inventory pass; controller tests pending |

Record exact commands and observed results here. No TV deployment without
explicit approval and a safe isolated test plan.

## 2026-11-29: M0 and initial M1 verification

- macOS ARM64; Node 24.19.0, npm 11.17.0. Original `npm ci --no-audit --no-fund`
  failed in node-sass 7.0.1 (NAN/V8 SetAccessor no longer present). Removing
  node-sass and retaining the existing Dart Sass 1.54.0 resolved this.
  Clean locked installation succeeded; no retained package version changed.
  Playwright 1.65.1 was subsequently added as an exact dev dependency.
- `npm run check`: originally 3 errors; after changes, 0 errors, 0 warnings,
  2 hints for intentional legacy remote keyCode usage.
- `npm test`: 7 passed. Covers discovery idempotence, distinct physical
  addresses, connect/disconnect/forget isolation, pairing versus connection,
  confirmation, cancellation/teardown, failures and empty/four-pad fixtures.
- `npm run test:e2e`: 4 passed in installed Google Chrome, launched with a
  temporary test profile. The initial run caught card focus/menu loss on
  reordering after connection changes; stable ordering and focusable busy
  controls fixed it. Tests cover end-to-end management, passkey confirmation
  and cancellation, failure/empty states, and keyboard navigation.
- `npm run package`: pass. Artifact
  `dist/com.superd22.bluetoothhid_1.0.0_all.ipk` (397 KiB).
  SHA-256 for the observed build:
  `ebb9c548c12a3e73778e12336a71597e250bf7e933db04bc15f869b122840ca0`.
  Archive inspection confirms app and service, legacy entry is selected,
  legacy JS parses as ES2016, service JS parses as ES5. No mock fixture
  strings present in legacy production bundles. This is not a guarantee of
  Chromium 53 API compatibility or bit-for-bit reproducible IPK timestamps.
- SSH read-only inventory: ARMv7l, kernel 4.4.84-636.glacier.26, Node 0.12.2,
  glibc 2.24 and ld-linux.so.3. Bluetooth2 `adapter/getStatus` and
  `device/getStatus` returned success. One adapter, 14 cached devices and
  zero matching Bluetooth gamepad class codes at that moment. No discovery,
  pairing, configuration, file writes, or deployment on the TV.

## Local development

```sh
npm ci
npm run dev:mock
npm run check
npm test
npm run test:e2e
npm run package
```

Open the Vite URL (normally http://localhost:5173). Append
`?scenario=empty`, `?scenario=four`, `?scenario=pair-error`,
`?scenario=confirm`, `?scenario=unavailable`, `?scenario=usb`,
`?scenario=stale-cache`, or `?scenario=native-error`. The default scenario
contains two known DS3s and two discoverable controllers. All addresses
are synthetic. No actual Bluetooth radio is involved.

Browser tests use installed Google Chrome by default. Set
`PLAYWRIGHT_CHROME_CHANNEL=chromium` to use a Playwright Chromium channel
if installed. Host tools use modern Node; the target service retains its
legacy ES5 build target. Mock input events, USB-assisted pairing, persistence,
driver operations and real TV browser/service execution remain pending.

## 2026-11-29: CI-ready native inventory increment

- Initial M0/M1 was committed locally as `f733e08`; user authorized
  incremental commits. No push or release publication.
- ARM64 Alpine image pinned in `scripts/webos-image.txt`:
  `ghcr.io/fjtrujy/webosdev@sha256:9696f5f8c477775a9f0d16df7439c36996bfbf7f30d022b41b3e7404232db2c0`.
  Node 24.22.3, npm 11.19.1, cross-GCC 12.2.0. Original image-based
  npm ci failed because Parcel's native watcher needed node-gyp/Python.
  Parcel also rewrote the helper's runtime path incorrectly. Replaced
  it with direct ES5 CommonJS TypeScript compilation, removed obsolete
  unsafe service code and unused dependencies, and verified clean npm ci,
  type checks, contract tests and full IPK packaging in the pinned image.
  Host package count decreased from 1155 to 984.
- CMake/CTest inventory fixtures passed on macOS and Alpine Linux. Direct
  GCC 12 ASan/UBSan fixture execution in the Debian glibc image passed.
  Alpine lacks sanitizer runtime libraries; an experimental macOS ASan
  run hung and was interrupted. CI uses normal CTest on macOS and
  sanitizer-enabled Linux CTest. CTest has a 20-second timeout.
- Read-only real TV snapshot streamed to the host fixture parser, without
  storing raw input records or identifiers. The initial result had an
  LGE RCU false positive (0001:0001); tightened gamepad key + joystick/ABS
  requirements and added regression tests. Re-running on the TV snapshot
  returned only Bluetooth 054c:0268 with a joystick handler. No actual
  input events were consumed, no TV files written, no package installed.
- `npm run check`: 0 errors/0 warnings; 3 legacy keyCode hints.
  `npm test`: 13/13. `npm run test:e2e`: 5/5 with installed Chrome.
  Native inventory mock covers USB-only, Bluetooth cache miss, four
  devices, empty inventory, adapter outage and native service failure.
- `npm run package`: development IPK with distinct app/service IDs,
  embedded executable ARMv7 helper, ES2016 legacy app entry and ES5 JS
  service. ELF32 EABI5 soft-float, ld-linux.so.3, libc.so.6 only,
  GLIBC_2.4 symbols, no RPATH/RUNPATH. Static package checks and execution
  of extracted JS against fake LS2 and an adjacent host helper passed.
- CI workflow `.github/workflows/ci.yml` builds after Linux/macOS C tests,
  frontend checks and browser E2E; its ARM64 packaging job uses the pinned
  image. `npm run package:ci` builds an immutable committed snapshot and
  writes `build/ci/<commit>/` with IPK, SHA256SUMS, BUILD_COMMIT, BUILD_TOOLS.
  First hosted CI run 46312237646 passed all four jobs after authorized
  push; artifact 15329708982 downloaded and SHA256SUMS verified.
  Release publication is disabled until hardware acceptance and approval.

## Unified dashboard and sampled input (2026-11-29)

- `npm run check`: 0 errors, 0 warnings, 4 legacy keyCode hints.
- `npm test`: 19 contract tests. Address reconciliation, duplicate identity
  conflicts, independent simulated input, stale selection and sender/
  argument validation, bounded concurrency and error reporting.
- `npm run test:e2e`: 6 browser tests including native-only dashboard
  and input tester; mock state changes are not physical evidence.
- macOS and Alpine portable CTest: inventory and snapshot. Debian GCC
  ASan/UBSan: inventory, snapshot and injected Linux ioctl adapter.
  Ubuntu CI requires evdev headers; Alpine host image lacks them.
- ARM SDK cross-build requires evdev headers, ELF ABI and extracted service
  smoke test passed. Service API v2 is read-only and manager-sender gated.
- Target read-only inspection confirms the installed webos-service
  message.js populates sender from applicationID (stripping WAM PID).
  No new package deployed; real LS2 registration and permissions,
  Chromium 53 runtime, physical button/axis delivery and DS3 writes pending.

- Hosted tester CI run 46312614240 at 3e402a3 passed all four jobs.
- DS3 portable report and fake-I/O transaction suite: macOS CTest 3/3
  (including inventory and snapshot), Debian GCC ASan/UBSan DS3 passed.
  See docs/ds3.md for protocol assumptions and pending physical validation.

## Logical player profiles (2026-11-29)

- 22 contract tests and 8 browser tests passed; typecheck 0 errors/warnings.
- Local app storage retains unique slots across reloads; offline reservations
  survive, session/conflicted identities cannot inherit reservations, corrupt
  documents cannot be overwritten without confirmed reset.
- No claim about native player ports, LEDs, TV reboot persistence or actual
  controller connections. TV SSH was unavailable during this increment.
- Hosted profile CI run 46313496900 at 0d307f5 passed.

## Read-only DS3 USB inspection (2026-11-29)

- 24 contract tests and 9 browser tests passed; typecheck 0 errors/warnings.
- macOS CTest 4/4; Debian GCC ASan/UBSan DS3 and USB candidate fixtures pass.
- ARM SDK cross-build requires linux/input.h and linux/hidraw.h; ABI and
  extracted-service smoke checks passed. Alpine host lacks these headers.
- Manager-only read-only F2/F5 path, rejects non-USB/non-DS3/invalid
  selections, does not expose host writes. Mock UI and C parser/transaction
  fixture results are not physical hardware evidence.
- TV SSH timed out. Physical inspection, descriptor/driver compatibility,
  Luna caller permissions and eventual USB pairing writes remain pending.

## Guided DS3 reconnect observation (2026-11-29)

- 25 contract and 10 browser tests passed, zero type errors/warnings.
- Simulated DS3 USB-to-Bluetooth transition, exact-address conflict
  rejection, observation cancellation, native-only dashboard and
  subsequent controller tester verified. No physical pairing claim.
- Production IPK passes ABI/legacy JS/service smoke checks and excludes
  the simulated unplug control. Actual target runtime remains pending.
- Hosted reconnect CI run 46314148994 passed.

## Calibration preview

- 27 contract and 11 browser tests passed; typecheck 0 errors/warnings.
- Asymmetric normalization, center/deadzone/inversion, mismatched ranges,
  clamping, scoped storage, malformed storage and session-only preview
  exercised. ARM IPK checks passed. No native remapping or TV test.

## DS3 backup library (offline)

- macOS CTest 5/5; Debian GCC ASan/UBSan backup fixture passed.
- Backup binary codec rejects every single-byte mutation and truncated
  records; POSIX storage verifies private directory, no overwrite and
  symlink rejection. ARM cross-build passes. The storage library is
  not linked into an operational hardware-write endpoint.

## Adapter host comparison (offline)

- 28 contract tests and 11 browser tests passed; typecheck clean and
  ARM IPK verified. Documented OSE Bluetooth2 adapter status schema
  used in fixtures; retail TV API behavior pending. Reconnect refuses
  to proceed if the reported host is not an unambiguous powered adapter.

## Mixed native controller families (offline)

- 29 contract and 12 browser tests passed; typecheck clean and ARM
  IPK checks passed. Mixed native-only DS4, DualSense, Xbox USB and
  Switch Pro fixtures have independent state, family labels and guidance.
- Unknown and mismatched IDs fall back to generic behavior. Xbox USB
  classification is not used to infer Bluetooth support.

## Standard PIN/passkey pairing (offline)

- 31 contract tests and 13 browser tests passed, typecheck clean.
- Numeric keypad, leading zeroes, valid/invalid codes, pairing completion
  and rejected PIN tested via mock. ARM IPK verified; retail runtime
  not yet verified.

## Battery and LED metadata (offline)

- 33 contract tests, 14 browser tests and macOS CTest 6/6 passed.
- POSIX fixtures with Linux-style sysfs class links exclude unrelated
  batteries, reject malformed capacity and attribute symlinks, distinguish
  missing data from zero, and suppress ambiguous battery capacity.
- Linux sanitizer fixture and ARM package verification passed.
- Physical capability metadata, LED control and battery accuracy untested.

## DS3 activation simulation (offline)

- 36 contract tests and 15 browser tests pass, ARM IPK verified.
- Exact-instance checks, cancellation, explicit confirmation, one write
  attempt, uncertain result, unchanged input and changed capabilities
  tested. Production package excludes simulation UI. No actual activation.

## Bluetooth lifecycle coordination (offline)

- 41 contracts and 15 browser tests, clean typecheck and ARM package
  passed. Delayed discovery acquisition/release, stale owner, failed
  cleanup, duplicate acquisition and cancelled HID connection tested.
- Real retail LS2 cancellation, standby/wake and auto-reconnect remain
  unverified. No automatic reconnect or adapter reset.

## Button mapping profiles (offline)

- 44 contracts and 16 browser tests passed; typecheck and ARM IPK
  verification passed. One-to-one mapping, current pressed state,
  conflict rejection, independent storage, reload, removal and
  session-only ambiguous interfaces tested.
- Preview is app-local; native game remapping and virtual devices
  are not implemented or validated.

## Pairing ownership and visibility lifecycle (offline)

- 47 contract and 18 browser tests passed; typecheck and ARM IPK
  verification passed. Stale pairing owner, cancelled unstarted
  reservation, failed cancellation, dashboard hide/return and
  new wizard after hidden pairing tested.
- Actual retail standby/wake and Luna backend behavior remain pending.

## Native event engine and normalized client SDK (offline)

- macOS CTest 9/9; Linux ASan/UBSan event, pump and mapping fixtures pass.
- 1,000,000 interleaved raw frames and 400,000 mapped frames tested.
  Short press/release, dropped frames, bounded drain, invalidation,
  capability changes, range extremes, duplicate mappings and independent
  streams covered. These are synthetic frames, not a hardware benchmark.
- Installed external host CMake consumer runs successfully. ARMv7
  helper, monitor and external client cross-link/ELF checks pass;
  SDK archive is included in development CI. No continuous LS2 API or
  physical device testing.

## DS3 backup restoration (offline)

- macOS CTest 10/10, Linux sanitizer restore fixture and ARM SDK
  cross-build passed. Injected USB report transaction tests pair,
  backup, confirmed restore, uncertainty after unplug, changed host,
  changed controller, corrupt record, backup failure and no-op restore.
- No production hardware write or restore UI.

## Portable button profile interchange (offline)

- 11 macOS CTest tests, 48 contracts and 18 browser tests pass.
  Linux sanitizer fixture and ARM IPK/SDK checks pass.
- Shared fixture proves UI export and native parser agree exactly.
  Native tests reject truncated, invalid, duplicate, mismatched and
  trailing data; applying requires the exact button set.
- Manual export only. Axis profile sharing, game integration and
  physical target runtime remain unverified.

## Native multiplayer, event windows and complete profile (offline)

- Four-player injected transport: 40,000 per-player pumps, 20,000
  deterministic hotplug operations, balanced handle lifetimes, failed
  replacement, loss/resync, reused event and suspend.
- Event-window fixture and browser test count a brief press/release
  with neutral final state; unresolved loss is an error. Service
  rejects arbitrary duration, unauthorized caller and subscriptions.
- WGP-PAD-1 shared C/TS fixture covers axis range and calibration,
  player reservation and invalid/truncated/duplicate records.
- 14 native macOS tests, 50 contracts, 19 browser tests and ARM
  IPK/SDK checks pass. No physical target access.

- Graphical logical preview tests distinguish missing controls from
  mapped neutral input and verify calibrated axis normalization.
  Latest totals: 51 contract and 19 browser tests, ARM IPK verified.

- Persistent axis assignments, four-player temporary test positions
  and simulated bounded reconnect policy verified. Latest 57 contract
  and 21 browser tests, zero type errors/warnings, ARM IPK/SDK checks.
  Production auto-reconnect remains disabled; no real TV tests.

- Synthetic LED/rumble feedback tests cover duplicate assignment,
  unsupported capabilities, independent pulses, expiry, cancellation
  and disconnect reset. 60 contract and 22 browser tests, 14 native
  macOS tests, ARM IPK/SDK validation passed. Feedback simulation
  excluded from the production package.

- Remote navigation, explicit profile import and read-only evdev
  feedback capability reporting validated. 14 macOS native tests,
  62 contracts, 24 browser tests, Linux injected ioctl sanitizer and
  ARM IPK/SDK checks pass. Actual remote and feedback hardware remain
  unverified. A busy-menu focus regression was fixed and retested.

- DS3 mock host recovery, four-category configuration backup/restore
  and privacy-scoped diagnostic export validated. 14 native macOS,
  72 contracts and 27 browser tests, clean typecheck and ARM IPK/SDK
  checks pass. Browser storage restore is not crash-atomic; no physical
  DS3 write or TV access.

- Standard mapping suggestions, partial English/Spanish localization,
  exact polling equality and focus mutation filtering validated.
  14 native, 75 contract, 30 browser tests, zero type errors/warnings
  and ARM IPK/SDK checks pass. No physical performance measurements.

- Native four-player game example, reference-model endurance and
  advanced Spanish localization: 15 native tests, 75 contracts,
  31 browser tests, Linux sanitizer fixture and ARM SDK/IPK verification.
  No physical game execution or Bluetooth endurance validation.

## 2026-11-30 retail TV native helper (root SSH)

- CI helper from run 46428764146, SHA-256 verified before execution.
- Inventory, neutral snapshot, capabilities and idle bounded observation
  passed on the actual xpad USB controller. Eleven keys, eight axes,
  advertised rumble and 16 effect slots; no battery or LED entries.
- Retail Node 0.12.2 subprocess test: 20/20 snapshots, 10/10 observations
  returned successfully. No input changes or dropped events during the
  idle test. See compatibility.md for timing and peak RSS.
- BusyBox timeout syntax corrected during the timing harness. All three
  temporary directories independently confirmed absent after cleanup.
- Physical input changes, installed LS2 permissions, Chromium 53,
  normalized mappings, real feedback and multiplayer remain pending.

- XInput follow-up: 387 successful observation windows over 95 seconds
  during user-confirmed button presses; zero frames or changes, 389
  neutral state samples. Independent 75-second raw read returned zero
  evdev records and 19 joystick initialization records only; the user
  confirmed actuation in both captures.
  No successful physical input claim. Temporary directories removed.

- Sony USB DS3 054c:0268, sony driver: 95-second concurrent physical
  capture passed with 1124 native observations, 4434 changed frames,
  97 button transitions, zero errors/drops, 14 distinct buttons observed
  pressed and all four stick axes reaching 0..255. Raw evdev 21451
  records; joystick 10373 including 46 initialization records. Battery
  100% charging, four LED entries, no advertised force feedback.
  Legacy mapping, unobserved buttons, sensor roles, actual LS2 service
  and feedback remain unverified. Temporary directory verified absent.

## macOS local clone comparisons

- `PS3 Controller`, reported Sony, 054c:0268 revision 0100: 90.008 s
  IOKit capture, 14954 reports, 17 button usages changed, four stick
  axes reached 1..255, all 12 pressure-associated bytes changed,
  no removal or API errors. Sensor tail static; exact pressure mapping
  and motion support unverified.
- Separate 45.010 s concurrent SDL capture: 7481 HID reports, SDL
  enumerated 19 buttons/four axes, no removal or errors. Neutral only;
  SDL physical input is still unverified. Opaque HID conversion guard
  compiled and ran; no oversized values occurred in the idle retest.

- User-identified original Sony DS3: 90.007 s passive IOKit/SDL capture,
  zero HID reports, no disconnection, SDL 7190 unchanged samples per
  control. Opt-in USB F2-only activation query subsequently succeeded
  with 18 bytes, but a further 90.007 s capture yielded zero input
  reports, no disconnection or callback errors. F5 read succeeded (9 bytes),
  followed by a neutral 30.012 s capture; user clarified no button presses.
  Repeat passive capture 90.009 s: 874 reports, 11 changed button usages,
  four varying stick axes, 10 pressure-associated bytes and varying motion
  tail bytes, no removal or errors. No output/F4 writes. Fresh-connection
  activation necessity and full individual control coverage remain pending.

- Fresh original DS3 USB connection: 90.006 s unattended passive
  capture and 120.008 s user-confirmed active passive capture both
  received zero reports. Same instance after single F2 GET_REPORT
  (18 bytes): 120.006 s capture received 3129 valid 49-byte reports,
  nine button usages, four varying stick axes, six pressure-associated
  bytes and changing motion tail bytes, no removal or errors.
  Reporting began late in capture, then approximately 100 reports/s.
  No F5/F4/output after reconnect. F2 sufficiency verified for this
  session; repeatability, exact latency and full coverage unverified.

## DS3 layout and decoder regression validation

- Added exact legacy USB capability-shape contract and browser coverage,
  including session-only axis edits and guarded persistence/export.
- macOS native C suite: 16/16; application/service contract: 76/76;
  browser: 32/32; Svelte/TypeScript: 0 errors and 0 warnings.
  Production app and service builds passed.
- Native Linux ARM64 GCC 12 ASan/UBSan with evdev headers: 17/17 passed
  in the local Debian development container. The macOS ASan process
  stalled in sanitizer shadow-memory initialization before main; it was
  terminated and the four-player test now has a 20-second timeout.
- Pinned webOS ARM cross-build and standalone SDK example rebuild passed
  all six ELF interpreter, ABI, dependency and glibc <= 2.24 checks.
- New decoder coverage is synthetic; the latest macOS decoder output,
  suggested retail button associations and installed TV UI remain to be
  physically verified. No TV access or controller commands in this step.

- XInput clone 045e:028e, xpad: authorized vendor IN query
  c1/01/0100/0000/20 succeeded twice on separate USB instances. Initial
  capture lacked actuation; interrupted retest excluded. On initialized
  bus3/dev6, 95s coordinated passive capture: 1279 records, 545 frames,
  152 key records, 582 axis records, zero drops; eight distinct buttons,
  eight varying axes (including both triggers and both hat axes).
  All temporary probe directories verified absent. Matched fresh baseline
  and production integration remain pending; do not infer universal quirk.

- Guarded initialization implementation: macOS native 17/17; Linux
  ARM64 ASan/UBSan with opt-in diagnostic 20/20; contract tests 81/81;
  browser tests 33/33. Zero Svelte errors/warnings. Production app/service
  builds passed and mock initialization UI was absent from app assets.
  Pinned ARM diagnostic cross-build and the six standard helper/SDK ELF
  checks passed. Actual execution of the new diagnostic on TV remains
  pending; all tests here were local/simulated.

- Subsequent matched TV validation: fresh bus3/dev7 input9/event6,
  95s coordinated passive baseline zero events, guarded diagnostic
  fingerprint match and one successful request, 95s post-query 543
  records / 261 frames / 134 key / 148 ABS / zero drops. Ten pressed
  button codes and five varying axes in this capture; eight axes across
  both positive captures. Same instance and xpad driver before/after;
  temporary diagnostic removed and absence verified. Production LS2
  permissions and consent/attempt ownership remain pending.

- Production XInput session/consent integration: macOS 17/17; Linux
  ARM64 ASan/UBSan 21/21; contracts 84/84; browser 33/33; Svelte zero
  errors and warnings. New tests cover volatile native ledger and
  service sender/identity/consent/expiration/replay checks. Actual
  recovery UI exercised through mock LS2 transport. ARM helper and SDK
  passed six ELF checks; local IPK extraction validated exact manifest,
  legacy JS and adjacent helper invocation with fixed XInput arguments.
  The updated service/adapter has not been executed on the TV. Read-only
  permission check found USB node mode0600 root and /dev/shm sticky
  root-owned tmpfs; no privilege or system modifications performed.

## First authorized production deployment — 2026-11-30

- Installed hosted CI artifact 15426820546 (run 46518864712, commit
  acbad88a66dc156b394ce0e24b5a9892aeab08c2). Both artifact checksums and
  provenance verified; transferred IPK SHA-256
  038d8a154846c483dd05d7bb5c0e24e570f48185aca75272c476393ad69d8263
  matched on TV. Installed helper SHA-256
  3ec183fcfd825a4207cbcbe896fba9c31663aa6e8ce077a15dfb7f41a7333046
  matched the CI archive. Old ares-cli 2.3.1 on Mac Node 24 failed
  util.isDate; a process-local compatibility shim allowed transfer but
  remote exec still failed. Used the native dev/install Luna endpoint;
  status 30 installed. Uploaded IPK removed and absence verified.
- Actual LS2 health returned API v7, XInput initialization advertised.
  ApplicationManager launch succeeded and running/listApps confirmed
  com.fjtrujy.webosgamepad, WebAppMgr PID 4617. A root luna-send caller
  was correctly denied input/list (error 6); genuine app sender and
  visible UI behavior remain unverified. Service process UID 5904,
  GID 5000, supplementary groups 44/777, CapEff 0. Selected event6 is
  mode 0660 owner/group 0/505; USB bus3/device4 is 0600 owner/group 0/0.
  These DAC permissions do not grant the service access; actual app
  recovery request has not been executed. No privilege, permission,
  driver, pairing or ledger changes made.
- Explicitly authorized removal of com.superd22.bluetoothhid using
  dev/remove; status 31 removed. Original app and service paths absent
  in both developer/cryptofs locations, and listApps no longer lists it.
  New app remains running and health responds after removal. xpad remains
  bound. Next validate UI and legitimate app requests; design scoped
  access strategy before requesting authorization for any system changes.

### Installed service isolation diagnosis

User confirmed the installed dashboard displays the controller but input
options do not work. Fresh USB bus3/device7, input9/event6, xpad. Service
PID 5378 UID5904 GID5000 supplementary groups44/777, CapEff0. A separate
Node process dropped to those credentials (plus primary group) outside
the jail: procfs inventory read succeeded, event6 and usbfs device read
both failed EACCES. Actual service root is
/var/palm/jail/com.fjtrujy.webosgamepad.service; procfs inventory and
boot_id are visible, but /dev/input/event6, /dev/bus/usb/003/007 and
/sys/bus/usb/devices/3-1/descriptors are absent. Its /dev/shm is a separate
tmpfs with mode0777, not the sticky host mount assumed by the ledger.
No ACL tools found. Thus host device permissions alone cannot repair
this; the service's filesystem isolation must also be addressed using a
narrow supported privileged component or equivalent scoped access.
No permission, driver, mount, pairing or ledger changes made; no new
vendor transfer. Next design a restricted broker and fail-closed access
checks; get explicit approval before deploying any privileged component.

## 2026-12-01: offline capture endurance and auxiliary sensors

No TV access, hardware operations, deployment, or release in this session.

| Capability | Offline evidence | Physical acceptance |
| --- | --- | --- |
| Shared inventory and canonical response validation | 121 service contracts (whole suite) | LS2 on target pending |
| Pinned native identity and event reuse | Linux injected identity tests; synthetic syscall benchmark | Actual target sysfs/device nodes pending |
| Persistent multi-controller capture | 1500 synthetic sessions, 235175 frames, 17345 injected drops, 3506 disconnects; all 4587 opened readers closed | Real concurrent controllers pending |
| Motion and MT decoding | Portable/injected tests, 200000 synthetic touch frames, 1031 injected drops | Modern sensor interfaces on target not established |
| Auxiliary native readers | Read-only injected ioctl, partial read, loss/resync, stale identity tests | Separate evdev ownership and actual event formats pending |
| API 13 observations | Authenticated broker/chroot checks, strict shared parser, 42 browser journeys (whole suite) | Genuine app sender and sensor reads on TV pending |
| SDK normalization and monitor | Installed SDK consumer, raw/normalized ranges, help/invalid argument tests | Actual motion accuracy, touch response and latency pending |
| Physical rumble and LEDs | Simulation and private injected adapters only; production feedback gate OFF verified | Not enabled; separate authorization and testing required |

Source baseline d7d1410: 41/41 native macOS tests (examples enabled),
49/49 Linux ARM64 ASan/UBSan tests (examples and experimental adapters
enabled), 121/121 contracts, 42/42 browser tests, Svelte zero errors and
warnings (19 legacy hints). Installed SDK consumers linked and ran smoke
tests on host; ARM examples were compiled and checked, not executed.
The immutable local IPK, SDK archive and standalone broker passed all
three checksum checks. See `build/ci/d7d141019eaf772d6d2928c24a7aab429b28b72d/`.
The production configuration additionally passed an isolated Linux
feedback-gate regression with a plausible but nonexistent selection.
CI now runs this gate explicitly with experimental feedback OFF and
includes the auxiliary example in both native and installed SDK checks.
These results do not establish TV driver support, jail integration,
calibrated sensor readings, or physical feedback compatibility.

## 2026-12-01: subsequent offline integration and TV UI

| Capability | Offline evidence | Physical acceptance |
| --- | --- | --- |
| Four-player input owner and auxiliary channels | Injected ownership, readiness/loss/disconnect and 240000 callback game-tick tests | Concurrent native game input and sensors pending |
| Native mapping templates and anonymous profiles | Shared C/TS fixtures, complete capability schema and explicit selection | Confirm every physical control for each model |
| Per-button capture diagnostics | Native saturation/short pulse/endurance tests, strict shared parser and browser fixtures | Real pulse timing, loss and throughput pending |
| Game clock and readiness loop | All 1000 supported rates, rational deadlines, rollback/overflow/overrun tests | TV scheduler and load measurements pending |
| Mapping and calibration UI | Guided button mapping, temporary four-player mappings, logical slot swap, rest sample preview | Real controller usability and remote navigation pending |
| Battery overview and diagnostic report | Sequential reads, expiry, cancellation and inventory-change rejection | Actual metadata and standby behavior pending |

50/50 macOS native and 58/58 Linux ARM64 ASan/UBSan tests passed.
Hosted CI succeeded for 79a9e6a, and immutable aa2502f package/SDK/broker
passed ARM ELF checks, extracted-service tests and SHA256 verification.
Later changes are tested independently; no target execution, install,
publication or hardware writes were performed.
