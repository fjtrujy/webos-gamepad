#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
output="$root/build/webos"
image=$(cat "$root/scripts/webos-image.txt")
mkdir -p "$output"

docker run --rm --platform linux/arm64 --entrypoint sh \
    -v "$root:/src:ro" -v "$output:/out" "$image" -c '
    set -eu
    cmake -S /src -B /tmp/build -DBUILD_TESTING=OFF -DGAMEPAD_REQUIRE_EVDEV=ON \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$WEBOS_SDK/share/buildroot/toolchainfile.cmake"
    cmake --build /tmp/build --parallel
    sh /src/scripts/verify-webos-elf.sh /tmp/build/gamepad-inventory
    cp /tmp/build/gamepad-inventory /out/gamepad-inventory.tmp
    chmod 755 /out/gamepad-inventory.tmp
    mv /out/gamepad-inventory.tmp /out/gamepad-inventory
    '
