# webOS Gamepad Manager — Engineering and Product Plan

## 1. Mission

Evolve Superd22/webos-gamepad into a dependable, comprehensive, TV-first gamepad manager for rooted LG webOS televisions. The primary outcome is that owners can pair, activate, test, configure, reconnect, disconnect and forget controllers from the television itself, without SSH, manual shell commands or game-specific patches. It should serve native applications such as RetroArch, Micro Machines 2 and Moonlight and expose documented integration options for other applications.

Aim to be the most useful gamepad manager in the webOS homebrew ecosystem, not merely a Bluetooth pairing frontend. Prioritize reliability, ease of use, safety and measured hardware compatibility over the number of features.

## 2. Baseline and evidence (2026-11-29)

- Local repository: `/Users/fjtrujy/Projects/webos-gamepad`.
- Origin: `git@github.com:fjtrujy/webos-gamepad.git`; upstream project: https://github.com/Superd22/webos-gamepad.
- Initial branch: `alpha`; HEAD and origin/alpha: `0b3a0edeec2e1406c8da73d829d86db65f868c77` (`oopsie`). Working tree was clean before this plan.
- Existing app ID `com.superd22.bluetoothhid`, JS service `com.superd22.bluetoothhid.service3`; app manifest version 1.0.0, root package version 0.0.1. Preserve upstream GPL-3.0 license and attribution.
- Existing UI: Svelte 3, TypeScript, Vite 3, RxJS, spatial-navigation. `app/vite.config.ts` deliberately targets Chrome 53 and strips modern bundles in the TV build. Maintain a distinct modern browser development build and retain the existing Chromium 53 production target for now.
- Existing JS service: TypeScript + Parcel, with target Node 0.10 in `services/web-input/package.json`. Treat that target as a compatibility constraint until actual TV runtime requirements are measured.
- Existing package script: builds UI/service and packages with ares-package. Original release workflow uses Node 16 and semantic-release; local Mac currently has Node v24.19.0/npm 11.17.0. Legacy dependencies include node-sass 7.0.1. The root dev/check scripts may not point to the app workspace correctly; verify, do not assume working.
- Existing README acknowledges intermittent native gamepad support and incomplete web-app support/passkey pairing. Existing docs.md explicitly requests a local webos-service mock.
- Code audit leads: App.svelte directly subscribes to bluetooth2 and filters devices by paired; this may omit working legacy controllers. DeviceCard/DeviceFinder call discovery, pairing, HID connect/disconnect and unpair directly. InputService parses /proc/bus/input/devices and uses input-event.Keyboard for input; robust capabilities/axes, identity and lifetime handling are needed. Service manifest command names and actual endpoints differ; audit registration. InitHidsCommand removes apparently stale event nodes using rm -rf, and EnsureIsSendingEventsCommand changes event-node permissions. Do NOT run those recovery paths unchanged during baseline TV tests. Audit/replace them with narrow, validated, reversible operations.
- Current release installed on TV: upstream v1.0.0-alpha.5 GamePads; its UI did not discover the tested DS3 devices. Keep a rollback path and do not overwrite it with an untested build.
- No upstream fetch, dependency installation, build, source change or TV mutation has been performed for this planning step.

### Primary hardware and deferred compatibility target

- Rooted LG 65UK6950PLB (2018), webOS 4.4.3, firmware 05.50.70, ARMv7, Linux 4.4.84-636.glacier.26. SSH alias `lgtv-root` on Mac (confirmed reachable at plan creation). Homebrew Channel installed.
- Future compatibility target (deferred): LG 55UH650V (2016), originally webOS 3.0 with Chromium 38, verified against LG product specifications and developer documentation. Its actual installed firmware/webOS version, kernel, CPU/ABI, libc, Node/LS2 runtime, Bluetooth service names and capabilities, root/Homebrew availability and SSH configuration are not yet measured. Do not reuse the 2018 TV's SSH alias or assume the same hardware or service APIs.
- **Current implementation target: the 2018 LG on webOS 4.x / Chromium 53.** Do not change the frontend architecture or impose webOS 3.x requirements solely because of the older TV. Keep platform boundaries portable; revisit compatibility after inspecting the 2016 device. It is not a gate for the current milestones.
- Official sources: https://www.lg.com/uk/tvs/led-tv/55uh650v/ and https://webostv.developer.lge.com/develop/specifications/web-api-and-web-engine (webOS 3.x = Chromium 38; 4.x = Chromium 53). These establish original platform generations, not the current firmware of the user's second TV.
- When work on the 2016 target resumes, begin with read-only capability and runtime inventory. Verify root/Homebrew prerequisites separately; do not assume the same rooting method applies.
- Proprietary `com.webos.service.bluetooth2`; do not assume BlueZ, systemd, udev, modern kernel APIs, modern Node, or full Gamepad API support.
- Wi-Fi/Bluetooth and Magic Remote restored after reseating module; preserve their operation.
- Existing known build image: `ghcr.io/fjtrujy/webosdev:latest`, already used for native ARM webOS MM2. Inspect/pin its digest and cross-toolchain/runtime compatibility before reuse. Prefer Alpine for new CI containers if practical.
- References: LG webOS documentation, webosbrew documentation, upstream source, Linux hid-sony and HIDAPI. Check versions and capabilities against the actual TV; no unverified assumptions about proprietary API behavior.

### Empirical controller findings (from prior TV sessions; reproduce when needed)

- Original Sony DualShock 3, USB VID:PID 054c:0268, native sony driver works over USB. USB feature report F5 stores host Bluetooth address; F2 identifies the controller. A read/backup/validated write/read-back sequence successfully set the TV as host, then the controller connected over Bluetooth.
- TV Bluetooth DS3: sony probe failed EIO; adding a runtime Bluetooth-only dynamic ID to hid-generic (`0005 054c 0268`) allowed a Linux event/js device to exist. Generic HID alone did not produce usable input until a feature report was sent through Bluetooth2:
  `luna-send -n 1 -f luna://com.webos.service.bluetooth2/hid/internal/setReport '{"address":"<verified-controller-mac>","reportType":"feature","reportData":[244,66,3,0,0]}'`
  This returned success and physical controls were confirmed in RetroArch. Confirm fresh input after the operation; a successful Luna response alone is not sufficient.
- A connected DS3 may report paired:false or disappear from Bluetooth2 device cache (error 106), while a Linux HID node remains. This is an observed discrepancy, not proof of a specific cache bug. Discovery may correlate with the problem; investigate rather than assuming causation.
- Another USB Sony-compatible DS3 worked when its exact HID instance was bound to sony; LED2 could be set via its specific sysfs LEDs. A previously added USB generic dynamic ID affected rebinding on replug; do not make blanket driver changes permanent.
- One clone with the same VID/PID repeatedly disconnected and sony returned EPROTO. Another USB pad enumerated as XInput 045e:028e using xpad, not hidraw. VID/PID alone is insufficient for identifying or applying quirks.
- Native RetroArch detected two controllers. MM2 initially failed because it opened only one SDL controller and leaked menu-to-DOS keyboard mappings into multiplayer. A local correction implementing four independent SDL slots, direct race input and hotplug passed 110/110 desktop tests; the user confirmed two-player gameplay on TV. App-level fixes remain distinct from system-level controller management. Do not edit the MM2 repository as part of this project.
- Browser Gamepad API did not expose the tested USB/Bluetooth DS3 on this TV. Native input, the manager's own diagnostic UI, and third-party web-app integration are different compatibility targets.
- Store real controller addresses and device identity only in local runtime state or explicitly sanitized fixtures, not public source. Device/event numbers are ephemeral; rediscover before each operation.

## 3. Product requirements

### Everyday user experience

- Clear dashboard of USB and Bluetooth gamepads, known/discovered/connected/active status, controller family, transport, logical player, battery and LED status where supported.
- Guided Add Controller wizard: model-specific instructions, standard Bluetooth discover/pair flow, PIN/passkey/confirmation when supported, DS3 USB-assisted pairing, meaningful failure explanation and retry/cancel.
- Connect/reconnect, disconnect (retain pairing), forget (remove bond and manager record, with precise outcome), change player, identify via LED/rumble, rename, configuration and test.
- Distinguish paired, transport connected, HID present, driver ready, activated and actively reporting input. Never present a stale node or a successful RPC as evidence of usable input.
- Real-time controller tester: normalized buttons, D-pad, both analog sticks, triggers/pressure if available, neutral/deadzone view and optional raw gamepad-only data; battery/rumble/LED capabilities must be independently detected.
- Per-device profiles: friendly name, logical slot, auto-connect policy, supported calibration/deadzone/inversion/remapping, preferred transport and optional feedback. Separate manager-local calibration from changes visible to other applications; don't promise universal remapping until implemented and verified.
- TV-first UX: Magic Remote pointer, directional navigation, Enter/Back, accessible focus and contrast, readable 720p/1080p/4K layouts, offline operation, actionable errors, English and Spanish localization readiness.
- Advanced diagnostics: service health, driver/capabilities, event delivery, permissions, timestamps, retry history, export redacted logs, safe repair actions and rollback. No surveillance of unrelated input devices.
- Clear opt-in startup/reconnect behavior and service disable/reset/uninstall. Manager should not be required to stay open during play.

### System behavior

- Support at least four concurrent physical gamepads; stable manager identities and logical player preferences across reconnect/reboot. Guarantee no duplicate logical device for multiple event handlers or USB/Bluetooth transition.
- A logical slot/LED does NOT guarantee SDL or any third-party game's port index. Investigate supported player-index APIs, documented integration and optional virtual devices; report per-app verification honestly.
- Native compatibility uses existing Linux input devices whenever possible, avoids double input, avoids exclusive grabs except a deliberate reversible remapping mode.
- Preserve original TV keyboard/mouse/remote behavior and other Bluetooth profiles. Do not reset the adapter or change global permissions automatically.
- Detect platform and capabilities at runtime, degrade gracefully if root, Bluetooth2, hidraw, UHID, uinput, an operation, or an optional feature is missing.

## 4. Architecture and implementation principles

Retain the upstream app and packaging while evolving the implementation incrementally. Do not rewrite everything before reproducing the baseline.

- UI: reusable Svelte components, typed GamepadManager API, service-independent stores, no direct Luna calls scattered across components. Real Luna adapter and deterministic mock adapter use the same contract.
- JS service: initially keep compatible upstream registration/transport and lifecycle where viable. Validate caller permissions and payloads, track/cancel subscriptions, emit structured responses/errors. Audit actual Luna registrations and service manifest. Decide after a proof of concept whether to retain JS as a thin RPC bridge or use a native LS2 service. Do not assume native service registration is supported.
- C core: portable controller identity, capability detection, report encoding/decoding, slot allocation, state reconciliation, retry policies, persistence model; pure functions and injected interfaces for IO/time. Use C/CMake/CTest, not Python, for production native code and native test tools.
- Platform IO: Linux/webOS sysfs, evdev, hidraw and proprietary Bluetooth2 adapter, each behind a small interface. Use bounded operations, verified file descriptors/device identity, nonblocking IO, bounded retries, explicit cancellation and cleanup. HIDAPI is an optional macOS/Linux host adapter; validate whether the TV cross-toolchain/runtime can use it before adding a target dependency.
- Driver modules: table-driven supported capabilities/quirks, model-specific reports, Sony original and clones separated when behavior differs; no blind reports to unidentified devices.
- Prefer existing kernel drivers, then narrowly scoped verified quirks, then optional userspace fallback only when justified. Avoid kernel/firmware changes.
- Persistent state: versioned schema, atomic writes, safe permissions, migration/reset/backup. Keep paired identity separate from transient kernel devices; protect identifiers.
- IPC: typed API with schema/version and operation IDs, bounded responses/subscriptions. Proposed methods (names provisional): list, watch, capabilities, discover/start, discover/stop, pair/start, pair/confirm, pair/cancel, connect, disconnect, forget, activate, assignPlayer, get/setProfile, identify, test/start, test/stop, diagnostics, service/settings. Define exact request/response semantics and error codes before committing interface.
- Service lifecycle: one owner for each operation/device; reconcile startup, event stream and polling; no duplicate readers, subscriptions or timers. Handle suspension/resume, adapter power changes, lost RPC replies, service restarts and shutdown.
- Design state transitions with separate facts rather than a single misleading connected flag. Model discovered/known, bond state (including host-address-programmed), transport, HID/driver state, activation, recent input, assigned slot, operation status and recoverable error. Use idempotent connect/activate/forget and generation IDs to reject stale callbacks.

