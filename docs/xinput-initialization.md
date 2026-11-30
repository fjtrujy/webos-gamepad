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
Observe actual input afterward. The tool does not enforce a persistent
per-connection attempt limit across separate manual invocations; the
operator must not rerun it blindly. Do not copy it to a TV without
authorization. Remove every temporary copy after use.

## UI workflow and production boundary

The mock-only `xinput-inactive` scenario demonstrates the proposed
workflow: observe input, confirm physical actuation was attempted,
explicitly confirm a single request, recheck selection and fingerprint,
skip an already-active device, and observe bounded post-query windows.
No loss or changed capabilities count as verified input. A consumed or
uncertain attempt is never automatically retried. Cancellation prevents
late UI updates and further queries; it cannot undo a completed transfer.

The production tester provides passive guidance only. The LS2 service
remains API v6 and read-only; there is no XInput initialization endpoint.
The fresh physical experiment has succeeded. Before exposing a
production endpoint, validate service permissions, the explicit user
consent flow and per-instance attempt ownership in production.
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
The diagnostic passed the webOS ARM EABI5/glibc compatibility check
and the matched physical TV experiment. All temporary copies were
removed and independently verified absent. The production app/service
has not been installed or validated on this TV.
