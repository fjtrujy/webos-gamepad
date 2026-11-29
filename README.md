# WebOS Bluetooth HID

WebOS App to pair with a Bluetooth HID (mouse, keyboard, gamepad...)

![Index](./screenshots/index.jpg)
![Pairing a device](./screenshots/pair.jpg)

Currently in alpha. Curious minds can start testing the app by downloading the IPK from [Github releases](https://github.com/Superd22/webos-gamepad/releases) before the initial release on the homebrew channel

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
The development IPK is not yet safe to install: legacy service recovery
endpoints must be replaced and hardware compatibility validated first.

## Features

- [x] Pair new devices
  - [x] Direct pairing
  - [ ] Confirmation code/passkey
- [x] Find your currently paired devices
- [x] Unpair devices
- [x] Connect to a paired devices
- [x] Disconnect from a paired device
- [~] HID can be used in natives app listing inputs (moonlight, retroarch...)
  - [ ] Gamepads sometimes work sometimes don't
- [ ] HID can be used in all apps (including web apps)
