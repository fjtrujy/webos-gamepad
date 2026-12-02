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
for a; do uri=${last:-}; last=$a; done
case "$uri" in
    */adapter/getStatus) echo '{"adapters":[{"adapterAddress":"20:3D:BD:95:EA:25"}],"returnValue":true}'; exit 0 ;;
    */createToast) printf '%s\n' "$last" >>"$GP_TEST_CALLS.toast"; echo '{"returnValue":true}'; exit 0 ;;
esac
printf '%s\n' "$last" >>"$GP_TEST_CALLS"
if [ -f "$GP_TEST_FAIL" ]; then echo '{"returnValue":false,"errorText":"busy"}'; else echo '{"returnValue":true}'; fi
EOF
chmod +x "$T/luna-send"
export GP_SYSFS=$S GP_DEV=$T/dev GP_LUNA_SEND=$T/luna-send GP_STATE_DIR=$T/state
export GP_TEST_CALLS=$T/calls GP_TEST_FAIL=$T/fail GP_ATTEMPTS=2
export GP_USB_PAIR=$T/usb-pair GP_BACKUP_DIR=$T/backups GP_UNLINKED=$T/unlinked
export GP_PUB_DIR=$T/pub GP_REQ_DIR=$T/req GP_JAIL=$T/jail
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

# USB pairing of plugged-in Sony-driver pads.
cat >"$T/usb-pair" <<'EOF2'
#!/bin/sh
printf '%s\n' "$*" >>"$GP_TEST_CALLS.usb"
[ -f "$GP_TEST_CALLS.paired" ] && w=false || w=true
echo "{\"result\":\"ok\",\"controller\":\"00:19:c1:00:00:01\",\"previousHost\":\"00:00:00:00:00:00\",\"host\":\"$3\",\"written\":$w}"
EOF2
chmod +x "$T/usb-pair"
usb() { # $1 instance, $2 driver
    real=$S/devices/platform/ehci/usb4/4-1/4-1:1.0/$1
    mkdir -p "$real"
    printf 'HID_ID=0003:0000054C:00000268\nHID_NAME=Sony PLAYSTATION(R)3 Controller\n' >"$real/uevent"
    [ -n "$2" ] && ln -s "$S/bus/hid/drivers/$2" "$real/driver"
    ln -s "$real" "$S/bus/hid/devices/$1"
}
usb 0003:054C:0268.0008 ""
pass
check "USB pad still probing is not paired yet" '[ ! -s "$GP_TEST_CALLS.usb" ]'
ln -s "$S/bus/hid/drivers/sony" "$S/devices/platform/ehci/usb4/4-1/4-1:1.0/0003:054C:0268.0008/driver"
pass
check "USB Sony pad paired with this TV's lowercase address and private backups" \
    'grep -qx -- "--pair 0003:054C:0268.0008 20:3d:bd:95:ea:25 $T/backups" "$GP_TEST_CALLS.usb" && [ "$(ls -ld "$T/backups" | cut -c1-10)" = drwx------ ]'
check "USB pairing result is published for the manager" 'grep -q "{\"controller\":\"00:19:c1:00:00:01\",\"result\":\"paired\"}" "$T/pub/status.json"'
pass
check "USB pairing runs once per plug-in" '[ "$(wc -l <"$GP_TEST_CALLS.usb")" -eq 1 ]'
rm "$S/bus/hid/devices/0003:054C:0268.0008"; pass
: >"$GP_TEST_CALLS.paired"; usb 0003:054C:0268.0009 sony; pass
check "replug pairs again and reports already-paired" \
    '[ "$(wc -l <"$GP_TEST_CALLS.usb")" -eq 2 ] && grep -q "\"result\":\"already-paired\"" "$T/pub/status.json"'
usb 0003:054C:0268.000A hid-generic; pass
check "USB pad on another driver is not paired" '! grep -q 0268.000A "$GP_TEST_CALLS.usb" && log | grep -q "0268.000A USB uses hid-generic"'

# Published status and manager unlink/relink requests.
st() { cat "$T/pub/status.json"; }
req() { printf '%s\n' "$2" >"$T/req/$1"; [ "$(id -u)" = 0 ] && chown 5904 "$T/req/$1"; true; }
check "status is world-readable JSON with TV address and players" \
    '[ "$(ls -l "$T/pub/status.json" | cut -c1-10)" = -rw-r--r-- ] && st | grep -q "\"tvAddress\":\"20:3d:bd:95:ea:25\"" &&
     st | grep -q "{\"instance\":\"0005:054C:0268.0006\",\"address\":\"34:c7:31:17:34:65\",\"state\":\"ready\",\"player\":1"'
check "abandoned activation is published as failed" 'st | grep -q "\"address\":\"aa:bb:cc:dd:ee:02\",\"state\":\"failed\""'
rm -f "$GP_TEST_FAIL"
check "no request box before the manager jail exists" '[ ! -e "$T/req" ]'
mkdir "$T/jail"; [ "$(id -u)" = 0 ] && chown 5904 "$T/jail"; pass
check "request box is created private for the jail user" '[ "$(ls -ld "$T/req" | cut -c1-10)" = drwx------ ]'
req a.req "unlink 34:c7:31:17:34:65"; pass
check "unlink unbinds the live pad and frees its player" \
    '[ "$(cat "$S/bus/hid/drivers/hid-generic/unbind")" = 0005:054C:0268.0006 ] &&
     st | grep -q "\"address\":\"34:c7:31:17:34:65\",\"state\":\"unlinked\",\"player\":null" &&
     st | grep -q "\"unlinked\":\[\"34:c7:31:17:34:65\"\]" && [ ! -e "$T/req/a.req" ]'
