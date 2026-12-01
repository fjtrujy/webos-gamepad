# DualShock 3 cable-pairing protocol

References: BlueZ 5.81
[plugins/sixaxis.c](https://kernel.googlesource.com/pub/scm/bluetooth/bluez.git/+/refs/tags/5.81/plugins/sixaxis.c)
and the earlier target observations recorded in PLAN.md.

The portable C codec uses report-ID-inclusive HID buffers and network/display
address order. F2 identity is at offset 4; F5 previous host at offset 2.
F5 host assignment sets the report selector and copies the six-byte address.
The previously observed Bluetooth activation feature is exposed as a pure
encoding function, not transmitted by the service.

The transaction takes injected I/O. Prepare reads identity and previous host
without mutation; confirm rechecks both, requires a durable backup from its
adapter, rechecks following backup, makes one write, and verifies read-back.
Failures or ambiguous outcomes never cause blind retries or automatic writes
to restore a different host. An unchanged target is a no-op. A prepared plan
is consumed after a confirmed attempt.

Only fake I/O is implemented/tested for pairing writes at present. The
read-only Linux adapter starts with a fresh inventory-matched USB
054c:0268 input device, derives the exact kernel HID parent, requires its
Sony driver binding and a unique matching hidraw class entry, then opens
that node read-only. It checks the character device number, sysfs link
and raw HID bus/vendor/product before both F2 and F5 reads. It never uses
HIDIOCSFEATURE, accepts a caller-selected hidraw path, or treats the
reported address as proof of authenticity. The manager-only ds3/inspect
endpoint and UI report the identity and current host, with writeEnabled
always false. Physical USB inspection and LS2 permission tests are pending.

Although USB inspection sends no feature writes, GET_REPORT F2 can
change the controller's live USB input mode. The controlled macOS
experiment found no input after a fresh reconnect during confirmed
button presses, then obtained input after F2 alone. No automatic
activation is added to the TV: the kernel already delivered input
for the tested DS3. Start with passive testing and do not infer an
inactive controller solely from a neutral snapshot or absent actuation.
The manager explains this distinction before USB inspection.

After inspection, the manager can observe an existing Bluetooth connection
for up to 30 seconds. Disconnect the selected USB controller and press PS
only if its stored host is already the TV. The manager does not write a host
or start Bluetooth discovery. It waits for the selected USB instance to
disappear and a non-conflicting DS3 native Bluetooth candidate with the
same reported identity to appear. Cancellation, timeout and app visibility
stop polling; actual button delivery must still be checked in the tester.
Before starting, the manager compares the stored host with the sole
reported powered Bluetooth adapter from `adapter/getStatus` and repeats
the comparison while observing. An unavailable, malformed, ambiguous or
different adapter prevents this guided flow. The status shape follows
[webOS OSE Bluetooth2 documentation](https://www.webosose.org/docs/reference/ls2-api/com-webos-service-bluetooth2/#adaptergetstatus);
the exact retail-TV response still requires validation.

A future production write adapter must validate supported report
behavior, handle clone uncertainty, persist backups safely, and verify adapter
selection and actual LS2/runtime before enabling writes. No global Bluetooth
security relaxation or generic driver workaround is included. This is not a
hardware support claim or an operational pairing endpoint.

The native backup library implements the storage portion independently of
hardware. A 26-byte record contains a version marker, controller identity,
previous host (including zero), intended host and CRC-32. Decoding validates
the record but never creates a prepared transaction. A POSIX adapter accepts
an already opened directory FD, requires owner-only permissions, uses
exclusive 0600 file creation without symlinks, then syncs the file and
directory. A duplicate or incomplete backup blocks the operation rather than
overwriting evidence. CRC is corruption detection, not authentication.
The deployment-specific private directory and recovery UI are not wired
to the production service. Host fixtures test round-trip, corruption,
permission failure, symlink rejection, and no-overwrite behavior.

Offline activation workflow uses an injected transport and explicit
confirmation. Before transmitting the known report, it checks the exact
Bluetooth candidate, conflicts, initial state and fresh inventory. After
one attempt it samples up to eight times and distinguishes changed input
from an uncertain command, no input changes, cancellation or identity/
capability change. No automatic write retry or real transport is provided.
Only the mock app exposes the simulation; production excludes its UI.

The C transaction library also supports explicit restoration from a
validated backup record via `gp_ds3_prepare_restore`. It re-inspects
the selected controller and accepts only the recorded target host or
the already-restored previous host. A different controller/third host
rejects the plan. Blank, broadcast or self-host backups are evidence
only, not writable targets. Restoration uses the same confirmed
transaction, creates a new backup of the current host and verifies
readback. Already restored is a confirmed no-op. No automatic rollback
or retry is attempted after uncertainty. An injected feature-report
fixture tests the complete pairing/restore round-trip and failure
paths; physical USB report behavior and restoration UI remain pending.

The offline Bluetooth activation contract now requires a fresh button press
following the baseline, rather than any changed axis value. The December 1
hardware failure produced neutral stick jitter and sensor traffic even when
RetroArch could not respond. Every post-command sample is revalidated against
fresh inventory; a held button, release alone, axis centering, or sensor
movement cannot establish readiness. A bounded snapshot check can miss brief
presses, so the future live adapter should use a loss-aware event stream.

## Private retail Bluetooth recovery core

The December 1 recovery is represented by a private C transaction, not a
production command. The Linux read-only scanner discovers the exact retail
MTK UHID subtree before an evdev device exists, including an unbound driver.
It accepts only the observed Bluetooth DS3 HID ID, MTK name, bounded instance
name, valid physical/unique address pair (display order or byte-reversed),
and stable sysfs device/inode and driver metadata. Any matching but malformed
or inaccessible entry fails the complete scan; unrelated USB is not selected.
The physical address is used for Bluetooth2 correlation; the raw unique field
is preserved for kernel identity checks. This is not authentication.

The initial conservative pilot accepts exactly one matching Bluetooth HID
instance and requires a separately verified connected HID profile. A prepared
transaction expires after 30 seconds; confirmation must also acknowledge that
`hid-generic/new_id` applies to the whole Bluetooth model until reboot, not
just the selected controller. Binding and F4 activation are injected callbacks,
called at most once per transaction, with identity, cancellation, connection
and deadline checks. Uncertain results are terminal. No rollback or retry is
inferred from a failed response. A future live adapter must independently
revalidate immediately before each mutation and enforce a per-instance attempt
ledger across requests and broker lifetime. A concurrent new HID instance can
still race a kernel-wide dynamic ID registration; no atomic per-device bind
has been established on this kernel. Production mutation remains disabled.

After a successful activation command, readiness still requires a genuine
new button press within a bounded 30-second verification phase. A private
Linux adapter resolves the exact MTK primary input beneath the pinned HID
parent (including both raw addresses), opens a read-only 500 ms capture,
uses the existing per-button press counters, and revalidates the input and
HID inventories before publishing proof. A held button, release alone, axis
noise, lost events, saturation, replacement or malformed schema cannot
establish readiness. Brief presses within the capture window are retained;
presses between separate windows can be missed. The callback has no public
SDK, LS2 or broker wire exposure. Actual retail scanner/reader behaviour and
privileged recovery transport remain pending physical acceptance.

## Operator-armed retail recovery pilot (API 16, 2026-12-01)

The manager now supports a separately built, explicitly root-armed DS3-only
broker. The ordinary passive broker rejects all recovery requests. The
operator selects the exact connected unbound MTK instance at startup; only
that pinned identity can be prepared in the manager. Preparation issues a
single-use nonce and confirmation acknowledges the model-wide scope. The
broker permits a maximum 180-second lifetime, with 30-second consent and
input-verification phases. A root-owned, sticky tmpfs parent and private
0700 directory hold an atomic once-per-boot attempt marker; a failed or
uncertain operation never refunds the attempt. This is intentionally more
conservative than a per-instance ledger because the kernel registration is
model-wide. A concurrent arrival can still race the final kernel write.

The fixed native binding adapter checks the sysfs attribute and candidate
identity before a single registration write. The activation adapter verifies
the Bluetooth2 connected HID profile and selected physical address and sends
only the fixed DS3 activation report. Direct anonymous LS2 registration failed
on the retail TV (-1027); a separately selected root-operator transport using
the existing system Luna utility passed a read-only eligibility probe. It
uses fixed argument vectors, bounded output and deadlines, no shell, and no
automatic fallback or changes to LS2 security policy. The probe exposed only
inspection. The full privileged broker's physical writes have not been tested.

Build the opt-in executables using `sh scripts/build-webos-ds3-pilot.sh`.
The script verifies ARM EABI5, retail library dependencies, glibc <= 2.24,
and checksums in `build/ds3-bt-pilot`. Neither privileged executable is
installed by the standard IPK. API 16 adds the manager-only `ds3/recovery`
method with prepare/confirm/verify/cancel actions. Only an armed broker can
advertise recovery availability; confirmation is never automatically retried.
A fresh button-press event after activation is required for readiness and the
manager reloads the actual inventory after proof. Cancelling stops the session,
not changes already made. Real TV activation and genuine UI physical proof
remain an explicitly authorized acceptance step; no persistent startup,
permission changes, pairing writes or multi-controller recovery are enabled.

## Provisional MTK Bluetooth mapping and logical identity

The recorded recovered retail MTK input (Bluetooth 054c:0268 revision 0100,
name `MTK HID`) has all 16 legacy button codes 288..303 and exactly 28 axes
0,1,2,5,40..63 with range 0..255 and flat 15. Both the C SDK and TypeScript
manager now offer a distinct explicit provisional mapping for this complete
signature, reusing the legacy button vocabulary and four stick axes 0,1,2,5.
This is a suggested preview, not verified per-button physical association;
pressure, motion and analog trigger roles remain unmapped. Other signatures
are rejected rather than silently treated as the USB layout.

For the exact MTK UHID primary path and model, logical controller grouping
uses the reported physical Bluetooth address only if the raw unique bytes
match in display or reverse order. Raw kernel identity remains unchanged
for input operations. Duplicate instances stay ambiguous. Logical player
reservations can use the physical address; existing WGP-PAD and calibration
keys still require the raw unique address. Reversed-address devices use
explicit anonymous session mappings until a versioned identity/profile
migration has been designed; no older saved profile is silently migrated.

Temporary multiplayer mapping previews are discarded after capture loss
(including already-resynchronized snapshots), counter saturation or a
capture-mode change. A new clean capture is required before reapplying a
preview. These changes are offline-validated; individual physical controls
and actual UI on the retail TV remain acceptance work.

## Isolated USB F2 diagnostic (2026-12-01)

The original DS3 reproduced zero HID reports and zero evdev events on two
separate MStar USB hosts, including confirmed X-button and left-stick
actuation on the first. Both USB interfaces remained configured and active;
the Sony driver registered 16 buttons and 27 axes, all axes initially zero.

The optional `GAMEPAD_BUILD_DS3_USB_DIAGNOSTIC` target builds
`gamepad-ds3-usb-f2`, a standalone operator diagnostic, not installed or
exposed through the manager service. It requires the complete selected
inventory identity and explicit `--confirmed-f2`, reuses the exact Sony
hidraw parent/driver and raw-info checks, and independently revalidates the
inventory before and after the single GET_REPORT. It reports length, errno,
validity and instance continuity, without publishing the returned address.
No F5, SET_REPORT, automatic retry or persistent change is performed.
The query may change the live USB reporting mode; an accepted response is
not input proof. The operator must bound runtime and verify actual input.

The user-authorized single probe on the retail TV returned 18 bytes,
errno 0, valid identity and unchanged USB instance 0003:054C:0268.000F.
The ARM binary was checksum-verified and compatible with the retail ABI.
A subsequent remote raw/evdev capture request was blocked by the execution
safety check and was not retried. Post-query physical input is therefore
unverified. The next acceptance step is normal controller use in the TV
application or RetroArch, without reconnecting the USB cable. The precise
cause of intermittent initialization and repeatability remain unresolved.

Follow-up: the user pressed PS after the isolated F2 query and confirmed
that RetroArch's menu still did not respond. F2 alone is therefore not a
verified recovery on this TV. No post-query raw input trace is available;
RetroArch failure does not by itself establish whether Linux input resumed.
An independent Gamepad Manager input-tester check is needed before more
initialization experiments. Upstream hid-sony source documents a second F5
GET_REPORT and a conditional output step for compatible controllers, plus
initial output deferral until first USB input in newer versions. Reference:
https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux.git/+/bbf992775faa66d6c94097c2be9a0d254681a419/drivers/hid/hid-sony.c
This is not the verified LG vendor source. Do not replay the output step,
change pairing or assume clone-specific behavior applies to the original.

Real manager acceptance after F2: the user opened Test input and received
`[12] Controller changed or disconnected`. Read-only host inspection found
that the same USB .000F instance still existed, with event6 and the original
sysfs path. The installed host helper returned all 16 buttons released and
all 27 axes zero. The actual retail service jail exposes procfs inventory
but neither /dev/input nor /sys. Thus the UI error is explained by missing
local input paths, independently of the USB reporting problem. Snapshot and
observation dispatch now report an explicit environment error (13) if the
selected inventory row exists but the fixed input directories are absent.
Identity checks and broker authorization are unchanged. No mounts,
permissions, driver changes or additional feature queries were performed.

### Isolated F5 follow-up

The optional standalone diagnostic also accepts `--confirmed-f5` with the
same exact inventory selection. It sends one eight-byte F5 GET_REPORT,
reports transfer status and `validHostFormat`, and discards all report
contents. It does not repeat F2 or perform interrupt output. The upstream
Sony initialization reference cited above uses an F5 query before its
conditional output step; it specifically excludes SHANWAN controllers from
that output due to sustained rumble behavior. This is not proof of LG's
implementation, nor of the requirements of this original DS3.

On the unchanged retail USB .000F instance, the explicit F5 query returned
8 bytes with errno 0 and sameInstance=true, but validHostFormat=false.
Since the decoder requires exactly eight bytes and a leading F5 report ID,
this is a format mismatch, not a USB transport failure. It does not prove
that stored pairing data is corrupt. No raw address was logged or used.
The host snapshot immediately afterward remained readable with 16 released
buttons and 27 zero-valued axes; LED 1 was selected and temporary diagnostic
files were verified absent. No interrupt output, SET_REPORT, pairing,
driver, permission, or permanent configuration changes were performed.
Do not replay an unknown response byte or broaden the host-address parser
without protocol evidence. A successful transfer does not prove resumed
input; deliberate post-query actuation and exact LG source remain pending.

User confirmed RetroArch still did not respond after the isolated F5 query
and PS press. Stop the individual feature-report experiments. The TV's
read-only board query identifies `LM18A_DVB_EU` / `lm18a`; its kernel is
`4.4.84-636.glacier.26` ARMv7, compiled with GCC 6.2.0 on 2025-04-29.
`/proc/config.gz` is unavailable. The exact LG vendor source is still
missing. Search LG's official TV open-source catalogue for UK6950PLB
firmware 05.50.70, or a verified matching LM18A package from UK6300PLB:
https://opensource.lge.com/product/list?ctgr=005&subCtgr=006
Community work on USB network drivers reports the same kernel and SoC
on 65UK6300PLB; this is a source-location lead, not DS3 evidence:
https://github.com/ohmybahgosh/LG-USB-2-ETH0/issues/43
Compare vendor drivers/hid/hid-sony.c, drivers/hid/usbhid/hid-core.c and
relevant MStar host-controller changes with upstream before proposing
another initialization experiment. Do not assume newer upstream Sony
behavior is present in the shipping kernel. No more feature requests or
hardware configuration changes were made.
