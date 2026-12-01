#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
dir=$(mktemp -d "${TMPDIR:-/tmp}/wgp-artifacts.XXXXXX")
trap 'rm -rf "$dir"' EXIT
commit=0123456789abcdef0123456789abcdef01234567
cd "$dir"
printf '%s\n' "$commit" > BUILD_COMMIT
printf 'fixture\n' > BUILD_TOOLS
printf 'ipk\n' > com.fjtrujy.webosgamepad_1.0.0_all.ipk
printf 'sdk\n' > webos-gamepad-native-sdk.tar.gz
printf 'broker\n' > gamepad-broker
chmod 755 gamepad-broker
if command -v sha256sum >/dev/null 2>&1; then
    sha256sum com.fjtrujy.webosgamepad_1.0.0_all.ipk webos-gamepad-native-sdk.tar.gz gamepad-broker > SHA256SUMS
else
    shasum -a 256 com.fjtrujy.webosgamepad_1.0.0_all.ipk webos-gamepad-native-sdk.tar.gz gamepad-broker > SHA256SUMS
fi
cp SHA256SUMS original
verify(){ sh "$root/scripts/verify-ci-artifacts.sh" "$dir" "$commit"; }
reject(){ if verify >/dev/null 2>&1; then echo 'Invalid artifact set accepted' >&2; exit 1; fi; }
verify
printf 'changed\n' >> gamepad-broker; reject; printf 'broker\n' > gamepad-broker
sed -n '1,2p' original > SHA256SUMS; reject
cat original original > SHA256SUMS; reject
sed 's/gamepad-broker/..\/gamepad-broker/' original > SHA256SUMS; reject
cp original SHA256SUMS
printf 'other\n' > BUILD_COMMIT; reject; printf '%s\n' "$commit" > BUILD_COMMIT
chmod 644 gamepad-broker; reject; chmod 755 gamepad-broker
mv BUILD_TOOLS saved-tools; reject; mv saved-tools BUILD_TOOLS
cp com.fjtrujy.webosgamepad_1.0.0_all.ipk com.fjtrujy.webosgamepad_2.0.0_all.ipk; reject; rm com.fjtrujy.webosgamepad_2.0.0_all.ipk
mv gamepad-broker saved-broker; ln -s saved-broker gamepad-broker; reject; rm gamepad-broker; mv saved-broker gamepad-broker
verify
