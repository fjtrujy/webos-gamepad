# Privileged native input broker (experimental)

The installed webOS 4 service can read procfs inventory but cannot see the
physical event/USB nodes or sysfs device metadata. Its dedicated unprivileged
UID cannot open those nodes outside its jail either. A small opt-in C broker
outside the jail can mediate selected gamepad operations without widening
access to the kernel device filesystem.

## Passive pilot

Build with `GAMEPAD_BUILD_BROKER=ON` on Linux or the pinned ARM webOS SDK.
The privileged `gamepad-broker` binary is deliberately excluded from the
application IPK and SDK install. The separate `gamepad-broker-client` binary
contains only the unprivileged client, with no server, chroot, credential
changing or native dispatcher code. It is included in the application IPK.
The server shares the existing native inventory dispatcher; it does not spawn shell
commands or subprocesses to handle requests. The protocol is a four-byte
big-endian length and NUL-delimited fixed operation arguments; the response
is length-prefixed JSON. Default `--serve` accepts only inventory, snapshot,
observation and capabilities. Recovery requests are explicitly rejected in
this mode. DS3 inspection remains local in both modes. The dispatcher
still verifies a fresh inventory-classified controller and its actual event FD.

The root server uses a temporary Linux abstract Unix socket, a bounded
request (2048 bytes), response (256 KiB), I/O deadlines, single request per
connection and finite lifetime (maximum 180 seconds). It pins the exact
service jail inode under root-controlled ancestors and checks the kernel's SO_PEERCRED UID/GID/PID
and peer root inode, again after receiving the request. Clients also check
root peer credentials. The packaged client uses the fixed versioned abstract
socket name `wgp-pilot-7767700000000001`; the name is not an authorization
secret. Root must specify the observed
service identity at startup; never assume it survives reinstallation.
The probe mode enters only the specific service jail, drops supplementary
privileges and UID/GID, and calls the client without executing any commands.
It is an approximation of the service's execution environment, not proof
that the real LS2 service can reach the broker. Network namespaces and
actual jail constraints still require on-TV verification.

Local Linux container tests with CAP_SYS_PTRACE confirmed matching jailed
credentials receive inventory, while root outside the jail, mismatched UID,
mismatched GID and the same UID/GID outside the jail are denied. A subsequent
valid request succeeded. The actual separately built client also ran inside
a disposable chroot without device nodes or procfs. A stale selection
returned the expected error; activation was rejected. The protocol and wire
tests cover truncated/oversized frames, absent listener, bounded timeout,
forbidden operations and non-root listener impersonation. The broker is a
development pilot, not a fully
hardened or automatically started privileged service. Before persistent use,
review process identity lifetime, resource bounds, startup, service lifecycle,
rate limiting and production lifecycle; keep all arbitrary USB and shell
operations out. Current host/jail /dev/shm is nonsticky, so activation ledger
storage must be revalidated rather than weakening checks.

On rooted TVs the Bluetooth DS3 helper can now supervise the passive
`--serve` mode at boot (see [DS3 Bluetooth autofix](ds3-bluetooth-autofix.md)).
The broker itself is unchanged: same 180 s lifetime, same jail and peer
checks. The helper only restarts it.

The pilot itself includes no persistent startup or privileged policy change. On the TV,
use a root-private temporary directory and a checksum-verified ARM build;
run only for a bounded diagnostic and remove the binary afterward. No broad
mounts, chmod of input nodes, driver changes or USB initialization in this
pilot. The LS2 transport is integrated in the development IPK: snapshots,
observations and capabilities try the broker first. Only the explicit
no-listener exit status 3 falls back to the existing unprivileged helper;
authentication, protocol and timeout errors do not fall back. Inventory
and DS3 inspection stay on the local helper. XInput recovery uses only the
broker, with no local fallback. The extracted-IPK smoke test
checks successful broker routing, missing-listener fallback, fail-closed
errors and absence of the privileged server from the IPK. CI packages the
broker separately with a SHA-256 entry. Local regression: 23/23 Linux
ASan/UBSan, 87/87 contracts, 33/33 browser tests, zero Svelte errors/warnings,
eight ARM ABI checks and package verification passed. Actual on-TV LS2
connectivity and physical events remain pending.