### SDL2 and future frontend decision

- Retain the existing Svelte/TypeScript frontend and mock-first workflow for the current milestones. Do not commit to a frontend rewrite merely to anticipate the older TV.
- SDL2 is a candidate for a portable native GUI or controller tester, and can simplify enumeration, normalized buttons/axes and hotplug of controllers exposed by the operating system. It cannot replace the platform-specific Bluetooth pairing/bond management, DS3 host-address programming, activation, driver recovery or service lifecycle. Those remain behind independent platform adapters.
- Keep the C core and management API independent of Svelte, SDL2 and the choice of GUI. Evaluate SDL2 through a focused proof of concept only if it provides a concrete benefit; compare renderer availability, text/input accessibility, resource usage, local testing and TV compatibility before any frontend migration.
- Deferred webOS 3.x work: inventory the 55UH650V, then determine whether Chromium 38 transpilation/polyfills/CSS changes, a native SDL2 UI, alternate Bluetooth service adapters, or a different native ABI/build are actually needed. Prefer one IPK if verified compatible, but do not assume common ABI or APIs. Add generation-specific mocks and real-hardware acceptance tests only when this work is resumed.
- Maintain a compatibility matrix and low resource usage throughout; distinguish untested hardware from unsupported hardware. Do not claim webOS 3.x compatibility until verified.

## 5. Local-first development and test strategy

The goal is to make the large majority of logic and UI testable without the TV. Only actual proprietary Bluetooth2 behavior, target permissions/ABI and physical radio/HID integration require real hardware.

| Layer | macOS/browser | Linux/Docker | Real webOS TV |
|---|---|---|---|
| UI/navigation | Vite + browser, mock | headless browser CI | Magic Remote, Chromium 53 (38 deferred) |
| JS service/API | injected fake Luna | contract/integration tests | actual JS runtime and RPC |
| C core/protocols | native CTest | CTest + sanitizers | smoke/target tests |
| USB/Bluetooth HID | optional HIDAPI physical tests | fake fixtures; optional native Linux hardware | real drivers, USB/BT |
| Kernel input | fixture/adapter tests | optional evdev/uinput harness | real permissions and consumers |
| Packaging | Docker cross-build | ARM cross-build & IPK inspection | installation/startup |
| Compatibility | mock, SDL host tests | SDL virtual tests | RetroArch, MM2, Moonlight, web app experiments |

Docker on macOS is not assumed to have direct access to the Mac's USB/Bluetooth hardware. LG Simulator may assist UI testing but does not replace proprietary services or native hardware testing.

### Mock requirements

- In-memory deterministic device store and simulated Luna request/subscription transport; no TV access required. Inject time/latency and controllable error outcomes.
- Browser scenarios: empty list, USB DS3 ready to pair, two identical DS3s, disconnected known pad, standard BT pairing/confirmation, failed/cancelled pairing, stale device cache, HID present but inactive, incompatible clone, Xbox USB-only, four pads, disconnect/reconnect, missing permissions, adapter unavailable.
- Simulated gamepad button/axis/trigger/battery/LED events, test UI, reset fixtures, persistence/reload. Keyboard/mouse accessible simulation controls.
- Mock service must exercise the same API contract and state transitions as production, not a separate fake UI. Unit tests for subscription cancellation, operation races, timeout/retry, duplicate discovery and error recovery.
- Browser automation (e.g. Playwright) for critical journeys and navigation; use an explicit supported local browser installation. Verify legacy TV output separately.

### Proposed developer commands (implement and document; not present yet)

```sh
npm ci
npm run dev:mock
npm run test
npm run test:e2e
npm run check
cmake -S . -B build/native -DBUILD_TESTING=ON
cmake --build build/native
ctest --test-dir build/native --output-on-failure
npm run package
```

Prefer small C fixtures/tools for native test harnesses. Use reproducible pinned Node and package versions, update legacy dependencies incrementally (e.g. replace node-sass with Dart Sass if required), retain Chromium 53 for the initial production bundle and verify the primary TV service runtime. Do not blindly upgrade dependencies or introduce Python tooling for the native stack.

## 6. Milestones and acceptance gates

### M0 — Baseline audit and reproducibility
- [x] Inspect AGENTS.md if present, git status, branches, remote/upstream relationship, existing scripts, dependency lock, service manifests and actual UI/service code; record upstream baseline and known risks.
- [x] Reproduce the original app build/package without modifying TV. Document supported Node versions, actual output and any necessary minimal build fixes; inspect package and legacy JS syntax.
- [x] Identify actual TV service runtime and Bluetooth2 capabilities via read-only diagnostics when needed, but no TV mutations.
- [x] Establish docs/architecture.md, docs/compatibility.md and docs/test-matrix.md (or equivalent), update this plan with evidence and task statuses.
- Gate: reproducible build or documented concrete blocker; a known baseline with a safe test plan.

- [x] Inventory the primary TV; document actual firmware, architecture, loader/libc, kernel, service runtime and available Bluetooth/HID methods. Inventory the 55UH650V in a separate deferred compatibility milestone, not as a prerequisite. Initial status queries verified; full proprietary HID method semantics remain a hardware validation task.

### M1 — Local development, mock service and tests
- [x] Add typed transport interface and mock/real adapters, remove hard-coded placeholder device list, deterministic scenarios, subscription cleanup (initial Bluetooth scope).
- [x] Get local Vite UI running from the Mac, correct dev/check commands, test mock pairing/disconnect/forget, navigation and error states.
- [ ] Add JS unit/contract tests and browser E2E smoke tests; keep the current TV legacy build functional and validate Chromium 53 compatibility.
- Gate: developer can run and interact with realistic multiple controllers in browser without TV, automated scenarios pass.

### M2 — Portable C core and safe native integration
- [ ] Define device identity, capabilities, controller report parsing/encoding, slot allocator, state reconciliation, structured errors, persistent profiles.
- [ ] Add portable CMake/CTest targets, fake IO, Linux inventory/proc/sysfs parser and event handling, sanitized fixtures, macOS HIDAPI diagnostics if justified.
- [ ] Integrate with JS bridge or native service after feasibility test; strict privilege boundary, validated device paths, bounded IPC, service lifecycle.
- [ ] Cross-compile ARM with existing image; inspect ELF ABI, dependencies, RPATH and IPK contents; smoke-test on TV without replacing old app until safe.
- Gate: C tests pass on macOS/Linux; native package ABI and loading are verified on the primary TV; read-only inventory reports verified gamepad identities and does not interfere with the remote.

### M3 — Complete DualShock 3 flow (first physical-controller target)
- [ ] Enumerate verified original USB DS3; read F2/F5, backup previous host, write only after explicit user confirms pairing to this TV, verify read-back. Handle clones and errors without indiscriminate writes.
- [ ] Guided disconnect USB/press PS, discover/observe BT incoming link, correlate identity, reconcile Bluetooth2 vs kernel state.
- [ ] Implement verified activation feature report and targeted recovery; monitor actual input, use bounded retry/backoff, keep generic HID workaround opt-in and scoped to validated device/family.
- [ ] Set per-controller LEDs, identify/rumble and battery if supported; preserve prior configuration and support manual correction.
- [ ] Test disconnect, reconnect, forget and re-pair; explain DS3 host address vs Bluetooth bond. Forget should not falsely claim remote host address cleared if controller unavailable; offer explicit USB reset/restore only if supported.
- [ ] Validate two real DS3s concurrently in tester, MM2 and RetroArch; one unplug/reconnect must not disturb another or Magic Remote.
- Gate: user can complete ordinary DS3 pairing/configuration/test/forget from TV UI with no SSH, repeated cycles work; failures visibly distinguished.

### M4 — Persistence, lifecycle and reliable multi-controller use
- [ ] Persistent identities/slots/preferences; robust boot and standby/wake behavior, opt-in auto-start/auto-reconnect via supported Homebrew mechanism.
- [ ] Handle stale Bluetooth2 cache and orphaned kernel devices without deleting event nodes or resetting adapter blindly; targeted recovery, manual fallback, logs and rollback.
- [ ] Four-device simulated and physical validation as hardware becomes available; simultaneous native application use, no double devices or stuck buttons.
- [ ] Clarify logical player/LED versus real native port assignments, offer documented app integration where needed.
- Gate: repeat reboot/standby/hotplug tests, service disable/uninstall and rollback leave TV usable.

### M5 — Broader controller support
- [ ] Standard Bluetooth HID pairing with confirmation/PIN flows as supported.
- [ ] DualShock 4 and DualSense (USB/BT), model-specific capabilities and reports after verification.
- [ ] Xbox USB and Bluetooth models, Switch Pro/other common HID controllers, generic pads and clones based on actual hardware and evidence. Avoid treating XInput over USB as Bluetooth capability.
- [ ] Maintain model/transport/firmware/feature test matrix: detected, pair, activate, inputs, analog, LED, battery, rumble, reconnect, forget, native/web apps; mark not-tested/unsupported/partial distinctly.
- Gate: every claimed supported model has repeatable test evidence; unsupported devices still reported safely.

### M6 — Advanced configuration and application integration
- [ ] Calibration, deadzones, axis inversion, mapping profiles, optional feedback and battery notifications.
- [ ] Investigate uinput/UHID virtual gamepads only if necessary to support reliable remapping or normalization. Keep opt-in, prevent duplicate input, release state on disconnect, measure latency, avoid grabbing unrelated devices.
- [ ] Document native SDL/Linux integrations, real port-order behavior, RetroArch/MM2/Moonlight compatibility. Validate web Gamepad API separately; consider app-side SDK/Luna subscription only where supported, never promise global web injection.
- [ ] Performance: measure event-to-consumer latency and idle CPU/RAM; bound logs, queues and reconnect loops. Test under actual gameplay.
- Gate: opt-in profiles behave predictably; native consumers see exactly intended devices; no unjustified performance claims.

### M7 — Release quality and community
- [ ] Polished TV UI, localization, accessible navigation, controller tester and concise guided troubleshooting.
- [x] CI for locked frontend dependencies, type checking, mock/browser tests, C tests on macOS/Linux, sanitizers, ARM IPK builds and artifact checksums/build provenance. First hosted run passed and artifact checksum verified. Publication remains gated.
- [x] Decide development app/service namespace (prefer separate fork/test ID to avoid overwriting upstream installation, after auditing all hard-coded IDs); document migration and compatibility. Preserve upstream attribution. Development ID `com.fjtrujy.webosgamepad` and service `com.fjtrujy.webosgamepad.service`.
- [ ] Clean release manifests and metadata, accurate root requirements, supported versions and limitations, install/update/uninstall instructions, rollback IPK; no secrets or real device addresses in releases.
- [ ] Contribute portable improvements upstream where appropriate, keep meaningful commits and reviewable PRs. Publish only validated releases; explore Homebrew Channel distribution.
- Gate: clean install/update/uninstall, reproducible artifact, known compatibility matrix, documented recovery and verified real hardware tests on the primary LG model. A release must not claim webOS 3.0 support until validated on the 55UH650V; that compatibility work is deferred and does not block the current release.

## 7. Guardrails and definition of done

- Rooted TV is a real household device, not a disposable emulator. Do not delete /dev/input nodes, use wildcard chmod/chown, change global driver IDs indiscriminately, disable the Magic Remote, alter firmware, touch HDMI/Wi-Fi settings, or restart Bluetooth services automatically. Any potentially disruptive operation must be scoped, explained, reversible and explicitly authorized.
- Treat device identity, report format, current kernel binding and transport as prerequisites for hardware writes. Never guess based on hidrawN or VID/PID alone. Do not record unrelated keyboard/remote input. No arbitrary shell execution via UI/IPC, shell interpolation of untrusted addresses or paths, unbounded logs, or network exposure of privileged endpoints.
- Discovery must have bounded lifetime, cancellation and ownership; never remove a working connection merely because the Bluetooth device list is incomplete.
- Keep existing pairing data/configuration and an uninstall/rollback path. Do not automatically install privileged boot persistence before the user approves it.
- A milestone is complete only with actual tests, exact commands/results and documented limitations. Mark hardware tests pending until physically observed. Do not equate simulator, mock or successful RPC results with verified TV behavior.
- Every substantial change: run relevant tests, record commands/counts, build provenance, touched files and unresolved issues; update this plan and compatibility matrix. Keep commits in English, avoid unrelated changes, do not push/publish without authorization.
- Release success: nontechnical owner can use the TV UI to add, use, configure, reconnect and forget supported controllers, with explicit recovery paths; controller input remains usable in tested native apps and remote remains functional.

