# Bluetooth-first acceptance milestone

Status: single-pad Bluetooth workflow accepted on the LG UK6950PLB via the
rooted [automatic activation helper](ds3-bluetooth-autofix.md) (2026-12-02);
multi-pad and gameplay acceptance pending.
User requirement, 2026-12-01: reliable Bluetooth gameplay with original
Sony PS3 controllers and compatible controllers. A manual recovery after
TV restart is acceptable. USB gameplay and persistent driver configuration
are not release prerequisites for this milestone.

## Starting evidence and limits

- Original Sony DS3 Bluetooth input previously worked in RetroArch after
  a temporary model-wide generic HID binding and an activation report.
  This is one successful session, not a validated repeatable workflow.
- Driver registration is volatile. Losing it after restart is expected.
  Do not assume that Bluetooth bonding or controller host assignment is
  also lost; inspect the current connection before considering re-pairing.
- API 16 is installed. Its separately authorized recovery pilot is built
  and tested offline, but starting it on the TV was blocked by the remote
  execution safety check. Do not retry or bypass that blocked operation.
  This is a hardware acceptance blocker, not proof of an implementation bug.
- The initial pilot permits a single exact unbound candidate, with a
  model-wide binding attempt per boot. The offline activation-only extension
  below addresses already-generic-bound candidates without another binding.
  Neither path has passed physical repeatability acceptance.
- Compatible controllers may differ from Sony even with identical IDs.
  No blanket compatibility claim or automatic reuse of Sony quirks.

## Acceptance order

| Test | Pass criterion | Current status |
| --- | --- | --- |
| Original DS3, Bluetooth only | Physical new button presses and stick movement; RetroArch menu and gameplay respond | Accepted with auto-activation helper: user-confirmed buttons and sticks on evdev; RetroArch recheck pending |
| Same controller after normal disconnect/reconnect | No USB cable during play; recover from current observed state without unnecessary pairing changes | Accepted: new instance bound and activated in under 1 s, player LED set |
| Three separate TV boots | Same documented manual workflow succeeds on each boot; no permanent driver changes required | 1 of 3: cold boot passed with the boot-hook helper (no manual step) |
| Compatible PS3 controller | Independently identify model/transport, verify native input and RetroArch gameplay | Clone 054c:0268 rev 0100 paired (F5 verified) but never opens a Bluetooth HID channel; another compatible pad pending |
| Two simultaneous Bluetooth controllers | Distinct physical identities and independent player input in RetroArch and MM2 | User reported RetroArch and MM2 working with the official pad; three official pads at once, each with its own LED, confirmed working |

For each test record boot/session, model and transport, initial HID state,
result of the authorized operation if needed, observed button/axis input,
application outcome, and whether reconnect or user action was required.
Use sanitized identities in public documentation. Preserve the Magic Remote,
other Bluetooth profiles and existing pairing whenever possible. A paired
status, a driver link or successful service response is not a gameplay pass.

## Intended user experience

After TV startup, press PS to connect an already-paired controller. The
manager should distinguish disconnected, connected-but-unbound,
bound-but-input-unverified, and verified working states. If an approved
runtime recovery is needed, expose an explicit understandable action;
otherwise no repair is needed. After input verification the user may close
Gamepad Manager and play. Whether this works without manual setup remains
an acceptance question; the current optional pilot is not yet a production
one-click solution.

## Deferred work

USB gameplay initialization (including F2/F5 research), persistence across
TV reboot, advanced LED/rumble, new mapping features and older-TV porting
are deferred until Bluetooth gameplay is repeatable. USB-assisted initial
pairing is still in scope only if a controller actually needs host setup.

## Latest diagnostic checkpoint

The original controller remains Bluetooth-connected (HID profile connected,
not connecting). The same `0005:054C:0268.000E` instance is unbound and the
native gamepad inventory is empty. No USB cable is needed to reproduce this
state. No additional pairing or driver operation was attempted.

The manager now distinguishes an explicitly absent native broker (after a
failed diagnostic and a successful read-only broker-status check) from an
unbound HID instance whose recovery action is unavailable. Neither result
is a reason by itself to re-pair the controller. The existing recovery
authorization and transport are unchanged. Targeted mock browser tests
cover both diagnostic messages and the existing confirmed recovery flow;
Svelte check has zero errors and warnings. This UI improvement is not a
physical recovery. The UI was not installed at that checkpoint; see the
later 87e6520 deployment below for the superseding installation state.

Offline comparison with the successful RetroArch session confirmed that the
pilot writes the same Bluetooth-only generic HID ID, checks that the pinned
instance is bound to hid-generic, and sends the same five F4 bytes to the
physical controller address through Bluetooth2. It issues one activation.
If input capture fails after activation, the verifier now rechecks the
controller and reports input unverified when its identity and binding still
match. A replacement during capture still invalidates verification. These
offline checks add no physical acceptance result.

## Recovery authorization on the UK6950PLB, 2026-12-02

The installed 87e6520 IPK already contains the API 16 recovery UI, the
inventory helper and the broker client. Inspection of the actual IPK
confirmed the client and inventory binaries. The separate CI artifact
named `gamepad-broker` rejects DS3 mutation requests. The optional
`gamepad-ds3-bt-broker` is a distinct ARM build target. The package check
explicitly excludes both servers from the IPK. Reinstalling the app cannot
supply an authorized host-side recovery service.

The last read-only TV check found one unbound Bluetooth DS3 (.0002),
empty native inventory, no pilot socket and broker-client status exit 3.
The service maps exit 3 to mode `absent`. An unbound device alone does
not enable the recovery button.