## Explicit recovery mode (offline implementation)

The operator must separately choose `--serve-recovery`; default `--serve`
remains passive. No startup or deployment automation is introduced. The
recovery protocol permits only exact XInput inspection and activation
arguments with explicit confirmation and actuation flags. No caller-supplied
observations, arbitrary requests, or shell commands are accepted.

The broker independently owns one pending selection. It inspects the full
native fingerprint, compares the kernel instance before and after each
native observation, uses monotonic inspection/quiet-window expiration
(60 s / 5 s), rejects activity, held buttons, loss, changed capabilities or
identity, and consumes consent before any transfer. It independently takes
one more observation immediately before activation. A failed or ambiguous
request cannot automatically replay the consumed attempt. The native adapter
still checks the actual device and reserves an attempt before the fixed IN
query. The client cannot prove physical actuation; the two flags remain
explicit user confirmations enforced by LS2 and required by the broker.

Root now uses a canonical private attempt ledger under `/tmp`, only if the
parent is root-owned sticky tmpfs. Non-root legacy diagnostics retain the
strict `/dev/shm` path. A legacy root ledger is a migration blocker rather
than an opportunity to repeat an attempt. No insecure parent fallback,
permission change, or persistent storage is allowed. The latest TV boot
showed sticky `/tmp`, but the runtime check remains mandatory.

Typed recovery fixtures exercise success, ambiguous result, replay, loss,
late activity, identity change, missing consent and expiry. Disposable
chroot tests confirm that passive mode rejects even well-formed recovery
requests and recovery mode rejects a missing selection. The positive USB
transfer is simulated only; real broker USB and LS2 access are unverified.
The latest UI, broker and ledger have not been deployed to the TV.

## Readiness and lifecycle checks

Protocol v2 adds `--status`, exposing only broker mode, protocol version
and bounded remaining pilot lifetime. API v8 `broker/status` requires
the manager's LS2 sender. An explicit missing-listener exit is reported
as absent; authentication, protocol, timeout and executable failures
remain unavailable errors, not an invitation to start a root process.
The diagnostic screen offers an on-demand check, and diagnostic exports
include only mode/version, not process identity, socket names or paths.
Readiness is a transport check, not proof of actual controller input.

Disposable Linux tests now verify duplicate-start rejection, stop,
restart, natural expiry, and 225 requests from groups of two, three
and four simultaneous authenticated clients (25 requests each). Distinct
stale selections always return their expected error, not another device's
data. No physical input was generated. CI runs the wire and chroot tests
inside an isolated Ubuntu container, with a read-only source mount.
The server remains single-request-at-a-time, with bounded lifetime;
continuous multi-controller event delivery and persistent privileged
startup are not implemented by these checks.

## Simultaneous capture windows (API v9)

The app's four-player tester can explicitly switch from sequential snapshots
 to simultaneous native 500 ms capture windows. `input/capture` accepts one
 to four unique numbered selections; the broker reselects every full identity,
 opens all readers transactionally and polls them together. Rotating bounded
 pumps preserve independent player state and count committed frames and button
 transitions, including a press and release between UI samples. Loss is counted
 and a resynchronization establishes a fresh baseline without inventing
 transitions. Disconnected/lost slots never return stale snapshots. Final
 inventory reconciliation rejects replacement or ambiguous instances. The
 request bound is now 4096 bytes / 42 argv entries, with the same framed
 protocol v2 and additive capture operation. Capture never falls back to
 sequential reads, and clears pending recovery consent. Use matched IPK and
 broker builds. Each capture has its own readers; gaps between windows are
 unmonitored, and opening/draining initial readers is not atomic across pads.

The positive event path is tested with injected readers, including 1.8 million
 synthetic frames across 2/3/4 players, short presses, loss/resync, disconnect,
 counter saturation and transactional cleanup. Linux socket tests verify
 rejection of stale identities and duplicate slots. No real multi-controller
 capture or persistent stream has been executed on the TV.

## Persistent capture sessions (API v10)

