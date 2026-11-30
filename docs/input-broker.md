# Privileged native input broker (experimental)

The installed webOS 4 service can read procfs inventory but cannot see the
physical event/USB nodes or sysfs device metadata. Its dedicated unprivileged
UID cannot open those nodes outside its jail either. A small opt-in C broker
outside the jail can mediate selected gamepad operations without widening
access to the kernel device filesystem.

## Passive pilot

Build with `GAMEPAD_BUILD_BROKER=ON` on Linux or the pinned ARM webOS SDK.
The binary is deliberately excluded from the application IPK and SDK install.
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
and peer root inode. Clients also check root peer credentials. The pilot name
is random, not an authorization secret. Root must specify the observed
service identity at startup; never assume it survives reinstallation.
The probe mode enters only the specific service jail, drops supplementary
privileges and UID/GID, and calls the client without executing any commands.
It is an approximation of the service's execution environment, not proof
that the real LS2 service can reach the broker. Network namespaces and
actual jail constraints still require on-TV verification.

Local Linux container tests with CAP_SYS_PTRACE confirmed matching jailed
credentials receive inventory, while root outside the jail, mismatched UID,
mismatched GID and the same UID/GID outside the jail are denied. A subsequent
valid request succeeded. The protocol unit test covers truncated, oversized
and forbidden operations. The broker is a development pilot, not a fully
hardened or automatically started privileged service. Before persistent use,
review process identity lifetime, resource bounds, startup, service lifecycle,
rate limiting and broker-side consent; keep all arbitrary USB and shell
operations out. Current host/jail /dev/shm is nonsticky, so activation ledger
storage must be revalidated rather than weakening checks.

No persistent startup or privileged policy change is included. On the TV,
use a root-private temporary directory and a checksum-verified ARM build;
run only for a bounded diagnostic and remove the binary afterward. No broad
mounts, chmod of input nodes, driver changes or USB initialization in this
pilot. Actual LS2 integration and activation remain separate milestones.
