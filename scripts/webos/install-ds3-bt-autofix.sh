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
PAIR_SRC=$(dirname "$0")/gamepad-ds3-usb-pair
PAIR=$DIR/gamepad-ds3-usb-pair
BROKER_SRC=$(dirname "$0")/gamepad-broker
BROKER=$DIR/gamepad-broker
SUMS=$(dirname "$0")/SHA256SUMS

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
        if [ -f "$PAIR_SRC" ]; then
            cp "$PAIR_SRC" "$PAIR.new"; chown 0:0 "$PAIR.new"; chmod 755 "$PAIR.new"
            rc=0; "$PAIR.new" >/dev/null 2>&1 || rc=$?   # usage exit 2 proves it runs
            [ "$rc" -eq 2 ] || { rm -f "$PAIR.new"; fail "pairing tool does not run on this TV ($rc)"; }
            mv "$PAIR.new" "$PAIR"
            mkdir -p "$DIR/ds3-backups"; chown 0:0 "$DIR/ds3-backups"; chmod 700 "$DIR/ds3-backups"
        fi
        if [ -f "$BROKER_SRC" ]; then
            if [ -f "$SUMS" ]; then
                (cd "$(dirname "$0")" && sha256sum -c SHA256SUMS >/dev/null) || fail "input broker checksum mismatch"
            fi
            cp "$BROKER_SRC" "$BROKER.new"; chown 0:0 "$BROKER.new"; chmod 755 "$BROKER.new"
            rc=0; "$BROKER.new" >/dev/null 2>&1 || rc=$?   # usage exit 2 proves it runs
            [ "$rc" -eq 2 ] || { rm -f "$BROKER.new"; fail "input broker does not run on this TV ($rc)"; }
            # Stop the helper first: it supervises the broker binary.
            [ -x "$HELPER" ] && "$HELPER" stop >/dev/null 2>&1 || true
            mv "$BROKER.new" "$BROKER"
        fi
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
        rm -f "$HOOK" "$HELPER" "$PAIR" "$BROKER"
        rmdir "$DIR/ds3-backups" "$DIR" 2>/dev/null || true
        [ -d "$DIR/ds3-backups" ] && echo "kept controller pairing backups in $DIR/ds3-backups"
        echo "uninstalled; the volatile hid-generic registration clears at the next reboot" ;;
    status)
        [ -f "$HOOK" ] && echo "boot hook: $HOOK" || echo "boot hook: not installed"
        [ -x "$PAIR" ] && echo "USB pairing tool: $PAIR" || echo "USB pairing tool: not installed"
        [ -x "$BROKER" ] && echo "input broker: $BROKER" || echo "input broker: not installed"
        [ -x "$HELPER" ] && "$HELPER" status || echo "helper: not installed" ;;
    *)
        echo "Usage: $0 install|uninstall|status" >&2; exit 2 ;;
esac