## 8. Immediate next steps

M0 baseline/build gate has been satisfied; initial M1 Bluetooth management
flows and M2 read-only native inventory are implemented and tested locally.
The development IPK is built using the pinned existing ARM64 Alpine SDK.
Unsafe upstream recovery endpoints were removed and the development
namespace is isolated. Unified identity reconciliation and sampled controller
state testing are implemented and hosted CI verified. M3 has a portable DS3
report codec, fake-I/O pairing transaction and read-only USB inspection.
Continue with physical inspection validation, verified write adapter,
guided pairing and lifecycle. A read-only guided reconnect observation
flow is implemented locally. Logical player reservations
and app-local profile persistence have been implemented and tested.
Real TV service execution and Chromium 53
validation remain pending; do not install without explicit approval.

### 2026-11-29 implementation progress

- Baseline confirmed at alpha 0b3a0ed, with the two roadmap files originally
  untracked. No pushes or deployment.
- Node 24.19.0 / npm 11.17.0 original locked installation failed because
  node-sass 7.0.1 used removed V8 APIs. Removed node-sass in favor of the
  already-locked Dart Sass; clean install and both original build targets
  succeeded. Retained dependency versions unchanged before adding the
  exact Playwright test dependency.
- Typed Bluetooth management layer and shared Luna transport now back the
  existing Svelte dashboard, cards and pairing UI. Six scenarios include
  four simultaneous synthetic pads, empty adapter, failed pairing, passkey
  confirmation and unavailable adapter. Removed placeholder devices and
  direct component Luna calls; added cancellation, bounded requests and
  stable card ordering. Mock-only UI/fixtures excluded from production.
- Verification: svelte-check 0 errors/0 warnings (2 legacy keyCode hints);
  7/7 management contract tests, 4/4 installed Chrome browser tests;
  app/service/IPK build passed. Initial E2E test exposed a focus loss when
  cards reordered; fixed and reran. Production legacy entry and static
  syntax verified, but no real Chromium 53 execution yet.
- Read-only TV inventory: ARMv7l, Linux 4.4.84-636.glacier.26, Node 0.12.2,
  glibc 2.24, ld-linux.so.3. Bluetooth2 adapter/getStatus and device/getStatus
  succeeded; one adapter, 14 cached devices, no recognized Bluetooth
  joystick/gamepad class codes at that moment. Do not interpret cache
  absence as lack of native HID devices. A normalized native inventory is
  required for the DS3 and USB flows.
- Exact commands, build hash, limitations and scenarios are in
  docs/test-matrix.md. M1 is partially complete, not a hardware support
  claim. Physical tests, native input, persistence and safe privileged
  service redesign remain pending.

### 2026-11-29 CI and native inventory increment

- User authorized incremental local commits. Initial M0/M1 committed as
  `f733e08`. Prioritize downloadable CI IPKs; no push or release
  publication without authorization.
- Existing ARM64 Alpine webosdev image pinned by digest. Full package
  installation originally failed on legacy Parcel watcher, and Parcel
  incorrectly rewrote the native helper path. Replaced service bundling
  with direct ES5 CommonJS TypeScript and removed obsolete dependencies.
  Entire locked build now succeeds in the image.
- First CMake/CTest native core: bounded procfs inventory parser with
  32/64-bit bitmap fixtures, read-only CLI and host fixture tool. Actual
  TV metadata stream identified LGE RCU false positive; added capability
  filtering and regression fixture. Re-run returned only BT 054c:0268
  gamepad candidate, proving the cache-only UI is insufficient.
- Native inventory modal and same-API mock scenarios for USB-only,
  stale Bluetooth cache and unavailable native helper. Bluetooth/native
  identities are not yet merged. Service exposes health/input/list only;
  removes unsafe recovery code, bounds subprocess arguments/output/time/
  concurrency, no event reads or writes. Actual LS2/Node runtime pending.
- Isolated development app/service IDs; ARM ELF verified with correct
  loader, soft-float EABI5 and compatible glibc symbols. Package verifier
  tests archive, legacy syntax, namespace, native executable and extracted
  service execution using fake LS2 and adjacent helper. CI workflow builds
  downloadable IPK/checksum/provenance after tests. Publication disabled.
- 13/13 contract and 5/5 browser tests, 0 type errors/warnings, CTest on
  macOS/Linux, Linux ASan/UBSan direct fixture execution, pinned-image
  package verified. Mac sanitizer hung; CI uses normal macOS CTest and
  Linux sanitizers. Actual GitHub-hosted run pending local push approval.
- See docs/test-matrix.md for details; M1/M2/M7 acceptance gates remain
  incomplete. No TV installation, elevated service, device writes or
  physical support claim.

### Unified dashboard, input tester and hosted CI

- User authorized non-force pushes to fork origin/alpha for CI verification.
  The first hosted run, 46312237646 at 2a801d9, completed all four jobs
  successfully. Downloaded artifact 15329708982 and checked SHA256SUMS.
- Dashboard reconciles reported addresses across native and Bluetooth
  records, keeps unidentified USB devices distinct, detects conflicting
  native instances, and displays native-only controllers even when the
  Bluetooth cache is empty. No identity is authenticated by a reported MAC.
- Native API v2 adds input/snapshot. Fresh procfs selection, FD identity and
  capability checks, post-read instance recheck, bounded ioctl-only state
  sampling; no event consumption, grabbing, injection or device writes.
  Inventory and sampling require the manager's LS2 sender. Read-only
  inspection of the TV's installed webos-service message.js confirmed
  that sender derives from applicationID or senderServiceName. Actual
  app-to-service permissions are not yet exercised.
- Mock and native tester show button and axis state, change detection and
  errors. Only the selected interface is sampled; polling pauses while
  hidden and stops on close. Brief presses may be missed; not a streaming
  latency measurement or verified physical input.
- Portable CTest suites pass on macOS and Alpine; injected Linux ioctl
  fixture passes with Debian GCC ASan/UBSan. Alpine host lacks linux/input.h,
  so that fixture runs in Linux CI; the ARM SDK has the required header
  and cross compilation fails if evdev is absent.
- Local checks: 19 contract tests, 6 browser tests, no type errors/warnings,
  verified ARM/IPK packaging. Real TV runtime and physical testing pending.

### DS3 protocol and transaction foundation

- Unified dashboard/tester commit 3e402a3 pushed; hosted CI run
  46312614240 succeeded in all four jobs.
- Added pure C DS3 F2/F5 parsing and encoding, activation report encoding,
  explicit prepare/confirm, identity/host revalidation before and after
  backup, one write attempt and read-back verification. Fake I/O tests
  cover no-op, declined confirmation, backup failure, changed identity,
  ignored write, disconnect and unsupported controller.
- macOS CTest 3/3 and Debian GCC ASan/UBSan DS3 fixture passed. The codec
  references BlueZ 5.81 and earlier target evidence; see docs/ds3.md.
  No live write adapter or LS2 pairing endpoint is enabled.

### Persistent logical player profiles

- Four explicit logical player reservations stored in versioned localStorage.
  Disconnected controllers retain their reservations until explicitly released.
  Duplicate slots, ambiguous/session identities and invalid storage are rejected.
  A corrupt document requires an explicit confirmed reset before overwriting.
- Dashboard and profile modal distinguish logical assignments from kernel
  port order and physical LEDs; no hardware action or auto-reconnect.
- Local typecheck, 22 contract tests, 8 browser tests passed. Browser tests
  cover assignment, reload, offline reservations, release and confirmed reset.
  TV SSH timed out; actual webOS storage persistence and hardware tests pending.

### Read-only USB DS3 inspection

- Logical profile commit 0d307f5 passed hosted CI run 46313496900.
- Native API v3 exposes manager-only ds3/inspect for a fresh selected USB
  Sony 054c:0268 candidate. Exact HID parent, Sony driver, unique hidraw
  class link, character device identity and raw HID info must agree.
  The read-only adapter rechecks the instance before and between feature
  reads. No production host write/activation endpoint.
- DS3 inspection UI displays reported identity and stored Bluetooth host,
  explains the distinct controller host address versus TV bond, and
  explicitly disables writes. Mock exercises the same API.
- 24 contract tests, 9 browser tests, macOS CTest 4/4, Debian ASan/UBSan
  DS3 and USB candidate fixtures, ARM cross-build and IPK verification pass.
  An ARM format-truncation warning was fixed using bounded formatting.
  TV SSH unavailable; real USB descriptor/report behavior not yet tested.

### Guided DS3 reconnect observation

- Read-only USB inspection committed as b3b81a2. Native and frontend
  jobs on hosted CI run 46313884756 passed.
- User can observe an existing USB-to-Bluetooth transition using the F2
  reported identity and native inventory without starting discovery or
  changing pairing. A 30-second bounded observation stops on cancellation,
  visibility loss, errors or conflicting identity. No connection or input
  success claimed beyond native candidate presence.
- Mock ds3-reconnect scenario simulates unplug/PS and stale cache.
  25 contract and 10 browser tests pass, typecheck clean and IPK verified.
  No production simulation controls. Real host adapter comparison,
  pairing writes and physical input tests remain pending.

### Offline calibration preview

- User confirmed TV is switched off; do not contact it during offline work.
- Guided reconnect commit 3e26e76 passed hosted CI run 46314148994.
- Tester supports explicit centered-axis preview, capture center, 0-50%
  deadzone, inversion, normalization with separate positive/negative spans
  and clamping. Raw Linux values remain visible. Address-identified
  non-conflicting interfaces can save versioned settings scoped to
  address, transport, model, version and axis; unidentifiable interfaces
  use session-only preview. Changed axis ranges reject saved settings.
- 27 contract tests, 11 browser tests, clean typecheck and verified ARM
  IPK. No virtual devices, global remapping or physical calibration claim.

### Offline DS3 backup storage

- Added fixed-version 26-byte DS3 host backup records with CRC-32 and
  strict decoding; decoding cannot authorize a transaction. POSIX storage
  accepts a private directory FD, exclusive 0600 creation, file/directory
  fsync, no overwrite, no symlink following. Partial/duplicate backup
  remains evidence and blocks subsequent writes pending recovery.
- Native fixtures exercise corruption, truncation, permissions, symlink,
  duplicate writes and durable readback; transaction fixtures add
  disconnect between reads, malformed F5, host change after backup and
  ambiguous write return with successful readback.
- Portable macOS CTest 5/5, Debian sanitizer backup fixture and ARM
  cross-build passed. No production service write or backup endpoint.
  Directory selection and recovery still require target verification.

### Offline adapter host comparison

- DS3 inspection queries Bluetooth2 adapter/getStatus independently from
  F2/F5 reads. Strict status parser validates unique address and powered
  fields, requires a sole powered adapter, and compares stored host
  before guided reconnect and during observation. Unknown, differing,
  ambiguous or unavailable host cannot start the guided flow.
- Contract fixtures cover matching/different host, powered-off adapter,
  missing/duplicate/malformed/multiple adapters. 28 contract tests,
  11 browser journeys and verified ARM IPK pass. Retail TV response
  shape is not yet validated; no TV access while switched off.

### Offline mixed controller families

- Added exact reported VID/PID and bus family classification for DS3,
  DS4, DualSense, selected Xbox USB and Switch Pro IDs. Unknown or
  unsupported IDs retain generic testing; names do not authenticate a
  model. Native inventory and tester explain model-specific limitations.
- Added four-family mixed mock scenario and corrected the DS4 mock ID.
  29 contract tests, 12 browser tests, clean typecheck and ARM IPK
  verification passed. No additional hardware claims.

### Offline standard Bluetooth PIN/passkey entry

- Implemented entered PIN/passkey steps using documented Bluetooth2
  supplyPinCode and supplyPasskey methods. PIN preserves leading zeroes,
  numeric passkeys require six digits, and displayed passkeys are padded.
  Pairing response addresses must match the selected device when supplied.
  Remote-friendly keypad, input validation, no persistent code storage,
  terminal pairing outcome remains distinct from HID connection.
