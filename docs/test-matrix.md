# Test matrix

| Layer | Planned verification | Status |
| --- | --- | --- |
| Dependencies | Clean locked install on macOS ARM64 | Pass after removing node-sass; legacy dependency warnings remain |
| UI build | Chromium 53 legacy-only entry and syntax check | Pass static inspection; actual Chromium 53 execution pending |
| JS service | Parcel build and legacy Node syntax/runtime audit | Pass ES5 parse; actual target execution pending |
| Package | Inspect IPK contents without installation | Pass |
| Local mock | Discovery, pairing, multiple pads, connect, disconnect, forget, errors and cancellation | 7/7 contract tests pass |
| Browser | Chrome navigation and management journeys | 4/4 browser tests pass |
| Native core | CMake/CTest, Linux sanitizers, ARM ABI | M2 pending |
| Target | Read-only inventory, then approved isolated hardware tests | Inventory pass; controller tests pending |

Record exact commands and observed results here. No TV deployment is permitted
until the hazardous baseline recovery commands and privileges are reviewed.

## 2026-11-29: M0 and initial M1 verification

- macOS ARM64; Node 24.19.0, npm 11.17.0. Original `npm ci --no-audit --no-fund`
  failed in node-sass 7.0.1 (NAN/V8 SetAccessor no longer present). Removing
  node-sass and retaining the existing Dart Sass 1.54.0 resolved this.
  Clean locked installation succeeded; no retained package version changed.
  Playwright 1.65.1 was subsequently added as an exact dev dependency.
- `npm run check`: originally 3 errors; after changes, 0 errors, 0 warnings,
  2 hints for intentional legacy remote keyCode usage.
- `npm test`: 7 passed. Covers discovery idempotence, distinct physical
  addresses, connect/disconnect/forget isolation, pairing versus connection,
  confirmation, cancellation/teardown, failures and empty/four-pad fixtures.
- `npm run test:e2e`: 4 passed in installed Google Chrome, launched with a
  temporary test profile. The initial run caught card focus/menu loss on
  reordering after connection changes; stable ordering and focusable busy
  controls fixed it. Tests cover end-to-end management, passkey confirmation
  and cancellation, failure/empty states, and keyboard navigation.
- `npm run package`: pass. Artifact
  `dist/com.superd22.bluetoothhid_1.0.0_all.ipk` (397 KiB).
  SHA-256 for the observed build:
  `ebb9c548c12a3e73778e12336a71597e250bf7e933db04bc15f869b122840ca0`.
  Archive inspection confirms app and service, legacy entry is selected,
  legacy JS parses as ES2016, service JS parses as ES5. No mock fixture
  strings present in legacy production bundles. This is not a guarantee of
  Chromium 53 API compatibility or bit-for-bit reproducible IPK timestamps.
- SSH read-only inventory: ARMv7l, kernel 4.4.84-636.glacier.26, Node 0.12.2,
  glibc 2.24 and ld-linux.so.3. Bluetooth2 `adapter/getStatus` and
  `device/getStatus` returned success. One adapter, 14 cached devices and
  zero matching Bluetooth gamepad class codes at that moment. No discovery,
  pairing, configuration, file writes, or deployment on the TV.

## Local development

```sh
npm ci
npm run dev:mock
npm run check
npm test
npm run test:e2e
npm run package
```

Open the Vite URL (normally http://localhost:5173). Append
`?scenario=empty`, `?scenario=four`, `?scenario=pair-error`,
`?scenario=confirm`, or `?scenario=unavailable`. The default scenario
contains two known DS3s and two discoverable controllers. All addresses
are synthetic. No actual Bluetooth radio is involved.

Browser tests use installed Google Chrome by default. Set
`PLAYWRIGHT_CHROME_CHANNEL=chromium` to use a Playwright Chromium channel
if installed. Host tools use modern Node; the target service retains its
legacy build target. Mock input events, USB devices, persistence, native
core, Linux/ARM tests and real TV browser validation remain pending.
