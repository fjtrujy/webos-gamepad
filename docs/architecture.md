# Architecture

The fork retains the upstream GPL-3.0 Svelte/TypeScript application, app ID
`com.superd22.bluetoothhid`, JS service ID `com.superd22.bluetoothhid.service3`,
Vite 3 and Parcel 2. The current target is webOS 4.x / Chromium 53. webOS 3.x
and a possible SDL2 frontend are deferred.

## Baseline audit (2026-11-29)

Baseline: `alpha` at `0b3a0edeec2e1406c8da73d829d86db65f868c77`.
The dashboard filters by Bluetooth bond state; native USB devices and stale
Bluetooth cache entries are not represented. Card and discovery components call
Bluetooth2 directly. Some subscriptions/timers have no cancellation, pairing
confirmation has no UI, and connect success is not evidence of HID input.

The service is bundled with Node 0.10 as its declared target. A read-only
target inventory confirmed Node v0.12.2, ARMv7l, glibc 2.24 and
`/lib/ld-linux.so.3`. The external `webos-service` ABI and bundled service
execution remain unverified. `services.json` advertises
`inputs/list` and `inputs/get`, but decorators register `input/init`,
`input/ensure`, `input/registerWeb`, `input/list`, `web/keydown`, and a test
endpoint. The test interval and input subscriptions are not cleaned up.
The procfs parser assumes well-formed input records and `InputEvent.Keyboard`
does not model full gamepad input. Do not deploy the baseline service: its
`input/init` can remove event nodes, and `input/ensure` can change permissions.
Neither is an acceptable recovery strategy for a household TV.

## Intended boundary

The UI now talks only to the initial typed `GamepadManager` API in
`app/src/lib/management.ts`. `BluetoothGamepadManager` maps calls to an
injectable `LunaTransport`; `WebOSService` uses real Luna and `MockLuna`
implements the same transport in Vite mock mode. Production
must not silently fall back to mock data. Later a portable C core owns device
identity, capabilities and operation state; native Linux/webOS adapters own
validated hardware I/O. The existing JS service can bridge the API only after
runtime, privilege and lifecycle verification. Bluetooth bond, transport,
HID readiness, activation and recent input are distinct facts, not synonyms.

No destructive recovery, firmware changes, privileged startup, or unverified
hardware writes are needed for local development.

The initial contract is intentionally Bluetooth-only and uses addresses and
Bluetooth device records. The dashboard admits Bluetooth peripheral joystick
and gamepad class codes, rather than exposing arbitrary remote/keyboard
pairing and unpairing operations. The target's read-only Bluetooth2 status
query returned one adapter and 14 cached devices, none matching this class
filter at the time of the query. This is not a hardware support result:
controllers missing from the cache or with ambiguous classes require native
HID inventory/reconciliation before they can be managed reliably.

The UI uses stable keyed card ordering, cancellable subscriptions, bounded
discovery and pairing operations, and distinguishes pairing from HID
connection requests. Native input, USB-assisted DS3 pairing, persistence,
input events and driver readiness are not yet represented by this API.
