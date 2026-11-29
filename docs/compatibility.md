# Compatibility evidence

The evidence below comes from the earlier hardware sessions documented in
PLAN.md, not from this fork's current implementation. M0 added a read-only
target inventory, but no new physical controller tests or deployment.
A mock result is never hardware support.

| Device / transport | Earlier observed result | Manager support |
| --- | --- | --- |
| LG 65UK6950PLB, webOS 4.4.3 | Rooted ARMv7l, Linux 4.4.84-636.glacier.26, Chromium 53; Node 0.12.2, glibc 2.24; Bluetooth2 status calls succeed | Target; app/service not installed or executed |
| LG 55UH650V | Originally webOS 3.0 / Chromium 38 | Deferred; installed firmware unknown |
| Original DS3 / USB | Sony driver input; F2/F5 and host programming | Not implemented |
| Original DS3 / Bluetooth | Scoped generic driver workaround and feature report yielded native input | Not implemented |
| Sony-compatible DS3 / USB | Sony driver, per-instance LED | Not implemented |
| DS3 clone / USB | One clone disconnected with EPROTO | Unverified; no blanket quirk |
| XInput 045e:028e / USB | xpad enumeration | Not implemented |
| DS4, DualSense, Xbox BT, Switch Pro | No current evidence | Untested |
| RetroArch and Micro Machines 2 | Two simultaneous controllers observed in prior sessions | Manager integration untested |
| Moonlight / browser Gamepad API | Browser did not expose tested DS3s | Untested for Moonlight; browser limitation observed |

Never infer a stable player index in a native app from a logical player LED.
