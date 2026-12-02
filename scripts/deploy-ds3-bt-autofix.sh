#!/bin/sh
# Install, update, inspect or remove the Bluetooth DS3 auto-activation helper
# on a rooted TV over SSH. Everything after the action is passed to ssh:
#   sh scripts/deploy-ds3-bt-autofix.sh install   -i ~/.ssh/id_lgtv root@TV_IP
#   sh scripts/deploy-ds3-bt-autofix.sh status    -i ~/.ssh/id_lgtv root@TV_IP
#   sh scripts/deploy-ds3-bt-autofix.sh uninstall -i ~/.ssh/id_lgtv root@TV_IP
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/webos
[ $# -ge 2 ] || { sed -n '2,7p' "$0"; exit 2; }
action=$1; shift
case "$action" in install|uninstall|status) ;; *) echo "unknown action $action" >&2; exit 2 ;; esac
sh -n "$root/gamepad-ds3-bt"; sh -n "$root/install-ds3-bt-autofix.sh"
# Include the ARM USB pairing tool when built (sh scripts/build-webos-ds3-usb-pair.sh).
stage=$(mktemp -d "${TMPDIR:-/tmp}/gp-ds3-deploy.XXXXXX"); trap 'rm -rf "$stage"' EXIT
cp "$root/gamepad-ds3-bt" "$root/install-ds3-bt-autofix.sh" "$stage/"
pair=$root/../../build/ds3-usb-pair
if [ "$action" = install ] && [ -f "$pair/gamepad-ds3-usb-pair" ]; then
    (cd "$pair" && shasum -a 256 -c SHA256SUMS >/dev/null) || { echo "pairing tool checksum mismatch" >&2; exit 1; }
    cp "$pair/gamepad-ds3-usb-pair" "$stage/"
elif [ "$action" = install ]; then
    echo "note: USB pairing tool not built; run sh scripts/build-webos-ds3-usb-pair.sh to include it" >&2
fi
# Include the ARM input broker when built (sh scripts/build-webos-native.sh);
# the helper keeps it running so the manager's Test input can read pads.
broker=$root/../../build/webos/gamepad-broker
if [ "$action" = install ] && [ -f "$broker" ]; then
    cp "$broker" "$stage/"
    (cd "$stage" && shasum -a 256 gamepad-broker >SHA256SUMS)
elif [ "$action" = install ]; then
    echo "note: input broker not built; run sh scripts/build-webos-native.sh to include it" >&2
fi
# Stream the files as a tar archive into a private temporary directory.
COPYFILE_DISABLE=1 tar --no-xattrs -C "$stage" -cf - . | ssh "$@" \
    "set -e; t=\$(mktemp -d /tmp/gp-ds3-install.XXXXXX); trap 'rm -rf \"\$t\"' EXIT;
     tar -C \"\$t\" -mxf -; sh \"\$t/install-ds3-bt-autofix.sh\" $action"
