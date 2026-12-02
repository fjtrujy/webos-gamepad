# Bluetooth DS3 probe on LM18A firmware 05.50.70

On firmware 05.50.70 the Sony driver requests F4 activation through UHID, but LG’s MediaTek Bluetooth event reader drops that request type. The kernel waits for a reply and can fail probe with -EIO. A later probe avoids the creation-time lock dependency but still encounters the same userspace dispatch limit.

## Shipping kernel evidence

The 65UK6950PLB update contains a kernel image identified as Linux 4.4.84-636.glacier.26. The SHA-256 of kernel.pak is e109623c5a8f10ccd4c2e18adac91abedb6d430d142a5ae5f94a489333e79718. Addresses below are virtual addresses in the ARM image reconstructed using its own kallsyms. [LG model support and firmware download](https://www.lg.com/uk/support/product-support/cs-65UK6950PLB.AEK/)

| Shipping instruction or data | Interpretation |
| --- | --- |
| sony_probe at 0x804fc894 tests mask 0x404 | The Bluetooth Sixaxis quirk (bit 2) selects the operational-report branch. |
| 0x804fcbd0 loads the pointer to 0x8085a1bc | The literal bytes are F4 42 03 00 00. The driver duplicates five bytes and uses the first byte as the report ID. |
| 0x804fcc0c calls the low-level callback | Arguments are the HID device, ID F4, buffer, length 5, feature report (2), and SET_REPORT (9). The callback pointer at uhid_hid_driver + 0x20 resolves to uhid_hid_raw_request at 0x804f86ac. |
| 0x804f8740 constructs event type 13 and 0x804f8784 calls the report waiter | UHID queues SET_REPORT and waits for the corresponding reply. An error reply maps to -EIO at 0x804f87a4. Timeout can also produce -EIO. |
| 0x804fcc10 saves the result and 0x804fcc54 branches on a negative value | A transport failure takes Sony probe cleanup. A successful transfer continues to later driver initialization. |

## Why probe timing matters

During creation, uhid_char_write takes the per-device mutex at 0x804f7edc. uhid_dev_create2 calls hid_add_device directly at 0x804f7cbc. When Sony probes inline here, userspace cannot complete the reply write through the same mutex until creation returns. The archived instance 0005:054C:0268.0002 logged Sony input/hidraw registration at 744.148431 seconds and probe failure -5 at 749.181041 seconds, a gap of 5.032610 seconds. That is one observed failure. The log does not include F4 traffic.

After creation returns, an independently initiated probe has no enclosing UHID creation write. The SET_REPORT path takes a separate report mutex at 0x804f876c. The reply path takes the UHID device mutex and reaches uhid_report_wake_up at 0x804f80b0. A matching reply can therefore wake the probe. Disconnecting and reconnecting would create a new instance and could repeat the original ordering.

The open question is whether LG's active Bluetooth process handles this kernel-originated request and returns a matching successful reply before the deadline. A missing, late, mismatched or negative reply could still fail the probe. Earlier gameplay after generic binding and a Bluetooth2 F4 request demonstrates controller response through that service path. It does not establish that the UHID request/reply path works. No later Sony probe, physical input or gameplay was tested in this investigation.

## Shipping MediaTek Bluetooth userspace

The 05.50.70 root filesystem contains the MediaTek Bluetooth SIL
`/usr/lib/bluetooth-sils/libmtk.so.1.0.0`, which references
`libbluetooth.default.so` and `open_bluetooth_stack`. The latter library
contains the HID host poll thread, the /dev/uhid device path and the event
reader. Its ELF build ID is `87ea065f3da3c1ad1a27323ec33549ae6f0c5a55`
and its SHA-256 is `25c40a918b413192eb545d34cff991bd070f1d0ab27448811e535096f8ef77aa`.
The addresses in this section are Thumb instruction addresses relative to
the userspace library image.

| Evidence | Consequence for F4 |
| --- | --- |
| The poll thread calls the UHID reader at 0xa28ac (target 0xa2320). The reader loads the event type at 0xa247c, subtracts 2 and branches to 0xa2692 if the unsigned result exceeds 8. | Only event types 2 through 10 can enter the jump table. Kernel UHID_SET_REPORT is type 13, including when its report ID is F4. |
| At 0xa2692 the default arm checks logging verbosity. At high verbosity it logs “Invalid event from uhid-dev: %u”. Both paths reach 0xa26be and return zero. | The reader consumes the event. It does not inspect the report number, forward the five bytes, or construct a UHID_SET_REPORT_REPLY (type 14) with the kernel transaction ID. Zero is the reader's local return value. |
| The kernel SET_REPORT waiter requires a reply matching both the expected event type and request ID. The userspace dispatch bound is independent of the creation state. | After creation, removing the mutex dependency permits a reply in principle, but this shipping reader drops the request. With the device still running and no other responder, the kernel waiter expires. |

This narrows the earlier post-creation hypothesis. A later Sony probe on
the same unbound device is expected to encounter the unanswered F4
request again. The generic-binding plus Bluetooth2 activation session
exercised a different request path. Its success is consistent with the
controller accepting F4 even though this UHID bridge drops event 13.

These are static findings from the firmware. The archived 5.032610-second
interval is consistent with an unanswered request. It does not show
whether the poll thread consumed that particular event or logged the
default branch. No live reprobe or recovery was performed.

## Second observed probe failure, 2026-12-02

After the user pressed PS with USB disconnected, the TV kernel log recorded
the following events for Bluetooth HID instance `0005:054C:0268.0002`.
Times are monotonic seconds from each capture's kernel log.

| Event | Earlier archived capture | Current capture |
| --- | ---: | ---: |
| MTK HID input6 registered | 744.146845 | 651.824121 |
| Sony reported the Bluetooth joystick | 744.148431 | 651.827148 |
| Sony probe failed with error -5 (EIO) | 749.181041 | 656.852225 |
| Sony registration message to failure | 5.032610 s | 5.025077 s |

The current interval was 7.533 ms shorter. Both captures show a failure just
over five seconds after the same Sony registration message. They are distinct
events despite the reused instance suffix. The timing supports the UHID
report-timeout diagnosis. Neither log records the F4 transaction itself.
The TV was inspected read-only.