- Mock fixtures cover PIN, passkey and incorrect PIN. 31 contract and
  13 browser tests passed, zero type errors/warnings, verified ARM IPK.
  Physical retail Bluetooth2 behavior and remote keyboard interaction
  still unverified.

### Offline battery and LED capability inspection

- Native API v4 adds read-only input/capabilities for a freshly matched
  selected controller. Fixed sysfs class traversal accepts only direct
  battery/LED entries under its exact kernel input parent; no arbitrary
  paths or device writes. Capacity unavailable is null, not zero;
  ambiguous batteries do not produce a guessed percentage. LEDs are
  readable entries, not a claim about player assignment or controllability.
- Capability screen and mock fixtures expose battery presence, capacity,
  charge and LED count. Unknown metadata stays distinct from unsupported
  hardware. 33 contract and 14 browser tests, macOS CTest 6/6, Linux
  sanitizer capability fixture and ARM IPK checks passed.
- TV is off. Actual sysfs layout, battery accuracy and LED control remain
  hardware validation tasks.

### Offline DS3 activation and recovery simulation

- Added injected activation I/O workflow with explicit confirmation, exact
  Bluetooth instance and identity revalidation, one activation report and
  at most eight post-command state samples. Distinguishes uncertain command,
  no input changes, instance changes, cancellation and observed control
  changes; never retries a write automatically.
- Mock-only activation UI exercises inactive DS3, uncertain command and
  no-input outcomes. Production bundle excludes the simulation component
  via a compile-time guarded dynamic import; package checks enforce this.
- 36 contract and 15 browser tests pass, clean typecheck, ARM IPK verified.
  Live activation and driver recovery remain disabled.

### Offline Bluetooth lifecycle coordination

- Process-local discovery owner and serialized start/stop prevent old
  modal cleanup from cancelling a newer search. Failed owned-stop blocks
  another start until an explicit search successfully retries cleanup.
  Failed starts do not trigger unowned cancellation.
- Pairing subscription stops at its terminal event or absolute 60-second
  deadline. Wizard cancellation also cancels a pending HID subscription;
  modal visibility loss closes the wizard and releases its owned work.
- 41 contract and 15 browser tests passed, including delayed discovery
  race, failed cleanup, unowned stop and cancelled HID connection;
  typecheck and ARM IPK verification passed. Retail service cancellation
  semantics, standby and wake still require hardware testing.

### Offline controller button mapping profiles

- Tester mapping editor provides explicit one-to-one physical button to
  logical action assignments, held-button capture, live state preview,
  release and removal. Conflicting assignments are rejected rather than
  silently stolen. No virtual devices or global input injection.
- Versioned bounded storage scopes profiles to reported controller
  address, transport, VID/PID/version and sorted button capability set.
  Unknown/conflicting identities or ambiguous same-model interfaces are
  session-only; changed button sets invalidate the preview.
- 44 contracts, 16 browser tests, zero type errors/warnings and verified
  ARM IPK. Native application remapping remains a separate integration
  and physical test requirement.

### Offline suspend/resume and pairing ownership

- Process-local pairing owner serializes cancellation across wizard
  instances; stale owners cannot cancel a later pairing of the same
  address. Unstarted reservations issue no cancellation. Failed
  cancellation is surfaced; real adapter state still needs verification.
- Dashboard discards stale Bluetooth and native inventory on visibility
  loss, cancels its polling/subscriptions, and refreshes on visibility
  return. Late callbacks from previous generations are ignored. Modal
  transitions pause dashboard native polling.
- 47 contract and 18 browser tests pass, including cross-wizard cleanup,
  failed cancellation and visibility return; typecheck and ARM IPK
  verification passed. Browser visibility is not a physical standby test.

### Offline native continuous event engine and SDK

- Portable C99 stream commits evdev frames at SYN_REPORT, suppresses
  state after SYN_DROPPED, requires fresh matching capabilities on
  resync, and invalidates on disconnect. Four interleaved streams
  processed 1,000,000 frames in tests.
- Bounded nonblocking Linux client reader verifies fresh procfs,
  exact sysfs event parent, character-device identity and ioctl
  capabilities. Up to 256 records per pump; loss recovery drains
  queued records before resnapshot. No grab, injection or auto-reopen.
- Normalized C mapping API supplies 16 logical actions, 4 centered
  axes and 2 unipolar triggers, deadzone/inversion, explicit range
  validation and availability masks. Another 400,000 mapped frames
  passed. No UI profile export or native game integration yet.
- CMake install/export, standalone monitor and external client smoke
  test; ARMv7 SDK archive added to development CI artifacts. macOS
  CTest 9/9, Linux sanitizer fixtures and external host client passed.
  ARM helper, monitor and installed SDK consumer cross-link verified.
  Only optional monitor may link librt for monotonic timing; helper
  and client smoke remain libc-only. Actual TV stream/LS2 integration
  and real latency still pending. No TV access.

### Offline DS3 backup restoration

- Added native prepare-restore operation for a validated backup, requiring
  exact selected controller and current host equal to recorded target
  or already-restored previous host. Blank/broadcast/self-host targets
  remain non-writable evidence.
- Restore uses normal explicit confirmation, new durable backup,
  revalidation, one report attempt and readback. Simulated complete
  round trip, uncertain-write recovery, changed identity/host, failed
  backup, corrupt record and already-restored no-op tested.
- macOS CTest 10/10, Linux ASan/UBSan restore fixture and ARM SDK
  cross-build pass. No physical restore adapter, UI or TV access.

### Offline portable button profile interchange

- Explicit UI export of the selected identified controller's button
  mapping in a bounded versioned WGP-BUTTONS-1 text format. Export
  includes the reported identity and exact button capability set;
  no automatic filesystem write or kernel remapping.
- C SDK parser and application validate format, identity, model,
  transport, capabilities and unique assignments. Shared TypeScript/C
  fixture verifies exact format interoperability.
- macOS CTest 11/11, Linux ASan/UBSan parser fixture, 48 contract and
  18 browser tests, clean typecheck and ARM IPK/SDK build passed.
  Axis and player-slot export, automatic profile sharing and native
  game integration remain pending. No TV access.

### Offline native multiplayer ownership

- Four-player C SDK manager owns independent reader lifetimes, rotates
  bounded pumps, rejects duplicate devices/interfaces/addresses, keeps
  existing assignment on failed replacement, and invalidates on event
  loss, removal, ambiguous inventory or suspend. Disconnected slots
  require explicit reassignment; no automatic reopen.
- Injected transport tests 40,000 per-player pumps, event reuse,
  failed open, resync, 20,000 deterministic hotplug operations and
  balanced reader opens/closes. External SDK smoke links manager.
- Previous restoration-only CI had a cancelled macOS job, not a
  reported test failure; subsequent profile CI passed all jobs.

### Offline bounded event windows in the manager

- Read-only API v5 input/observe uses the verified C reader for up to
  four 50ms poll waits and 1024 event records. Returns final snapshot,
  frame and button-transition counts and dropped markers. Unresolved
  loss returns an error; resync is not counted as a press/release.
- Tester explicitly switches between snapshots and event windows,
  invalidates late callbacks on mode/visibility/interface changes,
  reports observed transitions even when final state is released.
  Gaps between requests remain; no persistent LS2 stream.
- macOS CTest 13/13, 49 contract/19 browser tests, zero type errors
  and warnings, Linux observation fixture under sanitizers, ARM
  IPK/SDK verification passed. No TV access.

### Offline complete native controller profile interchange

- WGP-PAD-1 adds logical player reservation, explicit six-role
  stick/trigger bindings and compatible centered calibration to
  existing button mapping interchange; WGP-BUTTONS-1 remains supported.
- Native parser validates signed ranges, unique physical/logical
  assignments, identity, exact button set and bound axis ranges.
  Player is a suggestion, not an automatic assignment.
- UI configures axis roles explicitly and exports current mappings
  and saved slot; role choices are session-only until exported.
  No filesystem sharing or automatic native-game installation.
- Shared C/TS fixture, 14 native, 50 contract and 19 browser tests,
  zero type errors/warnings and ARM IPK/SDK checks passed.

### Offline graphical logical controller preview

- Responsive SVG visualization of explicitly mapped logical controls,
  showing pressed/released/unmapped buttons, normalized stick positions
  and analog trigger levels. No inferred family-specific layouts.
- Uses selected axis calibration, range validation and unavailable
  states rather than silently presenting missing axes as measured
  neutral values. Existing raw tester remains available.
- 51 contract and 19 browser tests, zero type errors/warnings and ARM
  IPK/SDK verification passed. Physical television layout and
  controller behavior remain unverified.

### Offline persistent axis role assignments

- Independent bounded versioned axis profiles keyed by the exact
  identity, model, transport, button set and full axis code/range/flat
  signature. Explicit save, reload and removal; changed capabilities
  cannot overwrite an old profile. Corrupt storage fails closed.
- 52 contract tests, focused browser save/reload/removal regression
  and clean typecheck passed. No hardware writes.

### Offline four-player graphical tester

- Independent temporary test positions, initial saved reservations
  when unambiguous, explicit select/release and duplicate prevention.
  Complete native inventory each sweep; exact instance revalidation,
  rotating sequential samples and no automatic replacement.
- Saved button/axis mappings drive the graphical preview; raw buttons
  and axes remain visible even without mappings. Visibility loss clears
  all readings and prevents publication of late callbacks.
- 53 contract tests and focused browser regression passed. The first
  browser fixture incorrectly assumed event1..4; corrected to event9..12.
  No simultaneous LS2 sampling or real TV validation.

### Offline bounded reconnection policy

- Opt-in foreground policy, disabled by default, with 1–3 attempts,
  bounded increasing delays and fresh single powered adapter,
  trusted/paired/unblocked gamepad and HID status checks before and
  after each attempt. A command acknowledgement alone is not success.
- Mock-only policy demo covers recovery, exhaustion, unavailable
  adapter and cancellation. The production package excludes the demo
  and does not enable automatic connection attempts.
- 57 contract and 21 browser tests, clean typecheck and ARM IPK/SDK
  verification passed. Real LS2 status semantics and manual action
  ownership coordination remain gates for production reconnect.

### Offline LED and rumble feedback simulation

- Four synthetic controller fixtures with explicit capability flags,
  isolated player LED assignments and independent two-motor intensity.
  Duplicate player LED assignments are rejected. Pulses expire after
  their bounded duration and cannot be extended without stopping.
- Disconnect, visibility loss and destruction clear feedback state.
  Unsupported controls are unavailable. No hardware commands, real
  feedback capability claims or persistent service are introduced.
- 60 contract, 22 browser and 14 native macOS tests passed; typecheck
  and ARM IPK/SDK verification passed, including mock exclusion.

### Offline remote navigation ownership

- Explicit active dashboard/modal focus scope, aligned directional
  navigation, Tab confinement, opener restoration and mutation-driven
  recovery when controls disappear or become disabled. Native editing
  keys remain available in text fields; repeated Enter cannot activate
  controls repeatedly. Legacy keyCode fallback retained for webOS.
- 61 contract tests and focused browser navigation, PIN, mapping and
  multiplayer checks passed. Actual remote key delivery and Chromium
  53 layout behavior still require target validation.

### Offline native profile import

- Strict bounded ASCII/LF parser for WGP-BUTTONS-1 and WGP-PAD-1
  validates identity, button signature, bound axis ranges, numeric
  limits and duplicate records against the selected current snapshot.
  Shared C fixture round-trips through TypeScript.
- Explicit validate/replace-preview steps, revalidation before apply,
  no automatic persistence or player reservation changes. Button-only
  imports preserve existing axes. User can save each mapping separately.
- 62 contract tests and focused browser import regression passed.

### Offline read-only force-feedback capability inspection

- API v6 adds advertised/not-reported/unknown rumble status and
  optional effect capacity using verified read-only evdev FD and
  EVIOCGBIT/EVIOCGEFFECTS queries. No effect upload or write.
- Independently verified battery/LED data remains available if
  feedback metadata cannot be read; changed instances are rejected.
  Injected Linux ioctl fixture distinguishes missing support,
  advertised support and inaccessible capabilities under sanitizers.
