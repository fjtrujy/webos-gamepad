#!/bin/sh
# Verify the exact development artifact set against a caller-pinned commit.
set -eu
[ "$#" -eq 2 ] || { echo "Usage: $0 artifact-directory expected-commit" >&2; exit 2; }
dir=$1
commit=$2
case "$commit" in *[!0-9a-f]*|'') exit 2;; esac
[ "${#commit}" -eq 40 ] || exit 2
cd "$dir"
[ -f BUILD_COMMIT ] && [ "$(cat BUILD_COMMIT)" = "$commit" ] && [ -s BUILD_TOOLS ] || exit 1
set -- com.fjtrujy.webosgamepad_*.ipk
[ "$#" -eq 1 ] && [ -s "$1" ] || exit 1
ipk=$1
case "$ipk" in *[!a-zA-Z0-9._-]*) exit 1;; esac
[ -s webos-gamepad-native-sdk.tar.gz ] && [ -s gamepad-broker ] && [ -x gamepad-broker ] || exit 1
for file in BUILD_COMMIT BUILD_TOOLS SHA256SUMS "$ipk" webos-gamepad-native-sdk.tar.gz gamepad-broker; do
    [ -f "$file" ] && [ ! -L "$file" ] || exit 1
done
# Check names and digest syntax BEFORE asking a checksum tool to open
# any paths from the manifest. No duplicate/unknown/traversal entries.
awk -v ipk="$ipk" '
  NF != 2 || length($1) != 64 || $1 ~ /[^0-9a-f]/ { bad=1 }
  $2 != ipk && $2 != "webos-gamepad-native-sdk.tar.gz" && $2 != "gamepad-broker" { bad=1 }
  seen[$2]++ { bad=1 }
  END { if (bad || NR != 3 || !seen[ipk] || !seen["webos-gamepad-native-sdk.tar.gz"] || !seen["gamepad-broker"]) exit 1 }
' SHA256SUMS
if command -v sha256sum >/dev/null 2>&1; then
    sha256sum -c SHA256SUMS
else
    shasum -a 256 -c SHA256SUMS
fi
printf 'Verified development artifacts for %s\n' "$commit"
