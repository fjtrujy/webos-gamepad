# Automatic Bluetooth DS3 activation (rooted TVs)

Status (2026-12-02): physically accepted on the LG 65UK6950PLB (webOS 4.4.3,
LM18A 05.50.70) with an original Sony DS3: cold boot, reconnect, input and
player LED. Requires root and the Homebrew Channel.

## Why it is needed

On this firmware the Sony driver cannot finish its Bluetooth probe: it
sends the F4 activation as a UHID SET_REPORT, which the MediaTek Bluetooth
stack never answers, so probe fails with -EIO after about 5 s and the pad
stays unbound ([probe analysis](ds3-bluetooth-probe.md)). The app itself
cannot fix this: binding a driver needs root, and the app service runs as
an unprivileged jailed user.

## What the helper does

`scripts/webos/gamepad-ds3-bt` is a small busybox `sh` daemon that runs as
root. It is started at boot from the Homebrew Channel hook
`/var/lib/webosbrew/init.d/gamepad-ds3-bt` and polls every 2 s:

1. At start, it registers Bluetooth `0005 054c 0268` with `hid-generic` (a
   volatile dynamic ID that clears on reboot). New connections then bind
   immediately, with no failed 5 s Sony probe.
2. If an instance is still unbound 7 s after it appears, the helper binds
   it to `hid-generic` by name.
3. Once per HID instance it sends the DS3 F4 activation `[244,66,3,0,0]`
   to the controller's physical address through
   `bluetooth2/hid/internal/setReport`. It retries only if that call
   reports failure (at most 5 attempts; F4 is idempotent).
4. It lights the player LED. The DS3 output report 0x01 is written to the
   instance's own hidraw node. That becomes UHID_OUTPUT, which the MediaTek
   stack does forward; `setReport` with `reportType:"output"` never replies.
   Players get the lowest free number (1–4 use one LED; 5–7 use LED4 plus
   LEDs 1–3), and a slot is freed on disconnect.

5. When `gamepad-broker` is installed next to it, it keeps the passive
   [input broker](input-broker.md) (`--serve`, never recovery) available to
   the manager's service jail. The broker exits after its 180 s maximum
   lifetime, and the helper starts a new one on the next pass. It reads the
   jail's UID/GID at every start, because a reinstall can change them. A
   broker that exits within 10 s is logged and retried after 60 s. The
   helper stops the broker when it stops. Without the broker, the manager's
   Test input reports "Native input paths unavailable in service
   environment", because the retail jail hides `/dev/input`.

Scope: only `0005:054C:0268.*` instances under
`/sys/devices/virtual/misc/uhid`. Sony-bound or other-driver instances,
USB pads, the Magic Remote and other devices are never touched. There are
no pairing, firmware, permission or persistent driver changes. State and
log live in `/tmp/gamepad-ds3-bt` (mode 0700, cleared at boot).

The helper is installed to root-owned `/var/lib/webosbrew/gamepad-manager/`.
It never runs from the app's service directory, which is mode 0777 on
the TV.

## Install, inspect, remove

From the Mac (the TV must be rooted and running the Homebrew Channel):

```sh
sh scripts/deploy-ds3-bt-autofix.sh install   -i ~/.ssh/id_lgtv root@TV_IP
sh scripts/deploy-ds3-bt-autofix.sh status    -i ~/.ssh/id_lgtv root@TV_IP
sh scripts/deploy-ds3-bt-autofix.sh uninstall -i ~/.ssh/id_lgtv root@TV_IP
```

Install includes the ARM input broker when it has been built
(`sh scripts/build-webos-native.sh`). The deploy script ships it with a
SHA-256 that the installer checks before copying.

On the TV, `gamepad-ds3-bt status` lists the players, whether the input
broker is running and the recent log.
Uninstalling removes the hook and the helper; the `hid-generic`
registration clears at the next reboot.

## Pairing a new pad (once per controller)

A DS3 only connects over Bluetooth to the host address stored in it, and
that address can only be written over USB.

**On the TV (official pads):** plug the pad into a TV USB port. The helper
detects a USB `0003:054C:0268` instance bound to the `sony` driver. It
reads the TV's adapter address from `bluetooth2/adapter/getStatus` and runs
`gamepad-ds3-usb-pair`. That tool is a standalone ARM binary, libc only,
and is not in the IPK. It uses the shared transaction over hidraw
`HIDIOCGFEATURE`/`HIDIOCSFEATURE`: a backup in
`/var/lib/webosbrew/gamepad-manager/ds3-backups` (0700), one F5 write and a
readback. If the pad is already paired with this TV, nothing is written.
The result appears in the Gamepad Manager's PS3 controllers screen (root
cannot post webOS toasts). Then unplug the pad and press PS. This runs
once per plug-in. Build it with `sh scripts/build-webos-ds3-usb-pair.sh` before
`deploy-ds3-bt-autofix.sh install`.

**On macOS (also for clones that are not Sony-driver pads on the TV):**

