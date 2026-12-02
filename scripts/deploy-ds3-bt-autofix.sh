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
# Stream both files as a tar archive into a private temporary directory.
COPYFILE_DISABLE=1 tar --no-xattrs -C "$root" -cf - gamepad-ds3-bt install-ds3-bt-autofix.sh | ssh "$@" \
    "set -e; t=\$(mktemp -d /tmp/gp-ds3-install.XXXXXX); trap 'rm -rf \"\$t\"' EXIT;
     tar -C \"\$t\" -xf -; sh \"\$t/install-ds3-bt-autofix.sh\" $action"
