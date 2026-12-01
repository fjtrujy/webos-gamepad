# Physical feedback pilot — private offline contract

Status: native state machine and injected tests implemented. No physical
broker command, LS2 method, CLI, install/startup integration or UI
activation exists. Normal IPK/SDK builds explicitly keep
GAMEPAD_EXPERIMENTAL_FEEDBACK=OFF. The existing feedback/simulation
method continues to address memory fixtures only.

## Scope and ownership

The first hardware pilot deliberately selects one exact native gamepad
and one action. Rumble means a single 500 ms FF_RUMBLE pulse with both
motors at 25 percent. DS3 player LED means one player number 1–4 using
the already verified four binary channels. No caller-chosen intensity,
duration, effect ID, report, file descriptor, sysfs path, RGB write,
Bluetooth host mutation or arbitrary output command. A separate pilot
would be required for a different action or controller.

The private native feedback_pilot state machine takes a trusted clock,
a cryptographically secure nonce generator and a read-only inspector
from the future authenticated dispatcher. The Linux inspector uses a
fresh exact inventory candidate and a read-only evdev descriptor.
It checks both the sysfs input and event node device/inode pairs,
validates the live descriptor and reports only advertised rumble or a
complete legacy DS3 LED map. This is a process-local connection
fingerprint, not a persistent hardware ID or proof of authenticity.

The Linux provider opens separate owned feature handles using the
existing experimental adapter gate. Opening must not send output;
all handles must be closed if any inspection/acquisition fails.
The live inspector and physical provider have no dispatch callsite.

## Proposed dispatcher contract (not registered)

The following are logical operations, not callable LS2 endpoints or
wire commands. Reuse the exact inventory selection validator, app sender
gate, bounded broker framing and UID/GID/jail authentication. The
dispatcher must own the physical pilot, reject incompatible capture or
USB recovery work while armed, and use the enclosing broker's monotonic
shutdown deadline. Never deserialize native structs or client-supplied
time, capabilities, inode fingerprints or paths into privileged policy.

| Operation | Exact logical arguments | Native policy |
| --- | --- | --- |
| prepare | selected inventory identity, rumble or player-led, player only for LED | Read-only inspection; binds one action and issues a random 128-bit challenge, expires in at most 30 seconds. |
| arm | challenge, confirmed=true | Consumes the matching challenge before acquisition; rechecks identity before/after opening; issues a different random 128-bit session token. |
| fire | session, confirmed=true | Consumes the single action before dispatch; rechecks identity, time and owned handle; calls only the bound fixed action. |
| status | session | Reports phase, attempted, adapterAttempted, result, cleanup, quarantined and physicalVerified=false. No lease renewal. |
| cancel | challenge before arm, session afterwards | Authenticated cancellation; consumes resources and reports cleanup. Internal shutdown closes without requiring a token. |

The armed/observing lease is nonrenewable and at most five seconds from
the beginning of acquisition, also capped by consent and broker expiry.
At least one second must remain before the action; clock is checked
again at the adapter boundary. Slow inspection or acquisition cannot
renew the lease. A wrong token cannot trigger or cancel another session;
matching denied confirmation consumes the corresponding authorization.
No automatic retry, reopen, rearm or restart. The nonce callback must
use fresh randomness per issuance; a repeated challenge/session token
within one pilot is rejected. Authentication and actual user consent
are the responsibility of the future dispatcher and UI, not possession
of a token alone.

Status distinguishes logical action dispatch from entry into the
underlying output adapter. A no-op LED assignment can report success
with adapterAttempted=false. Neither result proves physical feedback.
Cleanup is null while open and a native feedback result after close.
An uncertain output or cleanup latches quarantine for the pilot's
lifetime; a new request cannot reset it. Do not silently restart a
quarantined broker. Preserve the final status for diagnostics.

## Offline evidence and limitations

Injected tests cover missing confirmation, wrong/stale tokens, nonce
failure/repetition, unsupported feature, clock expiry/regression,
identity changes before/after open and before dispatch, partial open,
slow acquisition, slow inspection, time advancing during a final check,
replay, normal rumble expiry, LED no-op, LED restore, external LED
interference, output failure, late response, cancellation and removal.
Physical pilot command names are explicitly rejected by the current
broker protocol test; the package verifier requires the unchanged LS2
manifest. None of these tests performs a physical output.

The adapter boundary check cannot interrupt a blocking kernel call or
make a sysfs multi-channel update atomic. Kernel rumble duration is a
separate finite bound; actual driver behavior is unverified. A partial
LED update, disconnect, driver interference or hardware blink can leave
an uncertain visible state. Conditional restoration concerns binary
driver brightness only. Inode matching is not a persistent identity or
a guarantee against every race. Scheduler latency and permissions on
the actual TV remain unmeasured.

## Future authorized hardware validation

1. Confirm the TV's current inventory, exact controller identity and
   real read-only capability metadata. Verify the matched experimental
   broker build, bounded lifetime and permissions without changing
   device modes or installing persistent root startup.
2. Obtain explicit authorization for the physical pilot and review the
   proposed dispatcher and consent UI. Keep regular IPK/SDK writes off.
3. Start with one controller, one feature, and no active game or
   competing feedback session. Inspect, arm and separately confirm the
   fixed action. Compare the user's physical observation with driver
   status. Never equate an accepted ioctl with a working motor.
4. Stop/cancel and verify cleanup, original LED readback, controller
   input and absence of unexpected effects. If output or cleanup is
   uncertain, stop rather than repeat.
5. Only after single-device results are understood, validate independent
   pads, disconnects, reconnects and performance on the actual TV.
   Expand the contract only with new evidence and explicit approval.

## Implemented offline rehearsal (API v12)

The previous logical operations now have a separate, simulation-only
transport: `feedback/pilot-simulation` (prepare, arm, fire, status,
cancel). This method accepts only a fixed synthetic controller and
one action, not the physical inventory identity. Its broker commands
are `--feedback-pilot-*` and can run only in the explicitly selected
`--serve-feedback-simulation` mode. The normal passive and recovery
modes reject them. The real physical command names remain absent.
The synthetic single-action pilot and the four-fixture feedback group
cannot run concurrently.

The native dispatcher invokes the same feedback_pilot state machine
using a memory-only provider, broker monotonic clock and random tokens.
It never calls the Linux feedback provider. The LS2 service validates
caller, exact fields, action, current token and phase; the transport
has no fallback. Every successful response is explicitly synthetic
and physicalVerified=false. Invalid consent is rejected before native
dispatch. The app also validates these response markers and fields.

The diagnostic screen reveals the rehearsal only after checking the
broker mode. Separate inspection, authorization and final confirmation
buttons exercise a fixed 500 ms/25% motor pulse or temporary player 2
LED. Cancel, modal exit and visibility loss request cleanup; the
nonrenewable broker lease is the fallback if a request is lost.
The browser mock models the same phases but is not physical validation.
Linux authenticated socket tests exercise the real C state machine,
separate random tokens, replay rejection, exclusivity, restoration,
pulse termination and nonrenewable expiry. The extracted IPK smoke
tests the packaged service with an injected helper.

There is still no physical dispatcher, UI activation, deployment or
hardware validation. The normal hardware-write compile gate remains OFF.
