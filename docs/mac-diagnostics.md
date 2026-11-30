# macOS controller diagnostics

The optional C diagnostic uses IOKit on the development Mac, not the TV.
It requires native macOS, the system IOKit/CoreFoundation frameworks and
SDL2 development files (including a CMake SDL2 config). It is not installed
as part of the webOS SDK or IPK and does not change the Linux backend.

```sh
cmake -S . -B build/mac-diagnostic -DGAMEPAD_BUILD_MAC_DIAGNOSTICS=ON
cmake --build build/mac-diagnostic --target gamepad-mac-diagnostic
build/mac-diagnostic/gamepad-mac-diagnostic 054c 0268 90
```

If CMake cannot locate SDL2, point `CMAKE_PREFIX_PATH` at the installed
Homebrew prefix. IDs are hexadecimal; the duration is 1–120 seconds.
Exactly one matching USB joystick or gamepad is required. The tool does
not seize the device, send output or feature reports, or modify settings.
It stops on removal rather than silently switching controller instances.

The default mode aggregates HID input report IDs, lengths, report 1 byte
extrema/change counts and input element cookies/usages/ranges. It does not
save full packets or assert that all report bytes represent controls.
Opaque element values wider than CFIndex are counted with their byte
length rather than interpreted as scalar integers.
For USB 054c:0268 with the expected 49-byte report size, the diagnostic
also uses the portable `gp_ds3_decode_usb_input` decoder to report a
candidate layout count, union of pressed button bits and union of bits
that changed between reports. Bit 16 is PS. These are aggregate masks,
not an authenticity or physical control verification. First-report
timing is measured from device open, not from a known physical press;
it therefore includes initialization/setup and user response time.
Counters and ranges alone do not prove which physical control was used.
Press one control at a time for identification; leave sticks neutral
before and after the test. A lack of changes is not proof of failure if
the user did not actuate the device while connected.

For optional comparison add `--sdl`:

```sh
build/mac-diagnostic/gamepad-mac-diagnostic 054c 0268 90 --sdl
```

SDL joystick polling uses a unique matching VID/PID, not a verified
physical location correlation. Disconnect other matching controllers
before comparing. The tool requests SDL's IOKit backend with HIDAPI and
MFi disabled; SDL may manage initialization internally, so this is not
a guarantee of zero library-issued USB output. No feedback API is invoked.
The two consumers are not independent kernel drivers; their counts and
sampled extrema need not match. The default IOKit-only mode is preferable
for isolating connection instability. A nonzero exit indicates invalid
arguments, missing/ambiguous device, removal, no reports or capture error.
Even a zero exit does not prove physical control coverage.

For a DS3 that enumerates but supplies no input, the explicitly selected
`--ds3-usb-f2` mode is an experimental, one-shot USB activation probe:

```sh
build/mac-diagnostic/gamepad-mac-diagnostic 054c 0268 90 --ds3-usb-f2
```

Linux's [Sony HID driver](https://kernel.googlesource.com/pub/scm/linux/kernel/git/iommu/linux/+/refs/heads/master/drivers/hid/hid-sony.c)
documents a feature GET_REPORT F2 as part of entering operational mode.
The probe requires the USB VID/PID and 49-byte input-report size, sends
only a single GET_REPORT, and prints its status and response length, not
the controller identity. It does not send F5, SET_REPORT, feedback or
host assignment. This is intentionally separate from default passive
monitoring because the query can change the controller's live operating
mode. Do not retry automatically. It is not a full clone activation
sequence. The authorized original DS3 tests returned success and 18 bytes
from F2 and 9 bytes from F5 (`--ds3-usb-f5`). Earlier zero-report captures
were not confirmed physical actuation tests. A subsequent passive capture
on the same USB instance received 874 reports and real control changes.
The subsequent fresh-connection experiment established a stronger baseline:
120 seconds with user-confirmed physical button presses yielded zero reports;
the same connection after a single F2 query yielded 3129 valid reports and
real control changes. F2 alone was sufficient in that session. Reports began
late in the capture; exact activation latency is not established. No F5, F4
or output was sent after reconnect. Do not add further initialization unless
active testing demonstrates need, and do not assume all clones behave alike.

For the first tested clone, repeated USB enumeration was also visible
without the probe. Try a known data cable/port and verify stable enumeration
before attempting mapping or report replay. A second clone with identical
IDs and revision completed 90 seconds of physical IOKit input and a
separate 45-second idle SDL comparison. See compatibility.md for results.
