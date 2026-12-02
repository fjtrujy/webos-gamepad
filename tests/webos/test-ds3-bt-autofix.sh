#!/bin/sh
# Offline regression test for scripts/webos/gamepad-ds3-bt using a fake
# sysfs tree and a fake luna-send. Runs with busybox, dash or bash; when it
# can create a character device (root in a container) it also covers the
# hidraw LED write path.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
helper=$here/../../scripts/webos/gamepad-ds3-bt
T=$(mktemp -d "${TMPDIR:-/tmp}/gp-ds3-test.XXXXXX")
trap 'rm -rf "$T"' EXIT
fails=0
check() { if eval "$2"; then echo "ok   - $1"; else echo "FAIL - $1"; fails=$((fails + 1)); fi; }

S=$T/sys; mkdir -p "$S/bus/hid/devices" "$S/bus/hid/drivers/hid-generic" "$S/bus/hid/drivers/sony" "$T/dev"
: >"$S/bus/hid/drivers/hid-generic/new_id"; : >"$S/bus/hid/drivers/hid-generic/bind"

cat >"$T/luna-send" <<'EOF'
#!/bin/sh
for a; do last=$a; done
printf '%s\n' "$last" >>"$GP_TEST_CALLS"
if [ -f "$GP_TEST_FAIL" ]; then echo '{"returnValue":false,"errorText":"busy"}'; else echo '{"returnValue":true}'; fi
EOF
chmod +x "$T/luna-send"
export GP_SYSFS=$S GP_DEV=$T/dev GP_LUNA_SEND=$T/luna-send GP_STATE_DIR=$T/state
export GP_TEST_CALLS=$T/calls GP_TEST_FAIL=$T/fail GP_ATTEMPTS=2
: >"$GP_TEST_CALLS"

minor=0
add() { # $1 instance, $2 parent (uhid|platform), $3 HID_ID, $4 phys
    real=$S/devices/virtual/misc/$1; [ "$2" = uhid ] && real=$S/devices/virtual/misc/uhid/$1
    mkdir -p "$real/hidraw/hidraw$minor"
    printf 'HID_ID=%s\nHID_NAME=MTK HID\nHID_PHYS=%s\nHID_UNIQ=x\n' "$3" "$4" >"$real/uevent"
    echo "1:$((minor + 3))" >"$real/hidraw/hidraw$minor/dev"
    mknod "$T/dev/hidraw$minor" c 1 $((minor + 3)) 2>/dev/null || true
    ln -s "$real" "$S/bus/hid/devices/$1"
    minor=$((minor + 1))
}
bind() { ln -s "$S/bus/hid/drivers/$2" "$S/devices/virtual/misc/uhid/$1/driver" 2>/dev/null ||
         ln -s "$S/bus/hid/drivers/$2" "$S/devices/virtual/misc/$1/driver"; }
pass() { GP_GRACE=${1:-0} sh "$helper" once; }
log() { cat "$T/state/log"; }

DS3=0005:0000054C:00000268
add 0005:054C:0268.0001 uhid "$DS3" 34:C7:31:17:34:65
add 0005:054C:0268.0002 uhid "$DS3" 00:11:22:33:44:55; bind 0005:054C:0268.0002 sony
add 0005:054C:0268.0003 platform "$DS3" 00:11:22:33:44:66
add 0005:054C:05C4.0004 uhid 0005:0000054C:000005C4 00:11:22:33:44:77

pass 30
check "unbound instance waits for the probe grace period" '[ ! -s "$S/bus/hid/drivers/hid-generic/new_id" ] && [ ! -s "$GP_TEST_CALLS" ]'
check "sony-bound instance left alone" 'log | grep -q "0268.0002 uses sony; no action"'
check "non-UHID instance ignored" '! log | grep -q 0268.0003'
check "other product ignored" '! log | grep -q 05C4'

pass
check "hid-generic registration written once" '[ "$(cat "$S/bus/hid/drivers/hid-generic/new_id")" = "0005 054c 0268" ]'
check "still-unbound instance bound by name" '[ "$(cat "$S/bus/hid/drivers/hid-generic/bind")" = 0005:054C:0268.0001 ]'
check "no activation before hid-generic binding" '[ ! -s "$GP_TEST_CALLS" ]'

bind 0005:054C:0268.0001 hid-generic
pass
check "activation feature report sent to lowercase physical address" \
    'grep -qx "{\"address\":\"34:c7:31:17:34:65\",\"reportType\":\"feature\",\"reportData\":\[244,66,3,0,0\]}" "$GP_TEST_CALLS"'
check "first pad is player 1" 'log | grep -q "0268.0001 activated (34:c7:31:17:34:65), player 1"'
if [ -c "$T/dev/hidraw0" ]; then
    check "player LED written through validated hidraw node" '! log | grep "0268.0001 activated" | grep -q "LED not set"'
else
    echo "skip - LED write (cannot create character devices here)"
fi

pass
check "activation sent once per instance" '[ "$(wc -l <"$GP_TEST_CALLS")" -eq 1 ]'

add 0005:054C:0268.0005 uhid "$DS3" AA:BB:CC:DD:EE:01; bind 0005:054C:0268.0005 hid-generic
pass
check "second pad auto-bound by kernel is player 2" 'log | grep -q "0268.0005 activated (aa:bb:cc:dd:ee:01), player 2"'

rm "$S/bus/hid/devices/0005:054C:0268.0001"
add 0005:054C:0268.0006 uhid "$DS3" 34:C7:31:17:34:65; bind 0005:054C:0268.0006 hid-generic
pass
check "disconnect is noticed" 'log | grep -q "0268.0001 disconnected"'
check "reconnect reuses free player 1" 'log | grep -q "0268.0006 activated (34:c7:31:17:34:65), player 1"'

: >"$GP_TEST_FAIL"
add 0005:054C:0268.0007 uhid "$DS3" AA:BB:CC:DD:EE:02; bind 0005:054C:0268.0007 hid-generic
pass; pass; pass
check "failed activation retried then abandoned" \
    '[ "$(grep -c aa:bb:cc:dd:ee:02 "$GP_TEST_CALLS")" -eq 2 ] && log | grep -q "0268.0007 activation gave up after 2 attempts"'

check "state directory is private" '[ "$(ls -ld "$T/state" | cut -c1-10)" = drwx------ ]'

[ "$fails" -eq 0 ] && echo "all checks passed" || { echo "$fails check(s) failed"; exit 1; }
