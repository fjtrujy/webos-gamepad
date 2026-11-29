# Compatibility evidence

The hardware evidence below combines earlier sessions documented in PLAN.md
and read-only target inventories in M0/M2. No new physical input, pairing,
activation or deployment tests were performed. A mock result is never
hardware support.

| Device / transport | Earlier observed result | Manager support |
| --- | --- | --- |
| LG 65UK6950PLB, webOS 4.4.3 | Rooted ARMv7l, Linux 4.4.84-636.glacier.26, Chromium 53; Node 0.12.2, glibc 2.24; Bluetooth2 status calls succeed | Target; app/service not installed or executed |
| LG 55UH650V | Originally webOS 3.0 / Chromium 38 | Deferred; installed firmware unknown |
| Original DS3 / USB | Sony driver input; F2/F5 and host programming | Read-only inspection implemented, physical manager validation pending |
| Original DS3 / Bluetooth | Scoped generic driver workaround and feature report yielded native input; read-only procfs snapshot reports 054c:0268 with joystick handler | Native candidate classification verified on snapshot; activation/pairing not implemented |
| Sony-compatible DS3 / USB | Sony driver, per-instance LED | Not implemented |
| DS3 clone / USB | One clone disconnected with EPROTO | Unverified; no blanket quirk |
| XInput 045e:028e / USB | xpad enumeration | Reported USB family and generic tester; hardware validation pending |
| DS4, DualSense, Switch Pro | No current evidence | Reported-ID family classification and simulated generic tester; hardware untested |
| Xbox BT | No current evidence | Generic candidate only; USB IDs do not imply Bluetooth support |
| RetroArch and Micro Machines 2 | Two simultaneous controllers observed in prior sessions | Manager integration untested |
| Moonlight / browser Gamepad API | Browser did not expose tested DS3s | Untested for Moonlight; browser limitation observed |

Never infer a stable player index in a native app from a logical player LED.

The actual TV `LGE RCU` (0001:0001) advertises a very broad KEY bitmap.
The C parser now excludes it because there is no joystick handler or
qualifying gamepad axes. This was verified on the live read-only metadata
stream and a sanitized regression fixture. No remote event nodes were
opened. A USB controller fixture passes, but no actual USB gamepad was
present in that snapshot.

The presentation-layer family map uses exact reported native VID/PID and
bus, based on the upstream Linux
[HID IDs](https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/4dce97c6c265544342e716e62fd24bbb232590c5/drivers/hid/hid-ids.h)
and [xpad IDs](https://kernel.googlesource.com/pub/scm/linux/kernel/git/bpf/bpf/+/313c47f4fe4d07eb2969f429a66ad331fe2b3b6f/drivers/input/joystick/xpad.c).
These identifiers are not proof of authenticity, driver availability on
the old TV kernel, or advanced controller feature support. Unknown IDs
remain generic; names cannot select model-specific behavior. The mixed
mock scenario exercises four independently sampled families.