The optional persistent tester mode starts one broker-owned capture for one
to four exact player identities. The server generates an opaque 128-bit
random token. `capture/start`, `capture/read` and `capture/stop` use the
dedicated LS2 app sender and the original selection. Reads return cumulative
counters and renew a five-second monotonic lease. No device is reopened
between reads; stopping, expiry, server exit and failed response delivery
close all owned readers. The UI stops explicitly on modal close or visibility
loss and does not automatically restart a failed session. Selections are
locked while running. The broker still has a maximum 180-second pilot
lifetime, independent of the capture lease.

The single-threaded broker waits on the control socket and all live input
descriptors together, and pumps only the ready players in rotating order.
It performs a complete sweep and reconciles inventory and jail identity
every 250 ms. If a reader has reported input loss, a separate 10 ms recovery
timer pumps only lost readers even when their descriptors have no queued
events. The timer disappears after resynchronization or disconnection.
This avoids deliberately unmonitored intervals
between UI calls, but does not guarantee lossless capture or real-time
deadlines. Other native sampling and recovery commands are rejected while
the session owns its readers; broker status remains available. Counter
saturation, loss and disconnect are reported explicitly. A service restart
loses the LS2 token and the unrenewed broker lease expires. No session or
root startup configuration is persistent across broker restarts.

The positive session tests use injected readers and verify accumulated
short presses, stable open counts, wrong tokens, expiry, restart, clock
regression and cleanup. The disposable jail socket test rejects stale
selections and unissued tokens; the packaged LS2 smoke uses a fake helper.
Real persistent evdev capture through the broker, CPU and latency on webOS
remain unverified. No physical deployment has taken place.

## Native feedback simulation lab (API v11)

The explicit `--serve-feedback-simulation` mode is mutually exclusive with
passive capture and USB recovery. It accepts status and a bounded synthetic
feedback protocol only. No physical input selection, device path, report,
force-feedback ioctl, or LED sysfs write is accepted by this mode. The root
pilot remains temporary (maximum 180 seconds) and requires the same jail,
UID/GID, and client authentication. The ordinary passive and recovery modes
reject all feedback simulation commands.

A broker-owned lab session has four fixed memory fixtures: slots 1 and 2
have LED and rumble capabilities, slot 3 has rumble only, slot 4 neither.
The 128-bit random token protects a single renewable five-second lease.
Each slot has its own native feedback safety session. Confirmed pulses
expire independently, LED assignments cannot duplicate a player number,
and removing a fixture consumes its session. Explicit stop, lease expiry,
broker shutdown and failed response delivery clear the fixture state.
The UI never automatically reopens a failed session.

The caller-gated `feedback/simulation` LS2 method validates the exact
command-specific fields, token, ranges and confirmation and accepts only
responses marked `simulation:true`. No fallback to the inventory helper.
The diagnostic screen exposes the lab only after an authenticated status
reports `feedback-simulation`. The browser fixture tests that UI, and the
Linux chroot wire test exercises the real broker and client, including
mode isolation, pulse expiry, disconnect, token rejection and lease expiry.
The lab does not connect the previously compiled experimental hardware
adapters to IPC. Their compile-time gate remains OFF for production builds;
actual controller capabilities and physical feedback are still unverified.

## Shared feedback resource ownership

The synthetic broker lab now exercises `feedback_group`, a private native
resource manager independent of the adapter implementation. Up to four
selected instances may each own separate rumble and LED handles. The
manager rejects duplicate events, sysfs identities, shared input parents,
nonempty physical identifiers and nonempty unique identifiers before
opening resources. Providers copy any identity needed after open, and
must never send output during open. All requested resources must be
acquired and revalidated or the complete transaction is unwound, including
partially returned handles. The explicit consent and opaque lease remain
mandatory; the dispatcher authenticates and advances time before commands.

Each feature retains its own safety session and is retired independently
on identity loss or uncertain output. Cleanup finishes the safety session
and closes the provider handle exactly once, including when another
feature fails. A failed restoration remains visible as an uncertain cleanup
result. LED reservations are session-local; uncertain previous or target
assignments are not reused until a fresh session. They are not a guarantee
of globally unique physical LED patterns. No automatic reopen or retry.
The lease uses the same five-second monotonic limit as the lab; a future
physical dispatcher must refresh the clock after potentially slow opens
and before output, and report cleanup uncertainty explicitly.