- Full browser regression exposed busy connection menu losing focus;
  fixed by retaining focused aria-disabled controls during work.
  14 native macOS, 62 contract and 24 browser tests pass, clean
  typecheck and ARM IPK/SDK verification. Physical motors untested.

### Offline native performance baseline

- Optional C benchmark, 3 million validated mapped frames per run
  of the executable (three one-million-frame trials), 4 controllers,
  16 buttons and 6 axes. Identical checksum on macOS and Linux.
- Apple M1 Max release: ~3.22 million frames/CPU-second,
  Linux aarch64 container ~2.85 million; peak process RSS 1344/1280
  KiB respectively. See docs/benchmark.md for exact methodology.
- Darwin feature macro required to expose ru_maxrss; corrected
  and both builds passed. No device I/O or TV latency claim.

### Offline DS3 host transaction simulation UI

- Mock-only host pairing and restoration lab models explicit prepare,
  confirmation, backup-before-write, readback and no automatic retry.
  Simulates backup failure, host changes, uncertain unplug and
  readback mismatch. Backups remain in the session, not native files.
- Four new contract tests and browser uncertain-write recovery
  regression pass (66 contracts total). This is a separate TypeScript
  model, not execution of the native C transaction in the browser.
  Production writes remain disabled.

### Offline configuration backup and restoration

- Versioned bounded configuration export contains only the four
  validated settings categories (player reservations, calibration,
  button and axis mappings). Controller addresses are included;
  Bluetooth bonds, USB host backups and unrelated storage excluded.
- Restore validates all categories, previews counts and previous
  recovery copy, requires explicit acknowledgement, rejects changed
  baseline and rolls back attempted keys on synchronous failure.
  Browser multi-key storage is not crash-atomic; failed rollback is
  reported and previous export must be retained. Corrupt current
  configuration blocks replacement rather than silently destroying it.
- 70 contracts and focused browser restore regression passed.

### Offline privacy-scoped diagnostic report

- Explicit read-only export with adapter counts, reported controller
  model IDs, button codes, axis ranges and capability metadata for at
  most four interfaces. Saved settings counts only. No raw device
  names, addresses, paths, input values, pairing secrets or error text.
- Independent unavailable states, serialized requests, cancellation
  and visibility invalidation. Report stays in the app for review;
  no automatic upload. Model IDs still convey device information.
- Full local suite: 14 native macOS, 72 contract, 27 browser tests,
  clean typecheck, ARM IPK/SDK verification and mock exclusion passed.

### Offline capability-checked mapping suggestions

- Recognized reported controller families with a complete standard Linux
  face-button cluster can preview standard button mappings and complete
  stick pairs. Trigger axes and missing/ambiguous codes are not guessed.
- Explicit confirmation replaces only the unsaved button preview;
  existing axis assignments are retained. Empty compatible axis previews
  may receive suggested stick pairs. Physical verification and explicit
  persistence remain required. Generic/legacy layouts are not inferred.
- 73 contracts, focused browser preview/save regression and typecheck pass.

### Offline localization phase 1

- Typed English/Spanish message catalog and explicit persistent
  language selector, English fallback, HTML language metadata.
- Dashboard, controller cards, pairing wizard, player reservations
  and native inventory labels translated. Advanced screens,
  controller-family guidance and raw system errors remain English;
  dashboard explicitly indicates partial translation.
- Language preference is separate from four-category configuration
  backups; interchange records and diagnostics remain language-neutral.
- 74 contracts, four focused browser regressions and typecheck pass.

### Offline polling and focus rendering optimization

- Exact field comparison retains unchanged native inventory and input
  snapshots instead of replacing reactive props. Identity, ordering,
  joystick display metadata, button changes, axis values and capability
  changes remain observable; four-player tester still verifies fresh
  inventory and samples every selected controller.
- Focus observer ignores non-control text, meter and SVG mutations but
  continues recovering when controls disappear or visibility changes.
  Instrumented browser regression: 100 visual-only updates trigger zero
  full focus scans, removal of focused control triggers recovery.
- Full local validation: 14 native macOS, 75 contracts, 30 browser,
  clean typecheck and ARM IPK/SDK verification. No target startup,
  rendering or polling timing claims; hardware access remains deferred.

### Development package CI availability

- Previous runs 46421242549, 46421688850 and 46422106857 passed
  Linux native and frontend checks but had cancelled macOS jobs,
  causing the development package job to be skipped.
- Separate Linux and macOS native jobs retain all test steps.
  Linux and frontend success gate the Linux/ARM development package;
  macOS remains an independent workflow check, with no continue-on-error.
  A produced package is not proof of macOS success or release readiness.

### Offline native game integration example

- Installed SDK C example gamepad-four-player accepts explicit
  event/profile pairs for up to four players. Read-only game loop
  validates identity and capabilities, reconciles inventory, consumes
  normalized state and resets action edges on loss/disconnect.
- Portable self-test verifies isolated movement and action edges across
  4000 player steps, including loss recovery. 15 native CTests and
  external installed SDK self-test pass on macOS; ARM EABI/glibc checks
  pass for both in-tree and installed-SDK builds. No physical input.
- Hosted run 46425298346 confirms Linux/frontend/package success
  independently of queued macOS job after dependency split.

### Extended native multiplayer endurance

- Independent reference model checks all four slot statuses, borrowed
  descriptors, pressed state and cleared invalid snapshots after
  each of 250,000 additional deterministic mixed operations.
- Includes loss/resync, disconnect, duplicate inventory and cloned
  reported identity, failed replacement, suspend, release and explicit
  reassignment. Reader open/close accounting checked after every step.
- 270,000 total mixed operations plus 40,000 per-player steady pumps.
  macOS and Linux ASan/UBSan fixture pass; synthetic only.

### Offline localization phase 2

- Extended English/Spanish display catalog to native input, calibration,
  mapping editor, graphical and multiplayer testers, controller-family
  guidance, DS3 inspection, capabilities, configuration backup and
  diagnostics. Stable action/axis identifiers and native interchange
  formats remain unchanged. Raw technical errors and mock labs may
  still use English.
- Spanish browser regression verifies native profile export and
  read-only capability guidance, plus configuration export. Full local
  validation: 15 native, 75 contract and 31 browser tests, zero type
  errors/warnings, ARM SDK and production IPK verification.

### Retail TV native helper validation

- User-authorized temporary execution of checksum-verified CI ARM helper
  succeeded on the actual LG TV over strictly verified root SSH.
- XInput USB xpad inventory correctly excludes unrelated TV interfaces;
  neutral snapshot reports 11 keys and eight axes. Feedback query reports
  rumble advertised and 16 slots; battery/LED metadata absent.
- Retail Node 0.12.2 subprocess timing: 20/20 snapshots (median 41.5 ms)
  and 10/10 idle observations (median 244.5 ms). Peak native RSS below 3 MiB
  in the measured single runs. Initial BusyBox timeout wrapper syntax
  corrected; all three temporary directories confirmed removed.
- Actual button/axis transitions, normalized mapping verification, real
  continuous input timing, LS2 permissions and installed app/service
  execution remain pending. D-pad uses hat axes; current button-only
  mapping must not be presented as complete XInput support.
- See docs/compatibility.md and docs/test-matrix.md. No IPK installation,
  driver changes, pairing writes, effects or privileged persistence.

### XInput physical input investigation

- User-confirmed button presses during 95-second native capture yielded
  zero frames, transitions or changed values (387 successful windows,
  389 state samples). Independent raw evdev/joystick capture returned
  zero evdev records and 19 joystick initialization records only;
  the user confirmed actuation in both captures. The USB interface is
  authorized, configured, active and bound to xpad; no available usbmon
  interface was found. The upstream cause remains unknown.
- Investigate the controller/USB/driver path with a known-working pad
  before assuming a native reader or mapping defect. All temporary
  helper files removed; no package or driver changes.

### Sony DS3 physical input milestone

- Same USB port, 054c:0268 version 0111, sony HID driver: native and
  independent raw event capture confirm physical button and stick input.
  1124 native observation windows, 4434 changed frames, 97 button
  transitions, zero reported errors/drops; 14 of 16 legacy button codes
  observed pressed and all four stick axes reached 0..255.
- Battery 100% charging and four LED entries detected on real hardware;
  force feedback not reported. No writes or package install. Temporary
  helper removed and independently verified absent.
- Next: verify legacy DS3 button associations (288..303), right stick
  ABS_Z/ABS_RZ, pressure/sensor roles and excluded joystick records;
  add guarded mapping suggestions and tests, then obtain approval for
  installed service/UI validation. See docs/compatibility.md.

### Optional macOS hardware diagnostics

- Opt-in C target gamepad-mac-diagnostic: exact USB HID selection,
  bounded IOKit report/element observation, optional SDL joystick comparison.
  No production dependency, no explicit feedback/feature writes.
- DS3 clone 054c:0268 revision 0100: 24 HID elements, 49-byte input
  reports, SDL 19 buttons/four axes. IOKit-only capture received 1094
  reports before removal, no confirmed physical actuation. Repeated USB
  enumeration preceded tool launch; cause unresolved. See compatibility.md.
- macOS native suite 15/15 passed, CLI invalid arguments checked.
  Next test stable cable/port or known-working controller, then collect
  deliberate control associations and replayable fixtures.

### Second macOS clone validation

- PS3-compatible clone reporting Sony / PS3 Controller and the same
  054c:0268 revision 0100 completed 90 seconds of IOKit capture with
  14954 valid reports, 17 button usages changed, four full-range stick
  axes and changes in 12 pressure-associated report bytes. No removals
  or API errors; motion support and individual pressure roles unverified.
- Optional SDL comparison completed 45 seconds with 7481 HID reports,
  19 advertised SDL buttons and four axes, but neutral inputs only.
  Guarded oversized HID element integer conversion. See compatibility.md.
- Next compare original DS3 and validate the stable clone on webOS;
  build explicit mapping evidence and replay fixtures rather than
  assuming identical VID/PID means identical controller behavior.

### Original DS3 on macOS

- Passive IOKit/SDL capture completed 90 seconds with no HID input
  reports or SDL changes, despite stable enumeration and mapping.
- Linux's Sony driver documents a feature F2 GET_REPORT to activate
  USB input. Added explicit DS3-only F2 probe (no F5 or SET_REPORT,
  no identity bytes printed, no retries). Await authorization for
  the live operating-mode change; physical motion/pressure tests pending.
- Authorized F2/F5 reads succeeded (18/9 bytes). Earlier zero-report
  captures lacked confirmed physical actuation. Repeat passive capture
  on the same connection succeeded: 874 reports, 11 changed button
  usages, varying sticks and pressure/motion-associated fields.
- No further writes needed. Validate fresh-connection passive baseline
  with user actuation before inferring initialization requirements.
- Fresh-connection baseline completed: user-confirmed button presses
  during 120-second passive capture produced zero reports. Single F2
  GET_REPORT on same instance returned 18 bytes; subsequent 120-second
  capture delivered 3129 reports, nine changed button usages, four varying
  stick axes and pressure/motion-associated fields. No F5/F4/output after
  reconnect. F2 alone sufficient for tested session; exact startup latency,
  full control coverage and repeatability still open. Keep activation
  diagnostics explicit, avoid unnecessary writes, and do not extrapolate
  macOS USB behavior to webOS Bluetooth.

### DS3 hardware-derived layout support

- Linux v4.4 source plus observed retail USB capability signature now
  enables a guarded legacy DS3 suggestion for 16 buttons and four stick
  axes; no inferred trigger, pressure or motion roles. Explicit preview
  confirmation required. No Bluetooth legacy template without evidence.
- USB session-only controller mapping now supports axis previews/edits,
  while persistent save/import/export remains identity- and signature-
  gated. Mock retail-shape browser and contract regressions added.
- Portable C report-ID-1 USB decoder validates 49-byte length and
  extracts 17 button bits, sticks, pressure and opaque motion bytes;
  synthetic tests and Mac aggregate masks/first-report timing added.
- USB inspection now warns F2 read may change live input mode; passive
  input tester clarifies no changes is not proof of inactivity. No
  production auto-activation, driver or pairing/feedback writes.
