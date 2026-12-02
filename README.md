# webOS Gamepad Manager (development)

Development fork of [Superd22/webos-gamepad](https://github.com/Superd22/webos-gamepad),
licensed under GPL-3.0. The aim is a reliable TV-first controller manager.

![Index](./screenshots/index.jpg)
![Pairing a device](./screenshots/pair.jpg)

The screenshots above are from the upstream alpha. The upstream releases
remain separate from this development fork.

## Fork development

This fork is evolving the upstream app into a TV-first gamepad manager.
For local development on a modern computer:

```sh
npm ci
npm run dev:mock
npm run check
npm test
npm run test:e2e
```

The mock mode does not contact a TV. See [test matrix](docs/test-matrix.md),
[architecture](docs/architecture.md), and [compatibility](docs/compatibility.md).
For the planned root-optional deployment on newer retail TVs, see
[webOS 22 and Developer Mode](docs/webos22-devmode.md), and the
[MM2 owner guide](docs/webos22-mm2-guide.md) for playing with mixed DS4/DS3 controllers.
The development IPK has a separate app/service ID, and the original unsafe
recovery endpoints have been removed. Actual TV installation, Luna access,
Chromium 53 execution and controller acceptance tests are still pending.

## Development IPK

GitHub Actions' **Build and test gamepad manager** workflow runs host
tests and produces an artifact named `webos-gamepad-ipk-<commit>`, containing
the IPK, native SDK, separate experimental passive broker, SHA256SUMS,
BUILD_COMMIT and BUILD_TOOLS. It does not publish releases. The broker is
not installed by the IPK; see [broker pilot](docs/input-broker.md).

On a Docker-capable ARM64 host, reproduce the committed-HEAD artifact locally:

```sh
npm run package:ci
```

Or build the current working tree using host Node and the Docker ARM SDK:

```sh
npm ci
npm run package
```

The first command writes to `build/ci/<commit>/`; the second writes to
`dist/com.fjtrujy.webosgamepad_1.0.0_all.ipk`. Verify and test the
development package before any deployment. The existing upstream installation
is not replaced by this ID.

## Current implementation

- Bluetooth discovery, pairing confirmation, connect/disconnect and forget:
  verified against the local mock, not yet validated on the target TV.
- Read-only USB and Bluetooth gamepad candidate inventory: C tests and
  real TV metadata snapshot verified; on-TV service execution pending.
- Native input tester, controller capabilities, logical player profiles,
  button/axis mapping and calibration: implemented with local regression
  coverage; physical validation varies by controller.
- Explicit XInput USB recovery for the verified clone fingerprint:
  standalone physical recovery demonstrated; production API/UI locally
  tested. No automatic activation or global permission changes. See
  [XInput initialization](docs/xinput-initialization.md).
- DS3 Bluetooth on rooted LG TVs: automatic activation helper started at
  boot (Homebrew Channel). Press PS and play; player LEDs are set. Verified
  on the UK6950PLB. See [Bluetooth DS3 auto-activation](docs/ds3-bluetooth-autofix.md).
  New official pads pair by plugging them into the TV once with USB; a
  macOS tool covers other pads.
- Remaining DS3 activation and USB host assignment UI: diagnostic/simulated
  workflows; production hardware-writing paths remain gated.

See [PLAN.md](PLAN.md) for milestones and acceptance gates.

Development artifact directories are published only after the staging
build passes package and checksum verification. Re-running the build for
the same commit reuses the already verified output. If an older incomplete
output exists, move it aside explicitly before rebuilding. To verify a
local or downloaded artifact directory against a known source commit:

```sh
sh scripts/verify-ci-artifacts.sh path/to/artifacts EXPECTED_FULL_GIT_COMMIT
```

This checks consistency and integrity, not a cryptographic signature of
the artifact producer. Do not deploy untrusted downloads.
