# Development documentation

The original service debugging notes are superseded by:

- [Architecture and privilege boundaries](docs/architecture.md)
- [Local development and test matrix](docs/test-matrix.md)
- [Hardware compatibility evidence](docs/compatibility.md)
- [Optional macOS controller diagnostics](docs/mac-diagnostics.md)
- [Roadmap and acceptance gates](PLAN.md)

Do not elevate or persist the service by default. Validate the read-only
development service under the actual TV runtime and normal permissions first.
