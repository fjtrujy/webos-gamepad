#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
output="$root/build/webos"
image=$(cat "$root/scripts/webos-image.txt")
mkdir -p "$output"

docker run --rm --platform linux/arm64 --entrypoint sh \
    -v "$root:/src:ro" -v "$output:/out" "$image" -c '
    set -eu
    cmake -S /src -B /tmp/build -DBUILD_TESTING=OFF -DGAMEPAD_REQUIRE_EVDEV=ON -DGAMEPAD_BUILD_EXAMPLES=ON -DGAMEPAD_BUILD_BROKER=ON -DGAMEPAD_EXPERIMENTAL_FEEDBACK=OFF \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$WEBOS_SDK/share/buildroot/toolchainfile.cmake"
    cmake --build /tmp/build --parallel
    sh /src/scripts/verify-webos-elf.sh /tmp/build/gamepad-inventory
    sh /src/scripts/verify-webos-elf.sh /tmp/build/gamepad-broker --allow-librt
    sh /src/scripts/verify-webos-elf.sh /tmp/build/gamepad-broker-client --allow-librt
    cp /tmp/build/gamepad-broker /out/gamepad-broker
    cp /tmp/build/gamepad-broker-client /out/gamepad-broker-client
    sh /src/scripts/verify-webos-elf.sh /tmp/build/gamepad-monitor --allow-librt
    sh /src/scripts/verify-webos-elf.sh /tmp/build/gamepad-aux-monitor --allow-librt
    sh /src/scripts/verify-webos-elf.sh /tmp/build/gamepad-four-player --allow-librt
    cmake --install /tmp/build --prefix /tmp/sdk
    cmake -S /tmp/sdk/share/webos-gamepad/examples -B /tmp/client \
        -DCMAKE_TOOLCHAIN_FILE="$WEBOS_SDK/share/buildroot/toolchainfile.cmake" \
        -DWebOSGamepad_DIR=/tmp/sdk/lib/cmake/WebOSGamepad
    cmake --build /tmp/client --parallel
    sh /src/scripts/verify-webos-elf.sh /tmp/client/gamepad-client-smoke --allow-librt
    sh /src/scripts/verify-webos-elf.sh /tmp/client/gamepad-monitor --allow-librt
    sh /src/scripts/verify-webos-elf.sh /tmp/client/gamepad-aux-monitor --allow-librt
    sh /src/scripts/verify-webos-elf.sh /tmp/client/gamepad-four-player --allow-librt
    tar -C /tmp/sdk -czf /out/webos-gamepad-native-sdk.tar.gz .
    cp /tmp/build/gamepad-inventory /out/gamepad-inventory.tmp
    chmod 755 /out/gamepad-inventory.tmp
    mv /out/gamepad-inventory.tmp /out/gamepad-inventory
    '
