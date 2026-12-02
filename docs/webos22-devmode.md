# Unrooted webOS 22 and Developer Mode

## Target and evidence (2026-12-01)

The LG 65NANO763QA (2022 NanoCell) is a new validation target alongside
the rooted LG UK6950PLB (webOS 4.4.3) and deferred LG 55UH650V (webOS 3.x).
The owner's TV settings show webOS 22, version 7.6.0-1901. Record the exact
software/firmware version separately before testing; a webOS build string
is not itself the firmware version. Root compatibility, actual permissions,
PADMAN installation and controller behavior have not been verified on this TV.
Keep it unrooted initially to preserve a representative retail environment.

LG documents native Bluetooth gamepad pairing on webOS 22 under
`All Settings > General > External Devices > Connect Bluetooth Controller`
(menu labels and intermediate Devices submenu may vary by firmware/region).
Its documented Bluetooth examples
include DualShock 4, Xbox One S, Xbox Series X and NVIDIA SHIELD controllers.
The PlayStation 3 controller is listed for USB, not Bluetooth. DualSense,
other controllers and multiple simultaneous connections require actual
testing; absence from the list is not proof of incompatibility.

Developer Mode allows installation and testing of IPKs without root, but
does not grant unrestricted filesystem, LS2 or device access. Its session
expires unless extended. SDL-webOS documents a polling fallback for gamepad
hotplug because udev does not work inside the Developer Mode jail. This
makes native SDL input a plausible root-free path for Micro Machines 2;
it does not establish that our current IPK, PADMAN's service or every input
node is usable under the actual retail sandbox.

## Root-optional architecture (proposed)

Prefer the built-in Bluetooth service and kernel HID/input stack. Native
games should consume the normal input devices through SDL or the native
client when available; do not interpose PADMAN just to use an already
supported controller. Pairing and input delivery are separate capabilities.

| Feature | Standard (Developer Mode, no root) | Advanced (explicitly authorized root) |
| --- | --- | --- |
| Supported Bluetooth controller pairing | Prefer LG settings; test permitted Bluetooth2 operations | Same native-first path |
| Native gamepad inventory and input testing | Probe actual jail access; report denied/unavailable | Optional authenticated broker for restricted reads |
| Player assignments and mapping profiles | Local app/SDK profiles where accessible | Same; system-wide remapping is a separate future feature |
| DS3 USB host assignment and Bluetooth activation | Investigate permitted interfaces; unverified | Private guarded recovery core exists; production hardware mutation remains gated |
| Battery, LED and rumble | Probe per-controller and per-operation capability | Explicit guarded adapters only; physical support and permissions must be validated |
| System-wide virtual devices or persistent broker | Not assumed available | Separate design, authorization and acceptance; not enabled by default |

These are capability tiers, not two products or a claim that every advanced
feature is implemented. Determine availability from the genuine app/service
runtime, not OS version, mock data, SSH root access or the presence of a
device node. Do not silently elevate, start a root service, relax global
permissions, modify firmware, or treat a missing broker as an error for an
otherwise functioning standard controller. Report unsupported or denied
operations explicitly and preserve existing connections.

## DualShock 3: two independent gates

1. USB-assisted host assignment: an original DS3 stores the TV Bluetooth
   adapter address using HID feature reports rather than ordinary discovery
   pairing. Determine whether the jailed service can inspect the selected
   controller and safely perform a confirmed, verified assignment through
   an allowed interface. A host assignment is not a Bluetooth bond or proof
   of input. Preserve the existing backup and identity checks in [DS3
   protocol](ds3.md). An already correctly assigned controller can be used
   to isolate the second gate without another write.
2. Bluetooth HID readiness: determine whether the retail stack accepts the
   DS3 connection, binds a suitable driver and exposes usable input. Probe
   permitted `com.webos.service.bluetooth2` operations from the actual app
   or service. The OSE API documentation is a reference, not a retail ACL
   contract. The older rooted TV required a model/transport-scoped driver
   workaround and activation report; do not assume webOS 22 needs that
   workaround or can execute it without privilege. Require fresh physical
   button presses, not just a successful connection or neutral axis traffic.

Prefer a durable native integration: after a one-time PADMAN-assisted setup,
the TV should ideally manage connection, reconnection and disconnection
without PADMAN remaining open. Test whether a DS3 appears in the LG native
Bluetooth controller list, whether the UI can disconnect/forget it, and
whether the PS button reconnects after application exit and cold boot.
LG may filter unsupported devices from its UI even when native HID input
works. Treat UI visibility, native bond state, input readiness and persistence
as separate results. Never claim that PADMAN registration automatically
makes a controller appear in LG settings.

For a step-by-step owner guide to playing MM2 with a DS4 and DS3s on this
TV, see [Playing MM2 on webOS 22](webos22-mm2-guide.md).

## Physical acceptance sequence

1. Record model, exact firmware, webOS version, kernel/ABI and available
   runtime information using permitted diagnostics. Enable LG Developer Mode
   and install the isolated PADMAN and native MM2 development IPKs. Do not
   root or install the broker for this baseline.
2. Pair a DS4 through LG settings (SHARE + PS); verify physical buttons and
   axes in MM2 independently of PADMAN. Repeat with DS3 over USB. Record
   hotplug behavior, actual app/service inventory and input permissions.
3. Check LS2 read-only adapter/device status from the genuine sender and
   access to selected evdev/hidraw interfaces. Record exact errors rather
   than assuming a root requirement. Only test mutation through a separately
   approved, supported transaction; never bypass access controls as part
   of the standard mode.
4. Test an already assigned DS3 over Bluetooth first, if available. If
   necessary, investigate host assignment and activation under the gates
   above. Verify physical input in PADMAN and MM2, then native settings
   visibility, reconnection and forgetting with explicit consent.
5. Test two, three and four controllers independently, including mixed USB
   and Bluetooth models. Confirm distinct logical players, all gameplay
   controls, disconnect/reconnect, no cross-player input, and sustained
   gameplay. Repeat with RetroArch if a suitable Developer Mode build is
   available; its results are independent of MM2's. Verify app exit and
   TV reboot without PADMAN running where applicable.
6. Document the capability matrix with firmware, controller/transport,
   genuine sender, observed result and remaining limitations. Only consider
   a rooted comparison if a required feature is demonstrably blocked by
   normal permissions and the owner explicitly approves it. Root exploit
   availability is firmware-specific and is not a PADMAN prerequisite.

Success means supported controllers work without root or a resident PADMAN
broker, and DS3 support is either demonstrated under the same constraints or
reported as unavailable with the exact missing capability. Rooted legacy TV
support must remain intact. None of these webOS 22 tests has yet been run.

## References

- [LG: Connecting a keyboard, mouse or gamepad (webOS 22 section)](https://www.lg.com/us/support/help-library/lg-tv-how-to-connect-a-keyboard-mouse-or-gamepad-to-your-lg-tv-CT10000018-20152890341179)
- [LG: Set up a game controller](https://www.lg.com/us/support/help-library/how-to-set-up-a-game-controller-for-webos-gaming--20152528678452)
- [LG Developer Mode app](https://webostv.developer.lge.com/develop/getting-started/developer-mode-app)
- [webOS Homebrew: native gamepad access](https://www.webosbrew.org/develop/guides/native/gamepad/)
- [webOS OSE Bluetooth2 API](https://www.webosose.org/docs/reference/ls2-api/com-webos-service-bluetooth2/)
- [Existing hardware observations](compatibility.md) and [broker boundary](input-broker.md)