check "unlinked list is root-private and persistent" '[ "$(ls -l "$T/unlinked" | cut -c1-10)" = -rw------- ] && grep -qx 34:c7:31:17:34:65 "$T/unlinked"'
rm "$S/bus/hid/devices/0005:054C:0268.0006"; pass
add 0005:054C:0268.000B uhid "$DS3" 34:C7:31:17:34:65; bind 0005:054C:0268.000B hid-generic
calls_before=$(wc -l <"$GP_TEST_CALLS"); pass
check "reconnecting unlinked pad is unbound, not activated" \
    '[ "$(cat "$S/bus/hid/drivers/hid-generic/unbind")" = 0005:054C:0268.000B ] && [ "$(wc -l <"$GP_TEST_CALLS")" -eq "$calls_before" ]'
req b.req "unlink ;rm -rf /"; req c.req "relink 34:C7:31:17:34:65"; pass
check "malformed and uppercase requests are rejected and removed" \
    'grep -qx 34:c7:31:17:34:65 "$T/unlinked" && [ -z "$(ls "$T/req")" ] && log | grep -q "ignored invalid request"'
rm "$S/devices/virtual/misc/uhid/0005:054C:0268.000B/driver"
req d.req "relink 34:c7:31:17:34:65"; pass
check "relink rebinds the connected pad by name" '[ ! -e "$T/unlinked" ] && [ "$(cat "$S/bus/hid/drivers/hid-generic/bind")" = 0005:054C:0268.000B ]'
bind 0005:054C:0268.000B hid-generic; pass
check "relinked pad is activated again" 'st | grep -q "\"instance\":\"0005:054C:0268.000B\",\"address\":\"34:c7:31:17:34:65\",\"state\":\"ready\""'
had_led=no; [ -f "$T/state/led.0005:054C:0268.000B" ] && had_led=yes
rm -f "$T/state/addr.0005:054C:0268.000B" "$T/state/led.0005:054C:0268.000B"; pass
check "upgrade backfills a handled pad's address and LED state" \
    'st | grep -q "\"instance\":\"0005:054C:0268.000B\",\"address\":\"34:c7:31:17:34:65\",\"state\":\"ready\"" &&
     { [ -f "$T/state/led.0005:054C:0268.000B" ] && echo yes || echo no; } | grep -qx "$had_led"'
req e.req "unlink 00:19:c1:00:00:01"; pass; rm -f "$GP_TEST_CALLS.paired"
usb 0003:054C:0268.000C sony; pass
check "pairing the pad over USB links it again" '! grep -qx 00:19:c1:00:00:01 "$T/unlinked" 2>/dev/null && log | grep -q "00:19:c1:00:00:01 relinked"'

# Input broker supervision (fake broker records its arguments and stays up).
cat >"$T/broker" <<'EOF'
#!/bin/sh
echo "$*" >>"$GP_TEST_CALLS.broker"
[ -f "$GP_TEST_FAIL.broker" ] && { echo "jail identity rejected"; exit 1; }
while :; do sleep 1; done
EOF
chmod +x "$T/broker"; export GP_BROKER=$T/broker
trap '[ -f "$T/state/broker.pid" ] && kill "$(cat "$T/state/broker.pid")" 2>/dev/null; rm -rf "$T"' EXIT
bcount() { wc -l <"$GP_TEST_CALLS.broker" | tr -d ' '; }
want_broker="--serve wgp-pilot-7767700000000001 $(ls -ldn "$T/jail" | awk '{print $3, $4}') 180"
pass
check "broker started passive for the jail's own uid and gid" 'grep -qxF -- "$want_broker" "$GP_TEST_CALLS.broker"'
pass
check "running broker is not started twice" '[ "$(bcount)" -eq 1 ]'
kill "$(cat "$T/state/broker.pid")"; sleep 1
echo 0 >"$T/state/broker.started"; pass
check "broker restarted after its bounded lifetime" '[ "$(bcount)" -eq 2 ] && ! log | grep -q "broker exited"'
: >"$GP_TEST_FAIL.broker"; kill "$(cat "$T/state/broker.pid")"; sleep 1
echo 0 >"$T/state/broker.started"; pass; sleep 1; pass; pass
check "broker that exits at once is backed off and logged" \
    '[ "$(bcount)" -eq 3 ] && log | grep -q "input broker exited after [0-9]s: jail identity rejected"'
rm -f "$GP_TEST_FAIL.broker"

check "state directory is private" '[ "$(ls -ld "$T/state" | cut -c1-10)" = drwx------ ]'

[ "$fails" -eq 0 ] && echo "all checks passed" || { echo "$fails check(s) failed"; exit 1; }
