#!/bin/sh
# Build only; no deployment, device writes or privileged startup.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
output="$root/build/ds3-bt-pilot"
image=$(cat "$root/scripts/webos-image.txt")
mkdir -p "$output"
docker run --rm --platform linux/arm64 --entrypoint sh \
    -v "$root:/src:ro" -v "$output:/out" "$image" -c '
    set -eu
    cmake -S /src -B /tmp/build -DBUILD_TESTING=OFF -DGAMEPAD_REQUIRE_EVDEV=ON \
        -DGAMEPAD_BUILD_WEBOS_DS3_PILOT=ON -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$WEBOS_SDK/share/buildroot/toolchainfile.cmake"
    cmake --build /tmp/build --target gamepad-ds3-bt-pilot gamepad-ds3-bt-broker --parallel
    for binary in gamepad-ds3-bt-pilot gamepad-ds3-bt-broker; do
        sh /src/scripts/verify-webos-elf.sh "/tmp/build/$binary" --allow-webos-ds3-pilot
        cp "/tmp/build/$binary" "/out/$binary.tmp"
        chmod 755 "/out/$binary.tmp"
        mv "/out/$binary.tmp" "/out/$binary"
    done
    cd /out
    sha256sum gamepad-ds3-bt-pilot gamepad-ds3-bt-broker > SHA256SUMS
    sha256sum -c SHA256SUMS
    '
