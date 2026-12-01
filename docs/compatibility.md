# Compatibility evidence

The hardware evidence below combines earlier sessions documented in PLAN.md,
read-only target inventories and temporary native-helper execution. Physical
button/axis actuation, pairing, activation and IPK installation remain distinct
validation steps. A mock result is never hardware support.

| Device / transport | Earlier observed result | Manager support |
| --- | --- | --- |
| LG 65UK6950PLB, webOS 4.4.3 | Rooted ARMv7l, Linux 4.4.84-636.glacier.26, Chromium 53; Node 0.12.2, glibc 2.24; Bluetooth2 status calls succeed | Target; app/service not installed or executed |
| LG 55UH650V | Originally webOS 3.0 / Chromium 38 | Deferred; installed firmware unknown |
| LG 65NANO763QA (2022), webOS 22 / 7.6.0-1901 | Version observed in TV settings; native Bluetooth controller pairing documented by LG for webOS 22 | Planned unrooted Developer Mode target; PADMAN, DS3 Bluetooth and multiplayer not yet tested on this TV |
| DS3 054c:0268 / USB | Sony driver, physical native and raw input verified, four LEDs, battery 100% charging | Read-only native helper verified; guarded legacy mapping preview implemented, individual controls, installed service and physical feedback pending |
| Original DS3 / Bluetooth | Scoped generic driver workaround and feature report yielded native input; read-only procfs snapshot reports 054c:0268 with joystick handler | Native candidate classification verified on snapshot; activation/pairing not implemented |
| Sony-compatible DS3 / USB | Sony driver, per-instance LED | Not implemented |
| DS3 clone / USB | One clone disconnected with EPROTO | Unverified; no blanket quirk |
| XInput 045e:028e / USB | xpad enumeration and FF capability query; tested clone initially silent, then physical input observed after guarded vendor IN query, reproduced on a fresh instance | Root-level native input and experimental diagnostic verified; installed app/service pending |
| DS4, DualSense, Switch Pro | No current evidence | Reported-ID family classification and simulated generic tester; hardware untested |
| Xbox BT | No current evidence | Generic candidate only; USB IDs do not imply Bluetooth support |
| RetroArch and Micro Machines 2 | Two simultaneous controllers observed in prior sessions | Manager integration untested |
| Moonlight / browser Gamepad API | Browser did not expose tested DS3s | Untested for Moonlight; browser limitation observed |

Never infer a stable player index in a native app from a logical player LED.

See [unrooted webOS 22 validation](webos22-devmode.md) for the proposed
native-first controller integration and acceptance gates on the 65NANO763QA.

The actual TV `LGE RCU` (0001:0001) advertises a very broad KEY bitmap.
The C parser now excludes it because there is no joystick handler or
qualifying gamepad axes. This was verified on the live read-only metadata
stream and a sanitized regression fixture. No remote event nodes were
opened. A USB controller fixture passes, but no actual USB gamepad was
present in that snapshot.