The private `linux_feedback_provider` composes the existing pinned FF and
DS3 LED adapters with this resource manager. This provider is compiled and
its default-off and invalid-selection gates are tested, but no broker IPC
command selects it. Only the memory-backed provider is used by the lab.
No physical feedback route or startup automation is enabled. Fault-injected
native tests cover all eight acquisition positions, both complete and
partial acquisition failures (16 cases), late identity change, shared HID
parent rejection, isolated stop/LED failures, token rejection, expiry and
cleanup. The real Linux broker/client socket lab continues to exercise the
same group policy with synthetic devices.

LS2 inventory fan-out: at most eight authorized, validated inventory
requests (including the initiator) can share one in-flight native scan.
No result is cached after completion. Unrelated requests retain the
existing busy rejection; observation, capture, recovery and feedback
operations are never shared. Failure reaches every waiter; a cancelled
recipient cannot prevent delivery to the others. The service validates
and normalizes all inventory rows and button/axis snapshot fields at
the boundary (including fixed observations) using the same ordered
code/range rules as capture. Unsolicited helper fields are discarded.

Persistent capture history is validated by the same portable module in
the service and UI: exact slot set, monotonic counters and deltas bounded
by the actual known button count, unchanged capability schema (including
after loss), terminal disconnection, and state changes accounted for by
changed frames or a new loss baseline. Without intervening loss, the
parity of button transitions must match the net button state difference.
Saturation relaxes only the checks dependent on the saturated counter.
Keep previous validated state only for verification, never replay it as a
new response. Transport failure or malformed history disables further
reads/lease renewals; retain token only for explicit stop. A native GONE
response clears the token. No retry or implicit session start.

The capture-endurance regression uses real nonblocking pipes with the
portable event pump, multiplayer manager, readiness scheduler and lease
implementation. Fixed seed, 1,500 sessions of 2/3/4 readers, 96,000 steps,
235,175 delivered frames, 17,345 injected losses, 3,506 disconnections,
12,000 valid renewals, 88 intentionally failed starts and 4,587 reader
opens matched by closes. Checks descriptor closure, independent reference
counts/state after every step, old tokens, HUP, inventory removal, explicit
stop, expiry and clock regression. Host-only synthetic stress, not real
controller or whole LS2/broker lifetime performance.

### Explicit auxiliary observation (API 13)

`input/motion` and `input/touch` accept only the standard exact primary
controller selection, and only the four supported PlayStation model IDs.
The LS2 sender must be the manager app; subscriptions, child paths,
extra arguments and caller-selected durations are rejected. Only the
authenticated broker accepts `--observe-motion` and `--observe-touch`;
absence, errors or an older broker do not trigger a local fallback.
The broker's synthetic-feedback mode and active persistent gamepad
capture exclude these commands; observation clears any prior USB
recovery consent. A fresh scoped auxiliary reader is opened for each
short independent window (four poll/pump iterations, at most four 50ms
waits and 1024 records), then closed. No continuous sensor stream or
background recording through LS2. Raw driver motion units and current
active touch coordinates are visible only in the explicit observation;
inactive positions, kernel tracking IDs, event paths and metadata are
not returned. Loss counts are notifications, not a count of lost frames.
A missing or incompatible baseline fails closed. The service and app
share the same strict response validator and reconstruct the allowed
fields. A response is ignored when the capability screen is closed or
hidden. No sensor samples are stored in profiles or diagnostic reports.
Physical support and actual LS2 permissions on TV are not yet verified.

### Per-button edge counters (additive)

Capture player records can include `buttonEdges`, an ordered array of
`[linuxButtonCode, presses, releases]` for the complete opening button
schema, including zero counts. The extension applies to window and
persistent responses, including compact-v1. Counts saturate at uint32;
loss and disconnection retain counts but do not expose a stale snapshot.
Only transitions between observed complete frames are counted. No edges
are reconstructed on resynchronization, and a kernel loss may hide input.
Older brokers can omit the extension, which is displayed as unavailable,
not as zero. Once present (or absent), support and schema must remain
stable throughout a persistent session. Both service and frontend check
exact schema, bounds, aggregate consistency, monotonic deltas and edge
direction when no loss or relevant saturation prevents that check.

### Passive Bluetooth DS3 binding diagnosis (API 14)

