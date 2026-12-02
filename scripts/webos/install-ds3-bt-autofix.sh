#!/bin/sh
# Run as root on a rooted LG webOS TV with the Homebrew Channel.
#   install-ds3-bt-autofix.sh install    copy helper, add boot hook, (re)start
#   install-ds3-bt-autofix.sh uninstall  stop helper, remove hook and helper
#   install-ds3-bt-autofix.sh status
# The helper lives in a root-owned directory: never run root code from the
# app's installed service directory, which is writable by other users.
set -eu

DIR=/var/lib/webosbrew/gamepad-manager
HELPER=$DIR/gamepad-ds3-bt
HOOKS=/var/lib/webosbrew/init.d
HOOK=$HOOKS/gamepad-ds3-bt   # run-parts ignores names containing dots
SRC=$(dirname "$0")/gamepad-ds3-bt

fail() { echo "error: $*" >&2; exit 1; }
[ "$(id -u)" = 0 ] || fail "must run as root"

case "${1:-}" in
    install)
        [ -d "$HOOKS" ] || fail "$HOOKS not found (Homebrew Channel root startup hooks required)"
        [ -f "$SRC" ] || fail "helper $SRC not found"
        sh -n "$SRC" || fail "helper has syntax errors"
        mkdir -p "$DIR"; chown 0:0 "$DIR"; chmod 755 "$DIR"
        cp "$SRC" "$HELPER.new"; chown 0:0 "$HELPER.new"; chmod 755 "$HELPER.new"
        mv "$HELPER.new" "$HELPER"
        cat >"$HOOK.new" <<EOF
#!/bin/sh
# webOS Gamepad Manager: Bluetooth DualShock 3 auto-activation at boot.
# Remove with: install-ds3-bt-autofix.sh uninstall (or delete this file).
[ -x $HELPER ] && $HELPER start
exit 0
EOF
        chown 0:0 "$HOOK.new"; chmod 755 "$HOOK.new"; mv "$HOOK.new" "$HOOK"
        # Stop whichever instance the shared state names (old or new copy).
        "$HELPER" stop >/dev/null 2>&1 || true
        "$HELPER" start
        sleep 1
        "$HELPER" status
        echo "installed: $HELPER (boot hook $HOOK)" ;;
    uninstall)
        [ -x "$HELPER" ] && "$HELPER" stop || true
        rm -f "$HOOK" "$HELPER"
        rmdir "$DIR" 2>/dev/null || true
        echo "uninstalled; the volatile hid-generic registration clears at the next reboot" ;;
    status)
        [ -f "$HOOK" ] && echo "boot hook: $HOOK" || echo "boot hook: not installed"
        [ -x "$HELPER" ] && "$HELPER" status || echo "helper: not installed" ;;
    *)
        echo "Usage: $0 install|uninstall|status" >&2; exit 2 ;;
esac
