# Playing Micro Machines 2 on the webOS 22 TV (no root)

A practical guide for the LG 65NANO763QA (webOS 22, 7.6.0-1901). The goal
is to play the native MM2 build with mixed official controllers: a
DualShock 4 (PS4) and DualShock 3 (PS3) pads, using only Developer Mode.
It follows the acceptance plan in [webOS 22 and Developer Mode](webos22-devmode.md).

**Status:** none of this has been tested on this TV yet. The expectations
below come from LG's documentation and what we saw on the rooted
UK6950PLB. Record what actually happens in each step (see
[What to record](#what-to-record)).

## What to expect

| Controller | Connection | Expected without root | Why |
| --- | --- | --- | --- |
| Official DS4 (PS4) | Bluetooth, paired in LG settings | Works | LG documents DS4 Bluetooth pairing on webOS 22 |
| Official DS3 (PS3) | USB cable | Works | LG lists the PS3 controller for USB. A newer kernel's Sony driver should bind it normally |
| Official DS3 (PS3) | Bluetooth | Unknown | The UK6950PLB needed root: a `hid-generic` binding and the F4 activation from the [helper](ds3-bluetooth-autofix.md). webOS 22 may not need that, but it has to be tested |
| PS3-compatible clones | Any | Out of scope | See [compatibility](compatibility.md). Some clones only work over USB |

**Mixing controllers:** each pad is a separate kernel input device, and MM2
(SDL) gives each one its own player. The most likely working setup is
**the DS4 over Bluetooth plus one or more DS3s by USB cable**.

**MM2 does not need PADMAN for input.** It reads the controllers directly.
PADMAN is optional on this TV. Without root there is no DS3 helper, no
input broker and no LED fix, so PADMAN's Test input may be limited by the
app jail.

## Before you start

- On the TV: install the **Developer Mode** app from the LG Content Store,
  sign in with an LG developer account, and turn Dev Mode on. The TV
  restarts.
- On the Mac: use the current webOS CLI (`@webos-tools/cli`). The older
  `ares-cli` fails under Node 22/24 (see [Bluetooth acceptance](bluetooth-acceptance.md)).
  Register the TV and fetch its key, using the passphrase shown in the
  Developer Mode app:

  ```sh
  ares-setup-device            # add the TV: its IP, port 9922, user prisoner
  ares-novacom --device tv --getkey
  ```

- **Session expiry:** the Dev Mode session runs out unless you extend it
  in the Developer Mode app; the app shows the remaining time. When it
  expires, apps installed through Dev Mode (MM2, PADMAN) are removed until
  you reinstall them. Extend it before a play session.

## Steps

Do them in order. Steps 1–4 are all MM2 needs. They require no new code
and no PADMAN.

### 1. Install MM2 and record the TV

```sh
ares-install --device tv <mm2>.ipk
ares-launch  --device tv <mm2-app-id>
```

Write down the exact firmware version (*Settings → General → About This TV*),
not just "webOS 22".

### 2. DS4 alone (baseline)

1. *All Settings → General → External Devices → Connect Bluetooth Controller*
   (the menu names vary by firmware).
2. On the DS4, hold **SHARE + PS** until the light bar flashes, then select
   it on the TV.
3. Open MM2 and check that every control you play with responds: steering,
   accelerate, brake, menu. Then close and reopen MM2 and check again.

### 3. DS3 by USB

Plug an official DS3 into a TV USB port. Press **PS** if the LEDs keep
blinking. Check every control in MM2, then unplug and replug it while MM2
is running (hotplug).

### 4. Mixed players

With the DS4 connected, plug in one DS3, then a second one.

- Each pad must control a **different** player, with no input crossing
  between players.
- Play a full race.
- Disconnect and reconnect one pad mid-session.

Don't rely on DS3 LEDs to tell you the player number. In a native game the
LED does not decide the player index.

### 5. DS3 over Bluetooth (optional, investigation)

Only after steps 1–4 pass:

1. Unplug a DS3 that was previously paired with **this** TV over USB, or
   check whether connecting it by USB stores the TV's address.
2. Press **PS**.
3. Record whether it connects, shows up in LG settings, and gives input in
   MM2.

On the UK6950PLB the unrooted result was "connects but stays unbound, no
input". If that repeats here, the exact missing capability goes in the
compatibility table. Do not root the TV to work around it without an
explicit decision.

### 6. PADMAN (optional)

Install the development IPK last. Record which screens work in the jail:
controller list, Test input, pairing. Note the exact error text of any
failure. Missing features here do not block MM2.

## What to record

For each step, note:

- firmware version and date
- controller, connection (USB or Bluetooth) and how it was paired
- whether every gameplay control worked in MM2
- any error text, verbatim
- what happens after exiting MM2 and after a TV restart

Add the results to the 65NANO763QA row in [compatibility](compatibility.md)
and to the acceptance list in [webOS 22 and Developer Mode](webos22-devmode.md).
Keep the rooted UK6950PLB setup unchanged.

## If something fails

| Symptom | Likely cause | Try |
| --- | --- | --- |
| DS4 not in the LG pairing list | Not in pairing mode | Hold SHARE + PS until the light bar double-flashes |
| DS4 pairs but MM2 ignores it | Game started before the pad connected | Connect the pad, then restart MM2 |
| DS3 by USB shows nothing | Charge-only cable or a hub | Use a data cable straight into the TV |
| DS3 LEDs keep blinking on USB | Not activated | Press PS once while it is plugged in |
| MM2 and PADMAN disappeared | Dev Mode session expired | Extend the session, then reinstall |