The manager-only `ds3/recoveryStatus` endpoint sends one fixed, argument-free
`--ds3-bt-scan` request through the authenticated broker. The broker scans the
retail MTK UHID subtree even when no evdev joystick exists. It returns up to
eight validated instances, physical addresses and driver states (unbound,
generic, Sony, other), with `writeEnabled:false`. The shared service/client
parser rejects malformed or duplicated instances and does not forward private
kernel metadata. Duplicate physical addresses are retained as ambiguous
observations. No local fallback, subscription, caller-selected address/path,
activation, driver mutation, pairing or background scan is available. The
endpoint is excluded from synthetic feedback mode and cannot interrupt an
active persistent capture. Older broker versions report the operation as
unavailable rather than a false empty inventory. The manager exposes this as
an explicit foreground action in Native input inventory; refresh, hide or
exit discards the diagnostic. Binding is not proof of working input.

### Retail service-owned jail acceptance (2026-12-01)

The LG UK6950PLB creates the actual service jail with mode 0755, UID 5904
and GID 5000; its four ancestors are root-owned mode 0755. The previous
broker refused this layout even with a valid socket name. The passive
pilot now permits either a root-owned jail or the exact configured
service-owned jail. Every fixed path component must be a real directory,
all ancestors must be root-owned, and group/world-writable components are
rejected. The final inode, filesystem, owner, group and mode are pinned and
rechecked before dispatch, before response and during active sessions.
SO_PEERCRED UID/GID and peer root inode checks remain mandatory. Recovery
and synthetic feedback modes still require a root-owned jail; do not
change retail permissions to enable them. This is a bounded passive pilot,
not an authorization model for persistent or mutating services.

Disposable Linux chroot tests passed for the service-owned layout, wrong
owner/group, writable jail and ancestor, changed mode, outside-jail peers,
and denial of recovery mode. The checksum-verified ARM build also passed
on the actual TV with an isolated temporary socket: in-process jail probe
reported passive mode, the existing Bluetooth DS3 bound to hid-generic,
the exact native input inventory, and a 16-button/28-axis snapshot. A
500 ms capture returned ready with one frame, zero lost and zero button
transitions (no intentional actuation during that window). An outside-jail
root client and a wrong-UID jail probe were denied. The broker and its
temporary files were removed after each test. No jail chmod/chown,
installation, driver write, pairing or startup change was made.

This verifies the ARM broker's passive transport and read-only HID/evdev
operations through the actual jail's inode and UID/GID. It is not proof
of the genuine LS2 service process, packaged client or new app UI on TV:
the installed app/service still predates API 14. An explicitly authorized
development IPK upgrade and application-originated request remain needed.

### Retail LS2 method-name correction (API 15)

The API 14 CI IPK installed successfully on the primary TV and both native
binary hashes matched the archive. However, the actual webOS 4 Luna URI
parser rejected `ds3/recovery-status` with LSUriParse error -22, before
any request reached the service. The endpoint is renamed to
`ds3/recoveryStatus`; the older synthetic-only `feedback/pilot-simulation`
is likewise renamed to `feedback/pilotSimulation`. The app, manifest,
service, mock and package checks use the same names. The API version is
15 to distinguish the corrected transport from the installed API 14.
All manifest method names are checked against the conservative alphanumeric
and underscore grammar. No broker wire command or privilege policy changes.

### Genuine application acceptance (2026-12-01, API 15)

Installed the checksum-verified API 15 IPK from 6dc6716 in place on the
primary TV. Both native binaries and inventory-service.js matched the
package; health reported API 15. The corrected camelCase methods reached
the registered service and rejected unrelated callers with error 6.
With a temporary passive broker on the packaged socket, the user opened
Native input inventory and selected Inspect Bluetooth DS3 using the actual
TV application. Their screenshot confirmed the exact MTK Bluetooth HID
instance 0005:054C:0268.0002, Driver not bound, and no native gamepad
candidates. Independent read-only sysfs and dmesg checks corroborated
that the Sony probe failed with -EIO and no driver was bound. This closes
real app-to-LS2-to-broker-to-kernel acceptance for passive DS3 diagnosis,
including the pre-evdev failure condition. No mutation or new input proof
was attempted. The next milestone is a separately authorized bounded
recovery adapter; automatic startup and multiple-controller recovery are
not yet validated.
