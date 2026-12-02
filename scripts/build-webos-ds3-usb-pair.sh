#!/bin/sh
# Build only the standalone ARM USB DS3 pairing tool for the TV helper.
# No deployment or device access. Output: build/ds3-usb-pair/.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
output="$root/build/ds3-usb-pair"
image=$(cat "$root/scripts/webos-image.txt")
mkdir -p "$output"
docker run --rm --platform linux/arm64 --entrypoint sh \
    -v "$root:/src:ro" -v "$output:/out" "$image" -c '
    set -eu
    cmake -S /src -B /tmp/build -DBUILD_TESTING=OFF -DGAMEPAD_REQUIRE_EVDEV=ON \
        -DGAMEPAD_BUILD_DS3_USB_PAIR=ON -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$WEBOS_SDK/share/buildroot/toolchainfile.cmake"
    cmake --build /tmp/build --target gamepad-ds3-usb-pair --parallel
    sh /src/scripts/verify-webos-elf.sh /tmp/build/gamepad-ds3-usb-pair
    cp /tmp/build/gamepad-ds3-usb-pair /out/gamepad-ds3-usb-pair.tmp
    chmod 755 /out/gamepad-ds3-usb-pair.tmp
    mv /out/gamepad-ds3-usb-pair.tmp /out/gamepad-ds3-usb-pair
    cd /out && sha256sum gamepad-ds3-usb-pair > SHA256SUMS && sha256sum -c SHA256SUMS
    '
