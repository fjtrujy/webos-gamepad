# Foreground battery monitoring and Bluetooth reconnection

## Capability monitoring

The capability modal automatically reads the selected native device on
entry and every 15 seconds after the preceding sample completes. It
does not run while hidden or after the modal closes. Manual refresh and
pause/resume are available. The monitor verifies the exact selected
identity in inventory before and after each capability request. A
missing, changed or ambiguous event/sysfs identity stops the monitor
until the user reopens the screen from the dashboard. Request failure
clears values; a later successful refresh can recover transient errors.
An observation is displayed for at most 30 seconds from the beginning
of the sample, using the monotonic browser clock. Hidden or expired
readings are removed, not silently cached. No battery value is persisted.

The thresholds (critical 0–10%, low 11–20%) are UI policy, not hardware
properties. Unknown capacity remains unknown; charge status is shown
independently. The Linux reader suppresses capacity/status when an
exported instance-owned `present` attribute indicates no pack or is
malformed/unreadable/aliased. Missing `present` remains compatible with
legacy drivers. `batteryPresent` still means owned battery metadata
was found, not proof of a physically present pack. All reads are scoped
to the existing native selection and do not write to sysfs.

Freshness describes the age of a software observation, not the age of
the driver's internal battery telemetry. Identical event/path reuse
between observations cannot be fully detected with the current
inventory fields. No battery drain estimates, forced charging,
hardware activation, or inferred percentage for unsupported models.

## One foreground reconnect cycle

The controller menu offers Reconnect recovery for an unambiguous,
paired, trusted, unblocked Bluetooth gamepad not currently pairing.
The dialog is initially inert. Explicit enablement observes one
disconnection (or an already disconnected controller) for up to two
minutes; an in-progress connection is not a disconnection. The
subsequent retry policy is bounded to three attempts with delays
1/2/3 seconds, plus the time required by the Bluetooth API calls.
The original adapter, device class and transport type are pinned
from the chosen controller. Each attempt rechecks a single powered
adapter, exact Bluetooth address, paired/trusted/unblocked state,
class/transport, and fresh HID status. An observed connected status,
not a successful command reply, confirms the connection. Native
input delivery is a separate test.

Cancel, visibility loss and closing the modal invalidate the run
and cancel pending subscriptions/timers. An already dispatched
Bluetooth connection request may still finish on the TV; cancellation
does not force a disconnect. There is no background watcher, persistent
opt-in, unpairing, discovery, trust/adapter change, or DS3 activation.
Opening another cycle requires explicit user action. The manager
does not claim to control reconnections while closed.

Offline contract tests cover loss observation, cancellation, bounded
retry, device/adapter changes, missing status and stale capability
values. Browser fixtures exercise the production UI with mock battery
transitions, device removal, foreground connection and cancellation.
Retail webOS Bluetooth2 behavior, real battery update frequency and
reconnection latency remain unverified. Physical feedback IPC remains
disabled.
