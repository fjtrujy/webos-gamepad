# Development documentation

The original service debugging notes are superseded by:

- [Architecture and privilege boundaries](docs/architecture.md)
- [Local development and test matrix](docs/test-matrix.md)
- [Hardware compatibility evidence](docs/compatibility.md)
- [Bluetooth-first acceptance and recovery authorization](docs/bluetooth-acceptance.md)
- [LM18A Bluetooth Sony probe failure analysis](docs/ds3-bluetooth-probe.md)
- [Automatic Bluetooth DS3 activation and pairing](docs/ds3-bluetooth-autofix.md)
- [Unrooted webOS 22 and Developer Mode validation](docs/webos22-devmode.md)
- [Optional macOS controller diagnostics](docs/mac-diagnostics.md)
- [Roadmap and acceptance gates](PLAN.md)

Do not elevate or persist the service by default. Validate the read-only
development service under the actual TV runtime and normal permissions first.
