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
It shares the existing native inventory dispatcher; it does not spawn shell
commands or subprocesses to handle requests. The protocol is a four-byte
big-endian length and NUL-delimited fixed operation arguments; the response
is length-prefixed JSON. The broker accepts only inventory, snapshot,
observation and capabilities. Even the existing DS3 inspection and XInput
inspection/activation commands are rejected in this first phase. The dispatcher
still verifies a fresh inventory-classified controller and its actual event FD.

The root server uses a temporary Linux abstract Unix socket, a bounded
request (2048 bytes), response (256 KiB), I/O deadlines, single request per
connection and finite lifetime (maximum 180 seconds). It pins the exact
root-owned service jail inode and checks the kernel's SO_PEERCRED UID/GID/PID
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
rate limiting and broker-side consent; keep all arbitrary USB and shell
operations out. Current host/jail /dev/shm is nonsticky, so activation ledger
storage must be revalidated rather than weakening checks.

No persistent startup or privileged policy change is included. On the TV,
use a root-private temporary directory and a checksum-verified ARM build;
run only for a bounded diagnostic and remove the binary afterward. No broad
mounts, chmod of input nodes, driver changes or USB initialization in this
pilot. The LS2 transport is integrated in the development IPK: snapshots,
observations and capabilities try the broker first. Only the explicit
no-listener exit status 3 falls back to the existing unprivileged helper;
authentication, protocol and timeout errors do not fall back. Inventory
and the existing USB inspection/activation endpoints stay on the local
helper, with no privileged USB forwarding. The extracted-IPK smoke test
checks successful broker routing, missing-listener fallback, fail-closed
errors and absence of the privileged server from the IPK. CI packages the
broker separately with a SHA-256 entry. Local regression: 23/23 Linux
ASan/UBSan, 87/87 contracts, 33/33 browser tests, zero Svelte errors/warnings,
eight ARM ABI checks and package verification passed. Actual on-TV LS2
connectivity, physical events and broker-side USB activation remain pending.