- Validation: 16 macOS native, 17 Linux ARM64 ASan/UBSan, 76 contract
  and 32 browser tests passed; type checks and production builds passed.
  Pinned ARM webOS SDK and examples passed all six ELF checks. macOS
  ASan stalled before main; Linux sanitizer run succeeded instead.
  Next: verify the suggested layout on the TV, compare the stable clone
  and original controller with the updated decoder, then validate the
  installed service/UI with explicit hardware authorization.

Record progress here after each milestone, including failures and their causes, and keep the new chat handoff synchronized when the baseline changes.

### XInput-compatible clone input recovered

- Same physical clone presents DS3 HID to macOS and XInput to TV even
  with same cable. Authorized one-shot vendor IN query succeeds on TV;
  latest coordinated passive capture after query: 1279 records, 545
  frames, 152 key events, 582 axis events, zero drops. No driver change.
- All temporary probes removed and independently verified absent.
  Prior negative captures and USB reconnect/power-off events documented.
  Next fresh active baseline, repeat guarded query, explicit XInput
  trigger/hat mapping verification; optional initialization only for
  verified signature, never automatically for VID/PID alone.
- Implemented portable exact-descriptor fingerprint and one-shot
  transaction; opt-in Linux diagnostic uses owned event/USB FDs and
  fixed request. Not installed or included in IPK. Mock-only UI tests
  baseline/confirmation, already-active skip, cancellation and no retry.
  Production service remains read-only. Next validate fresh connection
  baseline and new diagnostic on TV with coordinated user input.
- Matched TV validation completed: fresh device 7, baseline 0 records
  in 95s; opt-in guarded diagnostic fingerprint matched and one query
  succeeded; same-instance 95s post-query capture 543 records, 261
  frames, 134 key, 148 ABS, zero drops. Ten pressed button codes and
  eight varying axes across positive captures. All temp copies removed.
  Next design and test a production LS2 operation with explicit consent,
  exact native fingerprint and per-instance attempt ownership; verify
  service permissions before exposing or deploying it. No broad auto-init.
- Production API v7 and Recover USB input screen implemented. Shared
  Linux adapter checks full native identity and USB/event FDs, binds a
  boot/USB/sysfs instance token, and atomically reserves a private
  volatile /dev/shm marker before a transfer. Service requires authorized
  manager sender, explicit confirmation, recent quiet observation, and
  consumes consent. No generic USB API or auto-activation. Linux 21/21,
  macOS 17/17, contracts 84/84, browser 33/33; local IPK smoke and six
  ARM ELF checks passed. Actual installed service identity/permissions,
  UI runtime and recovery validation remain pending approval; root-level
  USB node mode0600 confirmed without changing permissions.

### First installed production candidate

- Authorized CI IPK acbad88 installed via native dev/install API after
  legacy Mac ares-cli incompatibility; matching transferred and installed
  hashes verified. Original app/service removed by request, independently
  verified absent. New app running, API v7 health OK, unrelated caller
  denied input/list. Temporary IPK removed.
- Actual service UID 5904/GID 5000, groups 44/777, no effective caps;
  selected evdev 0660 root:505 and usbfs 0600 root:root. Current DAC does
  not permit input or USB access. UI/app-sender verification pending.
  Design narrow permission solution; no chmod, root service, privileged
  helper or persistent policy changes without separate approval.

- Installed UI inventory works by user report; controls do not. Service
  jail exposes procfs but not event/usbfs nodes or required sysfs; its
  /dev/shm is nonsticky and separate. Outside-jail credential-drop
  test confirms EACCES on both device nodes. Need restricted privileged
  access architecture, not blanket chmod or broad jail exposure. No
  hardware or permission mutations performed.

### Privileged native input broker (approved)

- [x] Extract the native inventory/selected-operation dispatcher into reusable C code.
- [x] Build an opt-in Linux Unix-domain broker/client with bounded framing, exact peer credentials, jail identity checks, timeouts and strict operation allowlist. Default pilot is read-only.
- [x] Exercise malformed frames, unauthorized peers, disconnects, timeouts and input selection with local tests and ARM cross-builds.
- [ ] Run a temporary, time-limited root broker on the primary TV and verify connectivity from the service jail without changing permissions or mounting device nodes. Clean up after the pilot.
- [x] Integrate the client into LS2 and implement explicit XInput recovery with broker-owned consent and volatile attempt ledger; local tests only.
- [ ] Verify actual Magic Remote behavior and controller input (deferred).
- [ ] Review installation lifecycle and narrowly scoped startup separately; no persistent root startup, broad mounts, chmod, arbitrary privileged shell/USB operations or driver modifications as part of the pilot.

- Broker pilot implementation: shared inventory dispatcher, bounded framed
  Unix socket, peer UID/GID and pinned jail root check, passive allowlist,
  deadline and short lifetime. Local container accepted legitimate jailed
  credentials and rejected mismatches/outside-jail clients. Native macOS
  18/18 and Linux ASan/UBSan 22/22; ARM EABI5/glibc gate passed. No broker
  deployed because TV SSH stopped responding before transfer. Next run
  temporary passive pilot on TV, then connect LS2; privileged startup and
  broker-owned XInput consent/ledger are later gates.

- Offline LS2 integration: separate 13 KiB client-only ARM binary packaged
  in the IPK; passive selected operations use the broker, and only explicit
  missing-listener status falls back to unprivileged local access. USB
  operations are not forwarded. Actual client in disposable Linux chroot
  passed authentication and stale/forbidden selection tests; socket wire
  regression covers spoofed non-root listener, timeout and malformed frames.
  Linux 23/23, contracts 87/87, browser 33/33, eight ARM ELF gates and IPK
  smoke passed. CI artifact now includes separate checksum-covered broker;
  no automatic installation/startup. TV remains unavailable by user report.
  Next: temporary passive pilot and actual LS2 calls, then broker-owned
  XInput consent/ledger and separately authorized privileged lifecycle.

- Offline recovery integration: explicit `--serve-recovery` mode only,
  typed native inspection/observation before activation, monotonic 60s/5s
  consent ages, unchanged capability/value check, reject loss and held
  controls, consume consent before I/O, independently reserve native
  attempt. LS2 never falls back for XInput. Root ledger canonical `/tmp`
  only if root-owned sticky tmpfs; legacy root ledger blocks migration.
  Tests use injected USB adapter, not physical hardware. Keep TV off per
  user request; next offline priorities are broker readiness/status,
  lifecycle/recovery design, multi-controller workloads and performance.

- [x] Offline broker readiness: protocol v2 / LS2 API v8, authenticated
  status and diagnostic UI/export, explicit absent/error distinction.
- [x] Offline lifecycle and concurrency regression: duplicate start,
  shutdown, restart, expiry and 225 requests across 2/3/4 concurrent
  clients; CI container gate. No physical events or persistent startup.
- [x] Native CPU scaling benchmark for 2/3/4 simulated streams, stable
  ~3.16–3.18 million frames/s on ARM64 Mac, 1344 KiB process peak RSS.
- [ ] Continue offline actual multi-controller event-window design,
  bounded scheduling and DualShock capability/feedback integration;
  defer TV execution and persistent privileged lifecycle until approved.

- [x] Offline simultaneous 500 ms capture windows: portable native capture
  accumulator, shared polling for up to four selected gamepads, independent
  counters and loss/disconnect handling. Broker/LS2 API v9 and optional
  four-player UI mode. No fallback to sequential snapshots in capture mode.
  1.8 million synthetic frames in 2/3/4-player tests; 21 macOS, 26 Linux
  ASan/UBSan, 93 contracts, 36 browser tests and eight ARM checks passed.
  Still no physical input verification or uninterrupted capture across IPC
  windows; persistent reader scheduling remains an offline priority.

- [x] Offline native feedback safety foundation: independently gated rumble
  and four verified player LEDs, explicit consent, bounded two-motor pulse,
  deadline and one-shot cleanup, conditional original LED restoration and
  latched identity loss. Tested with four independent injected adapters.
  No physical feedback adapter or write IPC exposed. Next implement scoped
  kernel effect/LED ownership adapter in an offline fixture lab; physical
  validation and production enablement remain deferred.

- [x] Offline persistent capture sessions: broker-owned reader lifetime,
  opaque token, renewable 5-second lease, periodic pump/reconciliation,
  explicit start/read/stop LS2 API v10 and tester controls. No intentional
  gaps between requests. Native simulated sessions verify reader ownership,
  accumulated counts, expiry, token rejection and cleanup; actual evdev
  timing and on-TV CPU use still require validation. Broker remains a
  bounded temporary pilot. Next priorities: kernel-owned feedback adapter,
  LED ownership mapping and persistent capture scheduler performance.

- [x] Offline Linux force-feedback adapter: actual FF_RUMBLE ABI, new
  kernel-assigned effect IDs, bounded replay duration, owned stop/erase,
  pinned input identity and fail-closed ambiguous output handling.
- [x] Offline DS3 LED mapping and experimental sysfs adapter: exact four
  legacy Sony LED channels, private brightness FDs, per-channel ownership,
  conditional original brightness restoration. Read-only playerLedMask
  available in capabilities UI; no write IPC. Hardware writes explicitly
  compile-gated OFF in normal IPK/SDK. DS4/DS5 RGB mapping and physical
  brightness/blink semantics are not established. Next design broker-owned
  feedback session lifecycle, explicit consent/expiry and IPC contracts
  with simulated adapters before any physical deployment.

- [x] Offline native feedback simulation lifecycle: dedicated exclusive
  broker mode, four independent fixture sessions, token/lease, consent,
  LED conflict checks, pulse expiry, disconnect and cleanup. LS2 API v11
  and diagnostic controls; real chroot socket integration and browser
  fixture tested. No hardware selection or physical write IPC. Next:
  generic broker-owned physical adapter lifecycle with injected fault
  tests, DS4/DS5 capability discovery, and capture scheduler performance.

- [x] Offline shared feedback group: up to four selected gamepads / eight
  separately owned rumble and LED resources, transactional acquisition,
  post-open revalidation, duplicate HID-parent rejection, independent
  failure retirement, uncertain LED reservation and cleanup reporting.
  The actual broker simulation lab now uses this group. Private Linux
  provider composes the existing gated adapters, with no physical broker
  IPC route. Fault injection covers all 16 partial-open scenarios plus
  expiry, stop/write failure and stale identity. Next: read-only DS4 RGB
  discovery, physical pilot contract/diagnostic planning and scheduler
  profiling. TV deployment remains postponed.

- [x] Offline legacy DS4 lightbar discovery: strict read-only RGB/global
  metadata for matching Sony HID parents and channel ranges; LS2 validation
  and capability screen. DS3 mapping retained; DS5 is not inferred from
  DS4 naming. No RGB writes or physical tests. Next: offline physical
  pilot contract/fault validation and battery/reconnection architecture.

- [x] Offline physical-feedback pilot contract: private one-device,
  one-action native prepare/arm/fire/status/cancel state machine; read-only
  exact-instance inspection, distinct one-shot challenge and session
  token, nonrenewable bounded lease, fixed 25%/500ms rumble or one DS3
  player LED, fresh handle/clock checks, conditional cleanup and quarantine.
  Fault-injected tests; current broker protocol rejects physical command
  names and LS2 manifest stays unchanged. Documented future dispatcher
  and authorized TV validation in docs/physical-feedback-pilot.md.
  Remaining: actual authenticated dispatcher/consent UI integration under
  a separate experimental gate, physical validation and battery/reconnect
  work. No TV access or hardware output.

- [x] Offline one-shot pilot rehearsal: native broker memory-only provider
  uses the actual feedback_pilot contract; API v12 feedback/pilot-simulation
  validates action fields, phase, tokens and synthetic response. Diagnostic
  UI separates inspection, authorization, final confirmation and cleanup.
  Group lab and pilot mutually exclusive; no physical selector or route.
  Browser/contract and real authenticated socket coverage, packaged LS2
  smoke. Next: battery/reconnection work and capture profiling; physical
  pilot integration and deployment remain explicitly deferred.

- [x] Foreground battery monitoring: exact inventory checks before/after
  capability reads, 15s refresh, 30s display expiry, low/critical labels,
  pause/visibility lifecycle and removal of stale values. Native absent
  battery pack guard preserves legacy drivers without present metadata.