| Boundary | What the existing implementation requires |
| --- | --- |
| Host authorization | A separately authorized root operator arms a bounded DS3-only session for one freshly identified, connected and unbound controller. This happens before the UI can offer recovery. |
| App authorization | LS2 checks the PadMan sender. The broker separately checks the client process UID, GID and jail identity. The DS3-only build accepts the protected service-owned retail jail with the configured ownership checks. |
| User confirmation | Prepare issues a token. Confirm requires that token and acknowledgement that generic driver matching covers the Bluetooth model until restart. The target is rechecked and the attempt reserved once per boot. |
| Physical acceptance | The broker must observe a fresh button press after activation. RetroArch stick and button response, reconnect and three separate boots still need hardware acceptance. |

The missing piece for the desired TV-only workflow is an approved way for
the host to grant a temporary session after startup. The current app can
consume such a session but cannot grant itself that authority. A future
host integration would need an explicitly approved provisioning and
authorization mechanism, retain the existing target and peer checks, and
pass genuine app-to-broker physical acceptance. Boot-persistent driver
registration is unnecessary. The execution limitation is recorded under
Starting evidence and limits. This review used the repository and IPK only.

### Stock TV authorization check

LG's published webOS TV 4.x Luna API list exposes no app-facing grant for
temporary HID driver registration or a privileged recovery helper. The
Developer Mode app's session and Key Server authorize development access.
LG's BLE GATT permission flow applies to later TVs and a different Bluetooth
profile. [TV API compatibility](https://webostv.developer.lge.com/develop/references/luna-service-introduction)
and [Developer Mode guide](https://webostv.developer.lge.com/develop/getting-started/developer-mode-app).

In the 05.50.70 root filesystem, the devmode API permission manifest lists
getDevMode, getPassphrase and setDevMode. The bluetooth2 manifest lists HID
status in bluetooth.query and the internal setReport method in bluetooth.manage.
Those entries identify service operations. They supply no owner-facing grant
to bind hid-generic or arm PadMan's broker. We found no documented LG
authorization flow covering both steps on this TV.

## Verification classification follow-up

The read-only post-activation verifier distinguishes a successful inventory
scan showing a missing, different or ambiguous candidate from a scan
failure or unconfirmed Bluetooth status. The former invalidates the
identity; the latter ends verification as input unverified. Neither can
produce READY, permit an additional mutation, or release the boot ledger.
The existing preparation, binding, activation and authorization conditions
are unchanged. Hardware acceptance remains pending.

### Installed-library confirmation

Read-only TV inspection now confirms SHA-256 equality for both the installed
MediaTek SIL and Bluetooth library against the saved 05.50.70 firmware;
both paths are mapped in the same running process. The DS3 remains unbound
with empty native inventory. See [probe analysis](ds3-bluetooth-probe.md)
for exact hashes and limitations. This is stronger diagnostic evidence,
not recovery acceptance. The host authorization blocker remains unchanged.

## Activation-only and reconnect extension (2026-12-02)

The confirmation deadline now accounts for the bounded sequence of Bluetooth
service calls: 4.5 seconds in the broker, 5 seconds in the client and 5.5 seconds
in the service. Other commands keep their previous deadlines. No additional
mutation retries are introduced.

An independently operator-armed, already-generic-bound controller can now
use a controller-specific activation-only transaction even when other distinct
DS3 candidates are connected. The UI identifies the authorized target and
distinguishes activation from model-wide registration. Both transactions
retain confirmation, exact identity and fresh button-press verification.
The one-model binding reservation per boot is unchanged. An additional
per-connection reservation is consumed before activation; restarting the
broker cannot refund it. A genuinely new HID instance can have its own
reservation. Duplicate identities, target replacement and unexpected binding
changes are rejected. Multiple unbound candidates are still not eligible
for model-wide registration. Whether reconnects actually bind to generic
automatically must be verified on the TV.

This is an offline extension, not a physical compatibility result. The host
authorization requirement remains unchanged, and the current SSH endpoint
refused a read-only connection attempt. No TV mutation, firmware change,
pairing write or deployment was performed. USB initial pairing and clone
compatibility are still pending independent hardware validation.

## Fresh-boot reproduction and application deployment (2026-12-02)

The TV returned online at a different DHCP address; its SSH ED25519 host
key matched the previously recorded identity. Before pressing PS there
were no HID devices. Pressing PS on the original Sony controller without
a USB cable created `0005:054C:0268.0001`. The kernel logged a joystick
and hidraw registration at uptime 147.33 s, then Sony probe error -5 at
152.36 s. The instance remained connected but unbound, with no controller
in `/proc/bus/input/devices`. Bluetooth bonding survived the restart;
USB re-pairing was unnecessary for this controller.

Installed the updated ordinary IPK via the existing appInstallService
development endpoint (status 30). The transferred package SHA-256 was
`cf50bc5752f3c77110fc60de6509a23e0a98292388821289006b9254640cd9af`.
Installed DS3 status parser and broker client hashes matched the local
build; service health returned API 16. The uploaded installer was removed.
The older ares-cli failed under Node 24 (util.isDate) and Node 22 (remote
exec); the native app installer completed successfully. The controller
remained unbound after the update. No driver, pairing, privilege, or
firmware change was made. Host recovery authorization and physical input
verification remain outstanding.

## Automatic activation helper (2026-12-02)

The user chose boot-time root automation through the Homebrew Channel
init.d hook. `scripts/webos/gamepad-ds3-bt` registers the Bluetooth model
with hid-generic, binds unbound instances, sends F4 once per instance and
sets the player LED through hidraw. It is scoped to MTK UHID 054c:0268
instances. Cold boot, reconnect and user-confirmed input passed on the
UK6950PLB; see [ds3-bluetooth-autofix.md](ds3-bluetooth-autofix.md). This
supersedes the operator-armed pilot for everyday use. The API 16 pilot
remains as a stricter consent-gated path and is not required here.