The presentation-layer family map uses exact reported native VID/PID and
bus, based on the upstream Linux
[HID IDs](https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/4dce97c6c265544342e716e62fd24bbb232590c5/drivers/hid/hid-ids.h)
and [xpad IDs](https://kernel.googlesource.com/pub/scm/linux/kernel/git/bpf/bpf/+/313c47f4fe4d07eb2969f429a66ad331fe2b3b6f/drivers/input/joystick/xpad.c).
These identifiers are not proof of authenticity, driver availability on
the old TV kernel, or advanced controller feature support. Unknown IDs
remain generic; names cannot select model-specific behavior. The mixed
mock scenario exercises four independently sampled families.

## Live read-only target check — 2026-11-30

- SSH access restored after DHCP address changed. The new endpoint's
  ED25519 host key matched the previously trusted fingerprint; strict
  host verification remained enabled.
- `/proc/cpuinfo`: four ARM cores, implementer 0x41, part 0xd03
  (Cortex-A53), ARMv7l 32-bit kernel/userspace, hardware `m7621`.
  `/proc/meminfo`: 863892 KiB total and 274776 KiB available at sampling.
  CPU/GPU clocks were not exposed by the queried frequency interfaces.
- `/sys/devices/platform/mali.0/gpuinfo`: `Mali-G51 1 cores r0p1 0x7080`.
  Mali kernel modules and EGL/GLES libraries present; no graphics
  context or benchmark executed.
- Linux 4.4.84-636.glacier.26, Node 0.12.2, loader glibc 2.24.
  Retail `webos-service` sender extraction still matches prior inspection.
- Bluetooth2 `adapter/getStatus` succeeds with one powered adapter and
  the expected `adapterAddress`/`powered` fields. `device/getStatus`
  succeeds with two cached devices, neither matching the manager's
  gamepad class filter. Numeric classOfDevice and pairing/trust/block
  fields are present. No discovery, pairing or connection calls made.
- Six native input entries, all TV remote/input/audio-related; no
  gamepad visible. No event nodes opened. Actual controller, app/LS2
  execution, and force feedback validation remain pending.

No package installed, no changes to TV settings, files or drivers.

### USB controller follow-up — 2026-11-30

- First connected controller failed USB enumeration on port `3-1`:
  repeated descriptor-read and address-acceptance failures (`-71`,
  EPROTO), before a VID/PID or HID driver could be established.
  The cause is not established.
- A different controller subsequently enumerated successfully on the
  same port as `045e:028e`, version `0110`, with USB manufacturer
  string `Sony` and product `Controller`. The bound driver is `xpad`;
  Linux reports `Microsoft X-Box 360 pad`, `js3` and `event6`.
  This supports the reported-ID XInput USB classification, not a
  claim of device authenticity or actual button/axis behavior.
- Native metadata: EV `20000b`, ABS `3003f`, FF `1 7030000 0 0`
  (32-bit bitmap words, including advertised FF_RUMBLE). No associated
  LED or power-supply class entry found in the selected USB subtree.
  The event node's device number matches sysfs (13:70); its permissions
  are root:composit 0660. Actual ioctl access from the app/service,
  state changes and physical rumble remain untested.
- No DS3 USB feature reports can be inferred from this XInput device.
  No event node opened, no effects sent, no driver or TV changes.

### Temporary native-helper execution — 2026-11-30

- With user authorization, the CI helper from run 46428764146 (source
  `fd86828`, identical to the local helper; SHA-256
  `f5d02f6a09368708d41975136e5ba0addb68c96909a6859575efc0a48ed0c631`)
  executed successfully over strictly verified root SSH. Each upload was
  checksum-verified in a private temporary directory, removed after testing,
  and independently confirmed absent. No IPK installation or hardware writes.
- Native inventory returned exactly one gamepad, excluding six TV input
  interfaces. Fresh identity and xpad binding were checked before selection.
- Snapshot returned 11 keys and eight axes: ABS_X/Y/RX/RY (-32768..32767,
  flat 128), ABS_Z/RZ (0..255), ABS_HAT0X/Y (-1..1). All sampled controls
  were neutral. Physical actuation and orientation remain unverified.
- Capability query reported FF_RUMBLE advertised, 16 effect slots, no
  battery or LED metadata, and writeEnabled=false. Actual rumble untested.
- Idle event observation succeeded without frames, changes or drops.
  Node 0.12.2 execFileSync repeated 20 snapshots (31/41.5/71 ms min/median/max)
  and 10 observations (240/244.5/256 ms). Single native time -v runs reported
  2400 KiB peak RSS for snapshot and 2960 KiB for observation. Observation
  includes intentional poll waits; this is not physical input latency.
  BusyBox timeout requires -t; an initial timing harness failed at that
  wrapper, then succeeded with the corrected syntax.
- Root-level helper execution does not establish LS2 sender permissions,
  installed service startup, Chromium compatibility or native game behavior.
  Explicit physical actuation, normalized mappings and multiplayer are next.

### XInput physical input investigation — 2026-11-30

- An initial 65-second observation was unattended; its 265 windows
  do not test physical actuation. A subsequent 95-second capture after
  rediscovering the replugged xpad instance recorded 387 successful event
  windows and 389 state samples. The user confirmed pressing all buttons
  during the second capture. Zero frames or button transitions arrived;
  all eight sampled axes remained neutral. No overflow reported.
- Independent read-only raw Linux capture bypassed the C helper and
  opened the verified matching evdev and joystick character devices
  nonblocking. Over 75 seconds, evdev returned zero records and joystick
  returned only 19 initialization records (11 keys and eight axes), with
  no subsequent changes. The user subsequently confirmed pressing the
  controls during this raw test as well. This isolates the failure from
  the manager reader, but does not establish a hardware fault or driver bug.
- Both temporary helper directories were removed and verified absent;
  raw capture used the existing Node runtime with no file transfer.
  Next compare a known-working controller or test this pad on another
  system, and verify raw event delivery before changing mapping or drivers.
- Read-only USB inspection confirms configuration 1, authorized device,
  full-speed (12 Mbit/s), active runtime power state, power/control=on,
  zero accumulated runtime suspension, and one ff/5d/01 interface bound
  to xpad. Its 32-byte interrupt IN endpoint 0x81 has a 4 ms interval;
  interrupt OUT 0x01 has an 8 ms interval. The descriptor identifies a
  reported Xbox-compatible interface, not proof of authenticity.
- No usbmon interface or mounted debugfs was found. Kernel USB traffic
  has not been captured; do not enable tracing or change drivers without
  approval. No explicit xpad error was found in the selected USB log.

### DualShock 3 USB physical input — 2026-11-30

- Replacing the inactive XInput pad on the same USB port yielded
  `054c:0268`, version `0111`, bound to the `sony` HID driver. Kernel
  advertised event6/js3 and hidraw0; only the selected event and joystick
  nodes were opened. Reported identity is not proof of authenticity.
- The checksum-verified CI helper returned 16 legacy button codes
  288..303 and 27 axes: four sticks axes (0,1,2,5), 19 auxiliary
  axes 40..58 and four 10-bit axes 59..62. All four stick axes reached
  0 and 255. Capability query reported batteryPresent=true,
  capacity=100, charging, four LEDs, rumble not reported, zero effects
  and writeEnabled=false. No HID reports or feedback writes sent by us.
- During a 95-second concurrent native and independent raw capture,
  1124 native observation windows succeeded with zero errors and zero
  reported drops, 4434 changed frames and 97 button transitions.
  Fourteen distinct legacy button codes were observed pressed; 288
  and 291 were not observed pressed. Raw evdev returned 21451 records
  (152 key events, 14002 ABS events, 7145 SYN events, 152 MSC events);
  raw joystick returned 10373 records including 46 initialization records.
- Native observations are bounded windows, not a continuous stream;
  raw event counts and observed extrema need not match. Additional
  pressure and sensor axes require explicit role verification. The
  current standard mapping suggestion deliberately rejects the legacy
  face-button cluster, so add a capability-checked legacy DS3 template
  only after checking control associations. The three extra joystick
  initialization records are outside the 16+27 manager selection; their
  roles were not established. No claim of full mapping or sensor accuracy.
- Positive physical input on the same TV and USB port distinguishes
  the previous XInput failure from a general manager reader failure.
  Temporary binary and directory removed and independently verified
  absent. No IPK installation, Bluetooth or driver changes.

### macOS USB clone diagnostic — 2026-11-30

- Apple Silicon Mac, macOS 26.6.2, SDL2 compatibility library 2.32.74.
  The connected device reports 054c:0268, USB revision 0100, product
  `PLAYSTATION(R)3Conteroller`, manufacturer `SHENGHIC 2009/0708ZXW-V1Inc.`.
  These strings suggest a clone, not the previously observed TV device
  revision 0111; do not assume they are the same physical controller.
- IOKit recognizes a USB joystick with 24 input elements and 49-byte
  input reports. SDL enumerated 19 buttons, four axes and no hats and
  recognized a controller mapping in a short concurrent startup probe.
  The device was removed before sustained physical testing.
- A separate IOKit-only capture received 1094 valid 49-byte input reports
  (ID 1) before removal. No button or stick bytes changed; other bytes
  varied. Physical actuation during that short interval is unconfirmed.
  HID value callbacks did not report button/stick changes. The USB kernel
  log records repeated enumeration at the same port before and during
  the diagnostic. This does not establish whether the cause is cable,
  port, clone firmware, host driver or user reconnection.
- Added optional `gamepad-mac-diagnostic`, not part of the production
  package. Default IOKit observation sends no explicit output/feature
  reports; optional SDL mode allows library-managed initialization.
  See docs/mac-diagnostics.md. Native macOS suite 15/15 passed.

### Second PS3-compatible controller on macOS — 2026-11-30

- The user supplied a different clone reporting the same 054c:0268
  USB ID and revision 0100, but product `PS3 Controller`, manufacturer
  `Sony`. These descriptors alone do not authenticate the device.
- IOKit-only physical capture completed 90.008 seconds with 14954
  input reports (ID 1, all 49 bytes), about 166 reports/s, no removal,
  API errors or unknown values. Seventeen of 19 advertised button
  usages (1..17) changed, all four stick axes reached 1..255.
  Report bytes 14..25 all changed (consistent with pressure fields);
  exact individual pressure associations are not established. The
  sensor-associated tail remained constant; motion support unverified.
- The optional concurrent IOKit/SDL capture completed 45.010 seconds,
  7481 reports, no removal or errors, 19 SDL buttons, four axes, no
  hats, mapped controller recognized. All controls remained neutral;
  physical SDL input is not established by that separate capture.
- One opaque HID element yielded nonsensical scalar values in the
  first capture. The diagnostic now skips integer conversion of values
  wider than CFIndex and reports their length/count separately. The
  corrected build completed the second idle capture; no opaque values
  arrived in that capture. Full packet replay is not implemented.
- These results demonstrate stable USB input on macOS for this clone,
  unlike the preceding SHENGHIC device; do not infer webOS compatibility
  or general clone support from identical reported IDs.

### User-identified original DS3 on macOS — 2026-11-30

- USB descriptor Sony / `PLAYSTATION(R)3 Controller`, 054c:0268,
  USB revision 0100, 24 HID input elements and advertised 49-byte
  report size. SDL recognized a mapping, 19 buttons, four axes, no hats.
- The 90.007-second passive concurrent capture received zero HID reports
  despite stable enumeration (no removal or callback errors). SDL took
  7190 samples per control, all buttons released, axes fixed at -32768.
  Physical actuation was not established in that capture.
- The Linux Sony driver describes a USB GET_REPORT F2 initialization
  step, followed by additional steps for compatibility. The original
  may require initialization that the stable clone does not. Added a
  separate opt-in F2-only diagnostic; no feature queries, pairing writes,
  feedback or driver changes in this initial passive capture.
- User-authorized F2-only probe on the same macOS USB instance returned
  success (0x00000000), 18 bytes. The following 90.007-second capture
  received zero input reports or value callbacks, no removal or errors.
  No physical actuation was confirmed, so this is not proof of failure.
- F5 GET_REPORT succeeded (9 bytes); the following 30.012-second capture
  received zero reports. The user clarified that no buttons were pressed.
  A proposed one-byte output probe refused the unexpected F5 leading byte
  before transmission; the experimental output path was removed.
- On the same USB instance, a subsequent passive 90.009-second capture
  received 874 valid 49-byte reports, 11 button usages changed, all four
  stick axes varied, 10 pressure-associated bytes changed, and multiple
  motion-associated tail bytes varied. No removal or callback errors.
  The opaque HID element guard handled 824 values of 39 bytes. Full
  stick range, individual pressure and motion roles remain unverified.
- Physical input is confirmed after F2/F5 reads. Their necessity is
  unproven without a fresh connection and active baseline test. No
  output reports, F4 writes, pairing changes or TV interaction occurred.
- Fresh USB instance after user unplug/replug (registry ID 0x100048d01):
  first 90.006-second passive capture was unattended; second 120.008-second
  passive capture received zero reports despite user-confirmed button
  presses. Both retained the connection without callback errors.
- On that same fresh instance, a single F2 GET_REPORT succeeded (18 bytes).
  The following 120.006-second capture received 3129 reports of 49 bytes,
  nine distinct button usages changed, four stick axes varied, six
  pressure-associated bytes changed, and motion-associated bytes varied.
  Opaque element guard handled 1872 values of 39 bytes. No removals or
  callback errors. First nonzero progress at approximately 90 seconds;
  subsequent intervals delivered about 100 reports/s. Exact time of
  physical actuation and reason for initial delay were not established.
  F2 alone was sufficient in this tested USB session; no F5, F4 or output
  report followed reconnect. Do not generalize to all clones or webOS
  Bluetooth activation; full control ranges and repeatability remain open.

### Legacy USB layout and report decoder

- The [Linux v4.4 Sony descriptor](https://github.com/torvalds/linux/blob/v4.4/drivers/hid/hid-sony.c)
  (`sixaxis_rdesc`) and [generic HID mapping](https://github.com/torvalds/linux/blob/v4.4/drivers/hid/hid-input.c)
  (`HID_UP_BUTTON`) account for the observed legacy joystick range
  288..303 and X/Y/Z/RZ stick axes. The 17th button usage (PS) is
  outside the current manager button vocabulary; no global button
  handling changes were made.
- The new suggestion requires USB DS3-family IDs, exactly those 16
  buttons, all 27 observed axis codes and their 8-/10-bit ranges.
  A mixed, incomplete or changed shape is not treated as this layout.
  The suggestion maps 16 logical buttons and four stick axes, leaves
  analog trigger/auxiliary roles unassigned, and requires explicit
  preview confirmation. The individual retail physical associations
  are source-derived suggestions, not individually verified hardware data.
- A separate C decoder accepts only the 49-byte ID-inclusive USB report
  1 format, following the DS3 descriptor and [SDL PS3 HIDAPI layout](https://github.com/libsdl-org/SDL/blob/SDL2/src/joystick/hidapi/SDL_hidapi_ps3.c).
  It extracts the 17-bit digital mask, sticks, pressure bytes and raw
  sensor tail; neither report shape nor nonzero values authenticate a
  device or establish calibrated motion. Synthetic fixtures cover all
  button bits, ignored reserved bits, fields and malformed lengths/IDs.
  The macOS diagnostic can summarize candidate button coverage and first
  report timing; the production evdev backend remains unchanged.

### Possible host-dependent USB mode — 2026-11-30

- User identifies the current TV-connected controller as the same physical
  second clone tested successfully on macOS (`Sony / PS3 Controller`,
  054c:0268 revision 0100). The TV instead enumerates `Sony / Controller`,
  045e:028e revision 0110, as on the previous unsuccessful XInput test.
- Read-only sysfs raw USB descriptor begins `12 01 00 02 ff ff ff 40
  5e 04 8e 02 10 01 01 02 00 01`; VID/PID are present in the device
  descriptor, not just the input subsystem name. Interface class/subclass/
  protocol ff/5d/01, one configuration, two interrupt endpoints, xpad
  bound. Kernel enumeration logs also show 045e:028e before input creation.
- User-reported physical continuity is evidence for possible multi-mode
  firmware, not proof of the mode-selection mechanism. Reproduce by moving
  the exact same controller and data cable back to macOS and then TV,
  recording USB descriptors before any diagnostic activation. No inferred
  host identity correlation, driver overrides, feature writes, mode
  switching commands or new input test were performed in this check.
- Controlled move back to the Mac, with the original controller removed:
  new USB instance 0x10004977b at port 02100000, 054c:0268 revision
  0100, Sony / PS3 Controller, device class 00/00/00 and interface
  03/00/00 (HID). Its report descriptor advertises joystick application,
  19 button usages, four stick axes and report ID 1. TV port 3-1 was
  simultaneously empty. No explicit diagnostic activation sent. This
  corroborates the user's same-controller identification and the distinct
  USB modes, but not how firmware selects a mode. Repeat TV connection
  and record enumeration before testing input or exploring a mode switch.
- User clarified the earlier Mac connection used a direct USB-C to mini-USB
  cable. Replacing it with the cable used on the TV (via the Mac's USB-C
  connection) produced a new registry instance 0x10004981d, still reporting
  054c:0268 revision 0100, Sony / PS3 Controller, HID 03/00/00, at the same
  Mac port. Cable alone is therefore unlikely to explain the observed
  mode difference; the host/adapter/initialization variables remain.
  No diagnostic activation or mode-changing command was sent.

### XInput initialization experiment — 2026-11-30

- Returning the same controller and cable to the TV reproduced the
  045e:028e revision 0110, 66-byte USB descriptor and xpad binding,
  including after TV power cycling. Mode-selection mechanism remains
  unknown; switching to PS3 mode is not required for usable input.
- With explicit user permission, a scoped temporary C diagnostic issued
  a single vendor/interface IN control transfer (c1/01/0100/0000/20),
  using USBDEVFS_CONTROL and a 2000 ms timeout. Exact descriptor, product
  and manufacturer strings, USB port/instance, driver and event FD
  identity were checked. No interface claim, detach, reset, firmware,
  pairing or persistence changes. It returned 20 bytes successfully.
- First 120-second capture had zero events; user clarified no presses.
  Subsequent passive test was interrupted by TV power-off. After reboot,
  kernel logs showed device numbers 4, 5 and 6 on the same port; cause
  of these disconnects not established. Repeated the authorized transfer
  on bus 3/device 6, input8/event6, again returning 20 bytes. Removed the
  diagnostic immediately after a one-second observation.
- Coordinated 95-second passive evdev capture on that same initialized
  instance received 1279 records: 545 SYN_REPORT frames, 152 key records,
  582 ABS records, zero SYN_DROPPED. First event 234 ms after capture
  start (not initialization latency). Buttons pressed: 304,305,307,308,
  310,311,314,315. Axis ranges observed: 0 -32512..32767, 1 -32513..32767,
  2 0..255, 3 -32512..32767, 4 -23041..32767, 5 0..255, 16/17 -1..1.
  Same USB instance and xpad binding verified afterward; all three
  temporary directories independently verified absent. No new files
  transferred for the passive Node capture.
- This establishes usable XInput input after the vendor query. The
  subsequent matched experiment below reproduces the effect. Individual
  control associations and full ranges remain unverified. Do not
  blanket-enable the request for Microsoft VID/PID.

- Portable fingerprint/transaction and opt-in Linux diagnostic now
  implement the exact observed signature. See [XInput initialization](xinput-initialization.md).
  Mock workflow and passive production guidance added; no LS2
  initialization endpoint.

### Matched fresh-instance validation — 2026-11-30

- User disconnected and reconnected the same pad. USB bus 3/device 7,
  input9/event6 replaced device 6/input8. Same reported USB identity,
  strings and xpad binding. Coordinated 95-second passive baseline before
  any special query returned zero records, frames, key/ABS events and
  drops; instance remained unchanged.
- Transferred the opt-in ARM diagnostic built from 9faccb4 (SHA-256
  bfca666b944a83e27470e8010fc8bf8a3ba601a85716ff0a3550354340e76355).
  Passive invocation matched the fingerprint without sending a query.
  Explicit invocation returned result=0, attempted=1. Temporary
  directory /tmp/wgp-xinput.qklnqh removed; absence independently verified.
- Coordinated 95-second passive capture after the query, on the same
  instance, returned 543 records: 261 SYN_REPORT, 134 key records,
  148 ABS records, zero SYN_DROPPED. First event 57 ms after capture
  start (not initialization latency). Pressed codes 304,305,307,308,
  310,311,314,315,317,318. Observed axes 2 and 5: 0..255; 4:
  -32513..-1; 16 and 17: -1..1. Together with device 6 capture this
  covers ten distinct button codes and eight varying axes. Same USB
  instance, xpad binding and temporary cleanup verified at completion.
- Strong within-instance evidence of successful recovery after the
  fixed vendor query; actuation was user-coordinated, not instrumented.
  Generalization to other hardware, precise button associations,
  automatic activation policy, and LS2 service permissions remain
  unverified. No driver change or production installation.

### DualShock 3 recovery after cold boot — 2026-12-01

- Original USB DS3 054c:0268 revision 0111 initially exposed a native
  joystick but no reports. PS restored report traffic without observed
  physical actuation. A 15-second evdev capture contained 1751 records
  and no key events; a separate raw HID capture contained 1200 valid
  49-byte reports without button bits or significant stick movement.
  RetroArch also failed to respond. USB reconnect and controller reset
  produced differing failure modes, including a listed event node whose
  open failed with ENODEV. A cold TV reboot restored event-node access,
  but physical USB actuation remained unverified. Root cause unresolved.
- Disconnecting USB and pressing PS reproduced the Bluetooth Sony probe
  failure (-EIO) despite an existing HID connection in Bluetooth2.
  With explicit user approval, the Bluetooth-only 054c:0268 dynamic ID
  was added to hid-generic, after verifying the unbound HID instance
  and matching its physical address to the connected HID profile.
  Binding succeeded; a single documented F4 activation feature report
  sent to the same controller through Bluetooth2 returned success.
- The resulting native MTK HID device exposes legacy button codes
  288..303 and 28 8-bit axes (0,1,2,5,40..63). Native snapshots succeed;
  the short direct evdev capture recorded 219 neutral/axis events but
  no keys. The user subsequently confirmed successful RetroArch menu
  control over Bluetooth. This is application-level physical validation,
  not an exhaustive button mapping or latency measurement.
- The dynamic ID is transport/model scoped, not per-controller, and
  remains active until reboot on this kernel (no remove_id exposed).
  No persistent driver configuration, pairing address, firmware or
  application package was modified. Do not treat it as a production
  recovery policy without privileged-adapter validation, explicit consent,
  fresh identity checks, and post-activation input verification.
- The latest development SDK was not deployed in this session. The
  older installed native reader was used for snapshot verification.