- [x] Explicit foreground Bluetooth reconnect recovery: one observed
  disconnection, max three retries, original adapter/class/transport and
  fresh trusted paired identity/status checks, cancelable subscriptions.
  No background, automatic pairing or persistent enablement; real TV
  behavior pending. See docs/battery-reconnect.md.
  Next: offline capture scheduler and memory profiling, DualSense
  read-only capability discovery, then actual authorized TV validation.

- [x] Offline native broker readiness scheduler and reproducible C
  benchmark: control + up to four input FDs, selective round robin,
  periodic 250ms identity sweep, separate 10ms lost-reader resync.
  Linux ARM64 synthetic 4x125Hz runs processed all 2000 frames;
  idle CPU and latency improved; staggered CPU tradeoff remains.
  3ms batching retained only as benchmark alternative. Pipe test
  covers loss, HUP and lease; CI count smoke for 2/3/4 players.
  See docs/capture-performance.md. Next: profile real ARMv7/sysfs
  costs when TV authorized; meanwhile offline DualSense capabilities
  and capture/UI transport performance. No TV access.

- [x] Compact persistent capture transport negotiated at session start,
  strict tuple validation and legacy fallback only by advertised encoding;
  full snapshots preserved. Four-player fixture 4113 -> 1737 bytes/read.
  Adaptive diagnostic polling 200/400/800ms, stable state references and
  monotonic counters; no physical write route or TV access. Next: DualSense
  read-only capability metadata and additional offline regression work.

- [x] Modern DualSense read-only capability metadata: exact hid-playstation
  gamepad inputN LED ownership, RGB index/intensity/global brightness and
  independent five-bit white LED pattern; LS2/UI validation and native
  malformed/alias fixtures. Legacy DS3/DS4 unchanged. Driver availability
  and physical behavior on old webOS remain unverified. Next: improve
  controller layout suggestions and native mapping coverage for hats and
  triggers; maintain compatibility and explicit previews.

- [x] Digital HAT D-pad mapping: explicit horizontal/vertical roles,
  diagonal/inverted values, conflict checks against physical buttons,
  strict WGP-PAD-2 C/TS import/export, legacy formats retained.
  Modern PlayStation trigger preview requires the version convention
  and exact complete capability shape; never infer triggers on older
  or ambiguous layouts. Shared fixture, native, contracts and browser
  save/reload coverage. Rebuild consumers of gp_mapping with updated SDK.

- [x] Native action tracker: allocation-free per-player accumulated logical
  press/release counts between game ticks, explicit baseline and loss
  invalidation, availability changes and saturation. Updated four-player
  SDK example consumes frame callbacks instead of only final snapshots.
  Tests cover brief complete pulses, isolation, lost input and overflow.

- [x] Optional modern PlayStation firmware/hardware metadata: read only
  exact driver-owned cached attributes, strict 32-bit hexadecimal values,
  independent availability, model-scoped LS2 validation and bilingual
  capability UI. No update, feature report or write operations. Host tests
  cover malformed/aliased metadata; real TV support remains unverified.

- [x] Read-only auxiliary input metadata: modern PlayStation motion sensors
  and separate touchpad identified by exact HID ownership, identity,
  properties and ABS bitmaps; legacy DS4 integrated MT capability.
  Positive-only LS2/UI metadata and anonymized report. No auxiliary event
  access, sensor values or TV access. Next: capture transport and stress.

- [x] LS2 in-flight inventory sharing (max eight callers, no cache or
  recovery coalescing), canonical native inventory/snapshot/observation
  response validation and redaction. Tests cover saturation, cancellation,
  stale callback rejection, malformed fields and unrelated busy requests.

- [x] Native exact-selection hardening: unique inventory row and no
  event/sysfs alias, pinned sysfs and device-node inode/rdev checks in
  readers and direct snapshots. Synthetic Linux identity benchmark
  about half CPU cost; 41 Linux sanitizer tests. Real TV validation pending.

- [x] Persistent session endurance: 1500 real-pipe synthetic sessions,
  235175 frames, 17345 injected losses, 3506 disconnects, 4587 readers
  all closed; checked per-slot independent state and lease model.
  LS2 monotonic counter/schema/history validation; failed reads cannot
  renew a quarantined token, cleanup still allowed. Next portable
  motion and multitouch input decoding; no TV access.

- [x] Portable native motion/MT event streams: signed driver values,
  explicit axes and resolution, two independent contacts and click,
  committed frames, loss/rebaseline and invalid range/slot/ID checks.
  200000 synthetic touch frames; SDK consumer smoke. Next scoped Linux
  read-only auxiliary snapshot adapter and injected ioctl tests.

- [x] Scoped Linux auxiliary SDK snapshots: uniquely owned separate event
  child, canonical links and pinned instance; exact ioctl identity and
  property/capability guards. Motion axis metadata and bounded double MT
  snapshot. Tests inject read-only ioctls; no TV/IPC access. Next bounded
  streaming reader using the portable auxiliary decoders.

- [x] Persistent read-only auxiliary SDK reader: scoped nonblocking
  descriptor, bounded event pump, committed callbacks, drain-before-resync,
  pinned primary/child identity and periodic complete rediscovery.
  Injected partial-frame/loss/schema/failure tests. Legacy ARM header
  compatibility fixed and cross-package verification required for each build.

- [x] Explicit broker-only motion and touch diagnostics (API 13):
  bounded read-only windows, strict shared response parser, no local
  fallback, raw axis and two-contact visualization, mock browser
  coverage, inactive contact and tracking-ID redaction.
  No sensor recording, automatic sampling or hardware writes.

- [x] Opt-in standalone native auxiliary monitor for motion, touch or
  both verified interfaces, rotating bounded pumps, explicit duration,
  loss/resync output and close-all failure behavior. Installed SDK
  consumer and ARM ELF checks include the example.

- [x] Portable auxiliary mapping: motion axes normalized to signed
  +/-32767 using nominal driver range midpoint; active touch coordinates
  normalized to 0..65535 without changing origin or orientation.
  Explicit availability/active masks, inactive coordinates cleared,
  invalid-state rejection, full int32 endpoints and integer-only math.
  Installed SDK consumer covers the API; no physical calibration or I/O.

- [x] Offline verification consolidation: explicit Linux production
  feedback-gate CI test with experimental feedback OFF and a plausible
  fixture selection; native example tests and installed auxiliary monitor
  help check on both CI platforms. Updated test matrix distinguishes
  offline evidence from pending target acceptance.

- [x] Observation window integrity: gamepad and auxiliary aggregators
  reject changed capabilities, invalid callback ordering and overflowing
  window counts; malformed data cannot be recovered by a later loss/resync.
  Button transition counts commit only after full schema validation.
  macOS 41/41 and Linux ARM64 ASan/UBSan 49/49 tests passed; the optional
  macOS sanitizer run timed out during unrelated test startup and was stopped.
  Rebuild native SDK consumers against the updated observation structs.

- [x] Optional four-player auxiliary SDK ownership: up to eight motion
  and touch readers, explicit channel enable, primary identity recheck
  around open, rotating selective pumps, isolated sensor failures and
  complete cleanup on primary removal/replacement/suspend. An explicit
  constructor keeps the ordinary primary-only SDK dependency profile.
  80000 synthetic callbacks and injected stale-primary/partial-open
  tests; installed SDK and ARM ELF verification. No broker or TV changes.

- [x] Combined native readiness helper and opt-in multiplayer monitor:
  poll up to twelve owned descriptors; separate primary/auxiliary masks,
  error/hangup dispatch, loss-only retry mask and primary-first cleanup.
  Real nonblocking pipe fixture covers all channels and HUP/loss races.
  Monitor uses bounded monotonic duration, 250ms inventory sweep and
  10ms loss-only retry; counts only, no sensor recording or auto-reopen.
  Installed example and ARM checks integrated into packaging and CI.

- [x] Portable auxiliary game-tick trackers: preserve brief touch and
  click edges, per-slot replacement, latest motion and normalized
  extrema, with independent consumers, loss/schema discontinuities and
  saturating counters. No device I/O or physical calibration.

- [x] Opt-in twelve-channel scheduling benchmark: deterministic private
  pipes, idle/active/mixed workloads, per-channel sequence and frame counts,
  touch/click edges and motion samples verified. macOS and Linux ARM64
  measurements show lower idle work/dispatch latency but increased CPU
  under staggered loads; no TV performance claims or timing thresholds.

- [x] Pin validated primary and auxiliary opening schemas in the
  multiplayer owner. Reject malformed initial snapshots, invalid
  callback order and capability changes even after a drop/rebaseline.
  Faulty channels disconnect without forwarding the invalid frame or
  later callbacks from that pump; other players/channels stay usable.
  Regression coverage includes oversized primary counts in persistent
  capture and invalid auxiliary schemas. Mac 46/46 and Linux ARM64
  ASan/UBSan 54/54 pass.

- [x] Share persistent capture history validation between service and
  app: exact slot set, actual button-count bounds, edge parity, terminal
  counter immutability and per-counter saturation handling. Retain the
  validation schema across loss without exposing stale input state.
  123 contract tests, Svelte check, both builds and browser capture tests pass.

- [x] Logical player profile swapping and stale-editor protection: swap
  occupied reservations in one validated local document write, reject
  conflicting storage updates, explicit reload, and refuse a reset of
  newly valid data. English/Spanish UI, contract and browser coverage;
  124 contract tests and three profile browser tests passed.

- [x] High-level native game tick input owner: one explicit selected
  mapping per slot (exported identity-scoped profile or session-only
  mapping), action/motion/touch consumers, independent readiness/loss,
  primary-first cleanup, explicit replacement and suspend. SDK example
  and installed consumer integration, 240000 synthetic callbacks and
  generic-addressless mapping coverage. No automatic remapping or writes.

- [x] Portable native mapping suggestions mirror the app's guarded Linux
  standard/legacy DS3 USB templates. Shared WGP-PAD-2 modern fixture,
  exact trigger signature, complete stick pairs, direct-button/HAT
  exclusion and generic/ambiguous rejection. Explicit game input opt-in
  evaluates the pinned opening schema; example supports `--suggest`.
  Physical mappings remain unverified until real controller testing.

- [x] Anonymous native session mapping interchange: export/import
  WGP-SESSION-1 for explicitly selected generic or addressless pads,
  complete model/button/axis schema including unbound axes, no address
  or player reservation. C/TS shared fixture, bounded strict parsers,
  pinned opening validation in game-input owner and four-player CLI.
  EN/ES UI; no new persistent associations or hardware writes.

- [x] Per-position temporary mappings in the four-player tester:
  explicit suggestion/import, schema and selection match, isolated
  preview only; loss, changed inventory and suspension invalidate the
  override without silently falling back to stored assignments.
  Contract and browser tests include addressless USB export/import,
  slot isolation and visibility invalidation.

- [x] Foreground battery overview: up to four independent read-only
  samples, saved-slot priority, sequential operations, final inventory
  verification, low/critical indicators, expiry and explicit pause.
  No background polling beyond the visible modal; EN/ES and contract/
  browser tests for removal, ambiguity, limits and hidden state.

- [x] Guided button mapping wizard: quiet baseline, one new physical
  button at a time, explicit confirm/skip, separate replacement of preview,
  schema/selection/loss invalidation and cancellation. EN/ES; contract
  and mock browser coverage. No automatic application or persistence.

- [x] Per-button capture diagnostics: bounded saturating physical press
  and release counters, retained opening schema and loss-safe rebaseline,
  optional backwards-compatible tuple extension validated at both IPC
  consumers, exact per-button direction/delta and total checks. 49/49
  macOS, 131 contracts, 46/46 mock browser tests, Svelte clean.

- [x] Optional portable game clock: exact rational monotonic deadlines at
  1..1000 Hz, bounded one-step consumption, explicit skipped-tick count,
  overflow and rollback rejection. The four-player SDK example polls
  readiness between absolute 60 Hz ticks, checks inventory periodically
  and retries lost channels; no relative sleep drift or catch-up burst.
  50/50 macOS native tests pass; TV timing remains unmeasured.

- [x] Centered-axis rest measurement in snapshot tester: 12 fresh samples,
  median center, observed normalized noise plus 2 percentage points,
  reject unstable or endpoint-adjacent samples and full schema changes.
  Explicit preview confirmation, cancellation and separate persistence.
  132 contracts and focused browser test passed; no physical calibration.

