# Experimental XInput clone initialization

## Evidence and scope

The tested compatible controller presents DS3 HID 054c:0268 on macOS
and XInput 045e:028e on the primary TV, even with the same data cable.
The TV uses xpad. Two authorized vendor/interface IN transfers returned
20 bytes; one coordinated post-query capture yielded real controller
input (1279 evdev records in 95 seconds). A subsequent fresh connection
and matched 95-second before/after experiment using the new guarded
diagnostic yielded 0 versus 543 records, with no change of USB instance
or driver. See compatibility.md and test-matrix.md for exact counts,
negative baselines and interruptions. This supports the quirk on the
tested clone, not all devices reporting the same VID/PID. It is not a
USB identity mode switch.

## Native development interface

`gamepad/xinput_init.h` defines a portable fingerprint predicate and
one-shot transaction with injected I/O. It requires the complete
66-byte USB descriptor, reported manufacturer Sony, product Controller,
revision 0110, USB bus, VID/PID and xpad binding. These are compatibility
evidence, not proof of authenticity. A confirmed attempt checks the
selected instance before the transfer, consumes the attempt before I/O,
and checks it again afterward. A short response, timeout or lost device
is uncertain, never an invitation to retry automatically.

`GAMEPAD_BUILD_XINPUT_DIAGNOSTIC=ON` builds an experimental Linux-only
`gamepad-xinput-diagnostic`. It is not installed with the SDK or bundled
in the IPK. It derives the USB parent from fresh procfs/event selection,
verifies sysfs and the owned event FD, validates the USB node and reads
its descriptor before issuing the fixed request. There is no interface
claim, driver detachment, arbitrary USB control API, reset or persistent
configuration. The default invocation only inspects the fingerprint:

```sh
gamepad-xinput-diagnostic eventN
```

After a confirmed physical passive baseline and explicit permission, a
single diagnostic invocation can request the live-mode initialization:

```sh
gamepad-xinput-diagnostic eventN --initialize-once
```

Use the fresh event node, never assume eventN is stable. The fixed
transfer is USBDEVFS_CONTROL (c1/01/0100/0000/20, timeout 2000 ms).
The USB FD is opened read/write as required by usbfs; the transfer is
IN but may change the live device mode. The event FD is read-only.
The response payload is discarded. Exit success establishes only that
the transfer completed with the expected length on the selected instance.
Observe actual input afterward. The diagnostic and inventory helper now
share `gamepad/xinput_session.h` and a Linux adapter. They verify the full
inventory identity, sysfs USB inode, current USB device number, event FD
and usbfs descriptor. A boot-scoped instance token binds consent to that
selection. Inspection opens the USB FD read/write to check permissions,
but sends no vendor request and creates no attempt marker.

A confirmed activation reserves an empty marker before the transfer, in
a private mode-0700 UID-specific directory under root-owned sticky tmpfs.
Root uses `/tmp` with strict runtime validation; legacy unprivileged callers
use `/dev/shm`. A legacy root ledger blocks activation rather than allowing
a duplicate attempt after migration. The key includes boot ID, bus/device and sysfs device/inode.
Atomic exclusive creation and a bounded directory lock prevent duplicate
transfers across subprocess or service restarts. At most 128 markers are
allowed; errors fail closed. No attempt markers are written to persistent
storage or removed automatically while the TV is running. The markers
are volatile and disappear on reboot. Never use an insecure parent or
fallback to another directory. Do not copy a diagnostic to a TV without authorization; remove
the temporary executable after use.

## UI workflow and production boundary

The production dashboard offers **Recover USB input** for a reported USB
045e:028e revision 0110 candidate. The same real UI is exercised using
the `xinput-inactive` mock transport. It inspects the full fingerprint,
observes 16 short windows (gaps are not monitored), asks the user to
confirm physical actuation, then separately confirms one initialization
attempt. It rechecks selection, fingerprint, capabilities and fresh
quiet input before the request, skips already-active devices, and
observes up to 20 post-query windows.
No loss or changed capabilities count as verified input. A consumed or
uncertain attempt is never automatically retried. Cancellation prevents
late UI updates and further queries; it cannot undo a completed transfer.

The ordinary input tester remains passive. API v7 exposes only two new
manager-sender-gated methods, `xinput/inspect` and `xinput/initialize`.
There is no arbitrary control-transfer endpoint. The service accepts
one pending exact inspection for 60 seconds, and a quiet observation
within five seconds; loss/activity invalidates consent. The activation
payload requires the instance token and two explicit confirmation flags.
Consent is consumed before spawning the helper, independently of the
native volatile attempt marker. A successful response means a transfer,
not proven input. The UI verifies observed changes on the same instance.
The development transport now routes XInput exclusively to the explicitly
recovery-enabled native broker, which owns independent monotonic consent,
verifies native observations and rechecks quiet input before transfer.
See [input broker](input-broker.md). Default passive mode rejects recovery.

The root-level physical experiment succeeded with the earlier standalone
diagnostic. The refactored adapter, service and production UI have passed
local tests and package verification. The earlier API v7 was installed on
the TV: actual LS2 UID and jail block device access. The latest broker/client
candidate has not been installed. The primary TV has root-owned mode-0600
USB nodes; `/dev/shm` was nonsticky and `/tmp` sticky on the latest observed
boot. Revalidate at runtime. No chmod, global permission changes or automatic
privileged fallback. Physical deployment requires explicit approval.
Never select the quirk by VID/PID alone or force a PS3 driver onto XInput.

## Local verification

Portable fingerprint tests reject each single-byte descriptor mutation,
short descriptors, mismatched strings, driver, transport and revision.
Transaction tests cover missing confirmation, changed selection, short
responses, removal and consumed attempts. The workflow tests cover
unconfirmed baseline, already-active input, duplicate selection,
fingerprint rejection, cancellation, capability changes, reordered
controls, concurrent requests and no automatic retry. Linux CI builds
the optional diagnostic and tests its help/argument-rejection paths.
The earlier diagnostic passed the matched physical TV experiment. All
temporary copies were removed and independently verified absent. The
shared production adapter passed 21 Linux ASan/UBSan tests (including
ledger reservation/reopen/locking/symlink/capacity/permissions), 17 macOS
native tests, 84 contract tests and 33 browser tests. Type checking,
six ARM ELF compatibility checks and extracted IPK service smoke tests
passed. The production app/service has not been installed or validated
on this TV.