```sh
cmake -S . -B build/mac-pair -DGAMEPAD_BUILD_MAC_DS3_PAIR=ON -DBUILD_TESTING=OFF
cmake --build build/mac-pair --target gamepad-ds3-pair-mac
./build/mac-pair/gamepad-ds3-pair-mac                               # read-only
./build/mac-pair/gamepad-ds3-pair-mac 20:3d:bd:95:ea:25 --confirm   # write
```

The write uses the shared `gp_ds3_commit` transaction: it re-reads identity
and host, saves a durable private backup in
`~/Library/Application Support/webos-gamepad/ds3-backups`, sends one F5
write and verifies it by readback.

The F5 GET reply is the raw 8-byte device payload `01 00 <host>` on both
Linux hidraw and macOS IOKit, not `f5 ...`. The shared decoder previously
rejected that real form (the earlier TV result `validHostFormat=false`).

## In the Gamepad Manager

When the helper is installed, the app shows a **PS3 controllers** button
and, on each Bluetooth DS3 card, the player number and whether the LED was
set, with an **Unlink** button. The screen lists:

- whether the helper is running, and the TV's Bluetooth address;
- connected pads: player, LED, and the last USB pairing result;
- unlinked pads, each with **Link again**.

How it works: the helper writes `/tmp/gamepad-ds3-bt-pub/status.json`
(root-owned, read-only for others) every 2 s. The app service
(`ds3/helperStatus`, `ds3/helperLink`, manager-only) validates it strictly
and treats a file older than 15 s as "not running". Unlink and relink
requests are single lines (`unlink ADDR` / `relink ADDR`) placed in
`/tmp/gamepad-ds3-bt-req`. Only the app's jail user can write that
directory (mode 0700), and the helper accepts nothing else.

Unlink means: the helper unbinds the pad now and on every later
connection, so games no longer see it, and it keeps a persistent list in
`/var/lib/webosbrew/gamepad-manager/unlinked`. Root cannot drop the
Bluetooth link on this firmware, so the screen asks the user to hold PS for
about 10 s to turn the pad off. **Link again**, or plugging the pad into
the TV over USB, removes it from the list.

## Acceptance evidence (UK6950PLB, 2026-12-02)

| Test | Result |
| --- | --- |
| Existing unbound original DS3 | Bound and activated; raw 49-byte reports stream |
| Reconnect (PS off/on) | New instance bound immediately to hid-generic; activated within 0.1 s |
| User-confirmed input | 25 s capture on the evdev node: 14 button codes, sticks ABS 0/1/2/5, pressure axes |
| Player LED via hidraw | User confirmed LED 1 solid |
| Cold reboot | Hook started the helper at uptime 59 s; PS press bound and activated in under 2 s, player 1 |
| Clone 054c:0268 rev 0100 (on the TV over USB it is xpad 045e:028e) | F5 pairing to the TV verified by readback. Over Bluetooth it never opens a HID channel (pad-initiated, pairable-mode or TV-initiated `hid/connect`). Not a working Bluetooth pad on this TV; it works over USB via [XInput recovery](xinput-initialization.md) |

| On-TV USB pairing, three official DS3s | One already paired (no write). Two previously paired to `00:19:c1:c0:0e:1d` were written and verified, then connected over Bluetooth as players 2 and 3 |
| Three simultaneous pads | User confirmed three official pads, each with a different LED and working |
| Gamepad Manager PS3 controllers screen | Players and LEDs shown for three pads; user confirmed Unlink and Link again on the TV |
| Supervised input broker | Started for jail uid 5904 gid 5000 and restarted after 181 s with no errors; user confirmed Test input works for an official Bluetooth DS3 |

LED caveat: if a pad connects before the helper starts (about 50–60 s after
boot), the Sony driver probes it first. That leaves
`HID_QUIRK_NO_OUTPUT_REPORTS_ON_INTR_EP` set on the instance, so hidraw LED
writes become UHID SET_REPORTs that fail with EIO after 5 s. Input still
works. Turning the pad off and on again gives a clean instance with its
LED. Bluetooth2 `setReport` (output or feature) and `hid/internal/sendData`
did not light LEDs, and `hid/disconnect` through luna-send had no effect.

Still pending: per-game player-number mapping, standby (Quick Start+).

Superseded pending note: (needs a second pad that
works over Bluetooth), RetroArch/MM2 gameplay confirmation with this helper,
and behaviour across TV standby (Quick Start+).

## Tests

`sh tests/webos/test-ds3-bt-autofix.sh` uses a fake sysfs tree and a fake
luna-send (scope, grace period, binding, payload, player allocation and
reuse, retry limit, USB pairing, status publishing, unlink/relink requests,
upgrade backfill, input broker start/restart/backoff, private state). The app side is covered by
`tests/ds3-helper.spec.ts` and the `ds3-helper` browser scenario
(`/?scenario=ds3-helper`). Run as root, for example
on the TV under busybox, it also covers the hidraw LED write.