- [x] Diagnostic report revalidates exact selected interface against final
  inventory, skips initial aliases/duplicates, discards changed/unavailable
  observations, and includes only allowlisted LED support and cached
  PlayStation version metadata. No names, addresses, paths or live values.

- [x] Development artifacts are built in a private staging directory,
  verified against the pinned source commit and exact three-file digest
  manifest, then published under build/ci/<commit>. Existing verified
  artifacts are reused; incomplete pre-existing directories are not
  overwritten. Per-commit build lock and cleanup prevent partial reuse.

### 2026-12-01 physical Bluetooth recovery follow-up

- Reproduced the cold-boot DS3 Bluetooth Sony probe EIO; the explicitly
  authorized Bluetooth-only hid-generic dynamic ID and one F4 activation
  restored native input registration and user-confirmed RetroArch control.
  USB physical actuation remains unresolved. See docs/compatibility.md.
- Prioritize a guarded, explicit DS3 recovery workflow using the existing
  injected activation contracts. Detect the unbound HID instance before
  relying on evdev inventory; distinguish transport, binding, activation
  and verified physical input. The runtime dynamic ID affects matching
  Bluetooth devices until reboot; expose that scope, never silently
  generalize it, and keep production writes disabled until the real
  privileged service boundary is validated. Preserve Magic Remote.
- Add a distinct capability-checked Bluetooth legacy mapping template
  for the observed 16-button/28-axis schema only after confirming control
  associations; do not assume the USB 27-axis signature applies.

### Private DS3 Bluetooth recovery core (2026-12-01)

- Added bounded read-only MTK UHID scan before evdev registration, strict
  physical/reversed-unique address correlation, stable sysfs instance pin,
  explicit model-scope consent and single-attempt injected recovery stages.
- Added independent native 500 ms button-press proof based on loss-aware
  capture counters, exact parent and input matching, and fresh inventory.
  No arbitrary commands, HID output, LS2 or broker write exposure.
- macOS 51/51; Linux ARM64 ASan/UBSan 60/60, including synthetic sysfs
  directory/driver fixtures and recovery failure paths. No TV access.
- Next: a manager-only read-only broker diagnostic, strict service parser,
  actual jail/scanner acceptance, then an explicitly authorized privileged
  bind/activation adapter with a per-instance attempt ledger. See docs/ds3.md.

### Passive manager Bluetooth DS3 diagnosis (API 14)

- Broker-only `ds3/recovery-status` exposes bounded read-only HID binding
  metadata before evdev registration, without mutation or caller arguments.
  Shared strict parser, exact service sender, no local fallback, foreground
  Native input inventory screen (EN/ES), unbound fixture and unavailable
  broker coverage. Production binding and activation commands still absent.
- Full native macOS 51/51, Linux ARM64 ASan/UBSan 60/60, 137 contracts and
  48 mock browser journeys; zero Svelte errors/warnings. Next physical
  acceptance: verify new broker and manager from the actual service jail
  while preserving the currently working Bluetooth DS3. Then design the
  live privileged one-shot adapter and recovery attempt ledger.

### Retail passive broker acceptance (2026-12-01)

- [x] Corrected the broker's incompatible root-owned jail assumption for
  passive mode only. Root-controlled non-writable ancestors, exact
  service owner/group, pinned jail metadata and repeated peer checks;
  recovery and feedback modes remain root-only. Disposable Linux chroot
  authentication suite passed.
- [x] Temporary checksum-verified ARM broker on the real TV: actual jail
  probe, passive status, Bluetooth DS3 HID scan, native inventory, snapshot
  and capture window succeed. Outside-jail and wrong-UID probes denied.
  No new physical actuation test, no persistent changes or app installation.
- [ ] With explicit approval, upgrade the isolated development IPK and
  verify the new endpoint from the genuine LS2 app/service process.
  Keep the working Bluetooth DS3 and Magic Remote intact. The private
  mutation adapter/attempt ledger and real recovery mode remain pending.

### Retail LS2 installation follow-up (2026-12-01)

- API 14 hosted CI artifact b57be02 installed in-place on the real TV;
  verified both native executable hashes and health API14. Actual URI parser
  rejects hyphenated method `ds3/recovery-status` before dispatch (-22).
- API 15 corrects DS3 and synthetic feedback method names to camelCase;
  package and contract checks enforce the retail-compatible grammar.
  Genuine app-originated request remains the acceptance criterion.

### Actual application acceptance (2026-12-01)

- [x] Installed API 15 (6dc6716), verified native binaries/service hashes,
  confirmed both corrected Luna method names and unrelated-caller denial.
- [x] User screenshot of actual Native input inventory confirms passive
  DS3 diagnostic reports unbound 0005:054C:0268.0002 before evdev exists.
  Independent kernel inspection confirms Sony probe -EIO, unbound driver.
  The full app/LS2/broker/kernel diagnostic path works on retail webOS.
- [ ] Next: design the separately authorized one-shot recovery adapter and
  attempt ledger; retain explicit consent and verify physical input.

### Unrooted webOS 22 compatibility (2026-12-01)

- [ ] Keep the LG 65NANO763QA (webOS 22, observed 7.6.0-1901) unrooted
  initially; install PADMAN and native Micro Machines 2 via Developer Mode.
- [ ] Establish native DS4 Bluetooth and DS3 USB baselines, then measure
  real jailed service permissions and independent native input delivery.
- [ ] Investigate DS3 USB host assignment and native Bluetooth HID acceptance
  separately; verify LG settings visibility, reconnect/forget and fresh
  physical input without a privileged broker.
- [ ] Validate mixed controllers and two to four independent players in
  PADMAN and MM2; test RetroArch independently if an unprivileged build is
  available. Preserve older-TV compatibility.
- [ ] Implement capability-based standard/advanced operation availability;
  use root only for separately authorized features that cannot work safely
  through the normal retail service boundary.

Detailed evidence requirements: [webOS 22 Developer Mode](docs/webos22-devmode.md).

### Operator-armed recovery implementation (API 16, 2026-12-01)

- [x] Implement fixed native bind and F4 activation adapters, atomic model-wide
  once-per-boot ledger, exact operator pin, token-bound confirmation and
  bounded input verification; separate optional DS3-only broker.
- [x] Confirm retail read-only preparation using the explicit root operator
  Luna transport; direct native Luna registration fails with -1027. No
  policy changes, driver writes or attempt reservation on the TV.
- [x] Manager API 16 recovery UI, Spanish labels, explicit model-wide warning,
  terminal failures, cancellation and refreshed input inventory after proof.
- [x] macOS native 51/51, Linux ARM64 ASan/UBSan 61/61, contracts 139/139,
  mock browser 49/49; native broker jail/authentication suite, optional ARM
  pilot ABI and checksum checks pass.
- [ ] With explicit approval, install verified API 16 IPK and temporarily arm
  the DS3-only pilot for the exact currently unbound instance. Confirm via
  real manager and independently verify button press and working RetroArch.
  Stop temporary broker afterward; no permanent driver policy or autostart.

### MTK Bluetooth mapping and logical identity follow-up (2026-12-01)

- Added provisional exact 16-button/28-axis Bluetooth template in C and TS,
  distinct from USB; only explicit previews, no inferred pressure roles.
- Correlate exact observed MTK physical/reversed unique address for logical
  grouping and player reservations, preserving kernel identity. Reversed
  address native mapping/calibration persistence remains intentionally
  session-only pending a versioned profile migration.
- Invalidate temporary multiplayer mappings on any capture loss, saturation
  or mode change, including a ready snapshot after resynchronization.
- The API 16 installation has been verified on the TV. The separate
  privileged recovery pilot was not started; see the execution limitation
  recorded in `docs/bluetooth-acceptance.md`. No live attempt was consumed.
  Physical mapping, USB reliability and multi-pad acceptance remain pending.

### Isolated USB initialization investigation (2026-12-01)

- Confirmed USB silence on two physical USB hosts while the Sony driver
  remained bound and runtime power stayed active. First port confirmed
  deliberate physical actuation without raw or evdev reports.
- Added separate opt-in F2-only native diagnostic; no ordinary service or
  broker endpoint. ARM ABI/checksum verified. Single F2 GET_REPORT on
  unchanged retail USB instance succeeded (18 bytes, errno 0, valid
  identity). No F5/F4/SET_REPORT, retry, or driver/pairing changes.
- Follow-up remote input capture was not executed (see `docs/ds3.md`).
  Need normal UI/RetroArch physical acceptance;
  successful control transfer is not proof of restored reporting.

- Isolated F2 followed by PS did not restore RetroArch menu control (user
  confirmed). Need independent manager input-tester result; post-query raw
  traffic remains unknown. Compare exact LG vendor USB initialization and
  upstream F5/conditional output/first-input handling before proposing
  another hardware operation. No automatic repeat of F2.

- Real manager Test input returned error 12 after F2. Same host instance
  and native snapshot still valid (all axes zero); jail lacks /dev/input
  and /sys while exposing procfs inventory. Distinguish missing input paths
  from actual removal with explicit error 13 for snapshot/observe. This
  improves diagnostics, not USB initialization or broker availability.

- Isolated F5 follow-up on unchanged USB .000F: transfer succeeded (8 bytes,
  errno 0) but expected F5 report format rejected; host snapshot still
  all zero axes afterward. Added explicit standalone F5 selection and a
  malformed-prefix no-write regression. Do not repeat F2/F5 automatically
  or replay response bytes. No output report or pairing change. Exact LG
  driver source and post-F5 deliberate physical input remain pending.

- Post-F5 PS/RetroArch acceptance failed. Target exact LG source:
  LM18A_DVB_EU, ARMv7, 4.4.84-636.glacier.26, GCC 6.2.0, kernel build
  2025-04-29. /proc/config.gz absent. Official LG TV catalogue located;
  exact GPL archive not retrieved. Community UK6300 same-build lead
  documented. Prioritize source comparison over further report replay.

### Active priority override — Bluetooth-first gameplay (2026-12-01)

The user explicitly accepts manual recovery after a TV restart. Reliable
Bluetooth gameplay for original Sony PS3 controllers and compatibles takes
priority over USB gameplay and persistence. See
[Bluetooth acceptance](docs/bluetooth-acceptance.md) for the ordered
physical gates: original, reconnect, three independent boots, compatible
pad, then two simultaneous Bluetooth players in RetroArch/MM2. The existing
single-candidate, model-wide pilot has not passed physical acceptance;
its host authorization and execution limitation remain unresolved as
documented in the acceptance record. Do not broaden the recovery scope.
Defer USB F2/F5 and kernel-source research unless
needed for initial Bluetooth host assignment or Bluetooth-specific evidence.

- Bluetooth-first checkpoint: original DS3 still connected, same unbound
  HID instance and empty native gamepad inventory. Added manager diagnostic
  guidance for absent broker vs unbound HID with unavailable recovery;
  read-only status check only, no automatic recovery or fallback. Targeted
  mock browser tests 2/2; Svelte check 0 errors/warnings. Physical recovery
  remains pending; no TV changes or recovery attempt in this checkpoint.

### Bluetooth verification and firmware evidence review (2026-12-02)

- Start from alpha 7e0931c, which documents the shipping Sony/UHID/MediaTek
  mismatch and a second approximately five-second probe failure.
- Distinguish an unavailable post-activation identity/status query from an
  actual identity mismatch. Recheck cancellation and expiration before
  beginning verification capture. Terminal uncertainty cannot release the
  attempt ledger, permit another mutation or assert physical input.
- Independently verify the retained firmware archive/component hashes and
  narrow ARM/Thumb disassembly ranges; record tool versions, reconstruction
  base and reproducibility limits in `docs/ds3-bluetooth-probe.md`. No
  firmware images or extracted proprietary binaries added to Git.
- Update the documentation index, latest recorded deployment and handoff.
  Host authorization, genuine on-TV recovery, reconnect and multiplayer
  acceptance remain unresolved. No additional TV operation was attempted.

- Installed-library follow-up: both MediaTek Bluetooth files on the TV
  match saved firmware SHA-256 hashes, and both paths appear in the same
  process maps. DS3 .0002 remains unbound, native inventory empty. No new
  probe timing, runtime F4 trace or hardware recovery. Read-only inspection
  only; host authorization remains the physical acceptance gate.
