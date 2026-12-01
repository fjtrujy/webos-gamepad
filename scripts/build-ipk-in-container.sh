#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
image=$(cat "$root/scripts/webos-image.txt")
commit=$(git -C "$root" rev-parse HEAD)
output="$root/build/ci/$commit"
mkdir -p "$root/build/ci"
lock="$root/build/ci/.lock-$commit"
mkdir "$lock" || { echo "Build already active (or stale lock): $lock" >&2; exit 1; }
archive=
stage=
cleanup() {
    [ -z "$archive" ] || rm -f "$archive"
    [ -z "$stage" ] || rm -rf "$stage"
    rmdir "$lock"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
if [ -e "$output" ] || [ -L "$output" ]; then
    if sh "$root/scripts/verify-ci-artifacts.sh" "$output" "$commit"; then
        printf 'Reusing verified immutable artifacts: %s\n' "$output"
        exit 0
    fi
    echo "Existing artifacts are incomplete or invalid; move them aside before rebuilding: $output" >&2
    exit 1
fi
stage=$(mktemp -d "$root/build/ci/.stage-$commit.XXXXXX")
archive=$(mktemp "${TMPDIR:-/tmp}/webos-gamepad.XXXXXX")
git -C "$root" archive "$commit" > "$archive"

# Build an immutable committed snapshot; no host node_modules or credentials.
docker run --rm -i --platform linux/arm64 --entrypoint sh \
    -e BUILD_COMMIT="$commit" -e BUILD_IMAGE="$image" \
    -v "$stage:/out" "$image" -c '
    set -eu
    mkdir -p /tmp/project
    cd /tmp/project
    tar -xf -
    npm ci --no-audit --no-fund
    npm run check
    npm test
    cmake -S . -B /tmp/native -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug
    cmake --build /tmp/native --parallel
    ctest --test-dir /tmp/native --output-on-failure
    cmake -S . -B /tmp/arm -DBUILD_TESTING=OFF -DGAMEPAD_REQUIRE_EVDEV=ON -DGAMEPAD_BUILD_EXAMPLES=ON -DGAMEPAD_BUILD_BROKER=ON -DGAMEPAD_EXPERIMENTAL_FEEDBACK=OFF -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$WEBOS_SDK/share/buildroot/toolchainfile.cmake"
    cmake --build /tmp/arm --parallel
    sh scripts/verify-webos-elf.sh /tmp/arm/gamepad-inventory
    sh scripts/verify-webos-elf.sh /tmp/arm/gamepad-broker --allow-librt
    sh scripts/verify-webos-elf.sh /tmp/arm/gamepad-broker-client --allow-librt
    cp /tmp/arm/gamepad-broker /out/gamepad-broker
    sh scripts/verify-webos-elf.sh /tmp/arm/gamepad-monitor --allow-librt
    sh scripts/verify-webos-elf.sh /tmp/arm/gamepad-aux-monitor --allow-librt
    sh scripts/verify-webos-elf.sh /tmp/arm/gamepad-multiplayer-monitor --allow-librt
    sh scripts/verify-webos-elf.sh /tmp/arm/gamepad-four-player --allow-librt
    cmake --install /tmp/arm --prefix /tmp/sdk
    cmake -S /tmp/sdk/share/webos-gamepad/examples -B /tmp/client \
        -DCMAKE_TOOLCHAIN_FILE="$WEBOS_SDK/share/buildroot/toolchainfile.cmake" \
        -DWebOSGamepad_DIR=/tmp/sdk/lib/cmake/WebOSGamepad
    cmake --build /tmp/client --parallel
    sh scripts/verify-webos-elf.sh /tmp/client/gamepad-client-smoke --allow-librt
    sh scripts/verify-webos-elf.sh /tmp/client/gamepad-monitor --allow-librt
    sh scripts/verify-webos-elf.sh /tmp/client/gamepad-aux-monitor --allow-librt
    sh scripts/verify-webos-elf.sh /tmp/client/gamepad-multiplayer-monitor --allow-librt
    sh scripts/verify-webos-elf.sh /tmp/client/gamepad-four-player --allow-librt
    tar -C /tmp/sdk -czf /out/webos-gamepad-native-sdk.tar.gz .
    WEBOS_NATIVE_BINARY=/tmp/arm/gamepad-inventory WEBOS_BROKER_CLIENT_BINARY=/tmp/arm/gamepad-broker-client npm run package
    ipk=$(node -p "const a=require(\"./dist/app/appinfo.json\"); a.id+\"_\"+a.version+\"_all.ipk\"")
    cp "dist/$ipk" "/out/$ipk"
    printf "%s\n" "$BUILD_COMMIT" > /out/BUILD_COMMIT
    {
        printf "image=%s\n" "$BUILD_IMAGE"
        printf "node=%s\n" "$(node -v)"
        printf "npm=%s\n" "$(npm -v)"
        arm-webos-linux-gnueabi-gcc --version | head -1
    } > /out/BUILD_TOOLS
    cd /out
    sha256sum "$ipk" webos-gamepad-native-sdk.tar.gz gamepad-broker > SHA256SUMS
    sha256sum -c SHA256SUMS
    ' < "$archive"
sh "$root/scripts/verify-ci-artifacts.sh" "$stage" "$commit"
mv "$stage" "$output"
stage=
printf 'Verified IPK and provenance: %s\n' "$output"
