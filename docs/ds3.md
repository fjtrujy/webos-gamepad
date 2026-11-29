# DualShock 3 cable-pairing protocol

References: BlueZ 5.81
[plugins/sixaxis.c](https://kernel.googlesource.com/pub/scm/bluetooth/bluez.git/+/refs/tags/5.81/plugins/sixaxis.c)
and the earlier target observations recorded in PLAN.md.

The portable C codec uses report-ID-inclusive HID buffers and network/display
address order. F2 identity is at offset 4; F5 previous host at offset 2.
F5 host assignment sets the report selector and copies the six-byte address.
The previously observed Bluetooth activation feature is exposed as a pure
encoding function, not transmitted by the service.

The transaction takes injected I/O. Prepare reads identity and previous host
without mutation; confirm rechecks both, requires a durable backup from its
adapter, rechecks following backup, makes one write, and verifies read-back.
Failures or ambiguous outcomes never cause blind retries or automatic writes
to restore a different host. An unchanged target is a no-op. A prepared plan
is consumed after a confirmed attempt.

Only fake I/O is implemented/tested for pairing at present. The production
adapter must bind to a verified USB HID instance, validate supported report
behavior, handle clone uncertainty, persist backups safely, and verify adapter
selection and actual LS2/runtime before enabling writes. No global Bluetooth
security relaxation or generic driver workaround is included. This is not a
hardware support claim or an operational pairing endpoint.
