#!/bin/sh
# Run only in a disposable Linux container with CAP_SYS_PTRACE and chroot.
set -eu
[ "$(id -u)" = 0 ] && [ -f /.dockerenv ] || { echo 'Disposable root container required' >&2; exit 1; }
broker=${1:?broker executable required}
client=${2:?unprivileged client executable required}
jail=/var/palm/jail/com.fjtrujy.webosgamepad.service
[ ! -e "$jail" ] || { echo 'Refusing existing service jail' >&2; exit 1; }
command -v setpriv >/dev/null
mkdir -p "$jail"
log=$(mktemp)
name=wgp-pilot-7767700000000001
pid=
cleanup() {
    if [ -n "$pid" ]; then kill "$pid" 2>/dev/null || true; wait "$pid" || true; fi
    cat "$log"; rm -f "$log"; rm -rf "$jail"
}
trap cleanup EXIT
# Run the actual client executable in the isolated root, not merely the
# broker's in-process probe. Only copy its runtime libraries into the
# disposable jail; do not expose host device nodes or procfs to it.
cp "$client" "$jail/gamepad-broker-client"
ldd "$client" | awk '$2=="=>" && $3 ~ /^\// {print $3} $1 ~ /^\// {print $1}' | while read -r library; do
    cp -L --parents "$library" "$jail"
done
jailed_client() { chroot --userspec=5904:5000 "$jail" /gamepad-broker-client "$@"; }
rc=0
jailed_client || rc=$?
[ "$rc" = 3 ]
"$broker" --serve "$name" 5904 5000 30 >"$log" 2>&1 & pid=$!
for n in 1 2 3 4 5; do grep -q 'BROKER READY' "$log" && break; sleep 1; done
grep -q 'BROKER READY' "$log"
"$broker" --probe-jail "$name" 5904 5000 | grep -q '"returnValue":true'
jailed_client | grep -q '"returnValue":true'
jailed_client --status | grep -q '"protocolVersion":2,"mode":"passive"'
jailed_client --ds3-bt-prepare 02:11:22:33:44:55 0005:054C:0268.0002 | grep -q '"errorCode":14'
jailed_client --ds3-bt-confirm 0123456789abcdef0123456789abcdef confirmed scope-acknowledged | grep -q '"errorCode":14'
if "$broker" --serve "$name" 5904 5000 1; then exit 1; fi
jailed_client --status | grep -q '"mode":"passive"'
jailed_client --snapshot event999 3 1118 654 272 Controller '' usb /devices/nonexistent | grep -q '"errorCode":12'
jailed_client --observe-motion event999 5 1356 3302 1 Controller '' usb /devices/nonexistent | grep -q '"errorCode":12'
jailed_client --observe-touch event999 5 1356 3302 1 Controller '' usb /devices/nonexistent | grep -q '"errorCode":12'
rc=0
jailed_client --observe-motion event999 5 1356 3302 1 Controller '' usb /devices/nonexistent event0 || rc=$?
[ "$rc" = 2 ]
rc=0
jailed_client --xinput-activate event999 3 1118 654 272 Controller '' usb /devices/nonexistent token || rc=$?
[ "$rc" = 2 ]
jailed_client --xinput-inspect event999 3 1118 654 272 Controller '' usb /devices/nonexistent | grep -q '"errorCode":14'
jailed_client --xinput-activate event999 3 1118 654 272 Controller '' usb /devices/nonexistent token confirmed actuated | grep -q '"errorCode":14'
if "$broker" --client "$name"; then exit 1; fi
if "$broker" --probe-jail "$name" 5905 5000; then exit 1; fi
if "$broker" --probe-jail "$name" 5904 5001; then exit 1; fi
if setpriv --reuid=5904 --regid=5000 --clear-groups "$broker" --client "$name"; then exit 1; fi
rc=0
setpriv --reuid=5904 --regid=5000 --clear-groups "$client" || rc=$?
[ "$rc" = 1 ]
"$broker" --probe-jail "$name" 5904 5000 | grep -q '"returnValue":true'
echo 'Broker peer credentials and jail identity verified'
kill "$pid"; wait "$pid"; pid=
"$broker" --serve-recovery "$name" 5904 5000 30 >>"$log" 2>&1 & pid=$!
for n in 1 2 3 4 5; do grep -q 'BROKER READY (explicit recovery enabled)' "$log" && break; sleep 1; done
grep -q 'BROKER READY (explicit recovery enabled)' "$log"
jailed_client --status | grep -q '"protocolVersion":2,"mode":"recovery"'
jailed_client --xinput-inspect event999 3 1118 654 272 Controller '' usb /devices/nonexistent | grep -q '"errorCode":12'
jailed_client --xinput-activate event999 3 1118 654 272 Controller '' usb /devices/nonexistent token confirmed actuated | grep -q '"errorCode":12'
echo 'Explicit recovery mode rejects missing devices; passive mode rejects all recovery requests'
kill "$pid"; wait "$pid"; pid=
rc=0
jailed_client --status || rc=$?
[ "$rc" = 3 ]
"$broker" --serve "$name" 5904 5000 2 >>"$log" 2>&1 & pid=$!
wait "$pid"; pid=
rc=0
jailed_client --status || rc=$?
[ "$rc" = 3 ]
echo 'Duplicate start, mode reporting, shutdown, restart and natural expiry verified'
"$broker" --serve "$name" 5904 5000 120 >>"$log" 2>&1 & pid=$!
sleep 1
# Exercise simultaneous independent clients, not simulated physical input.
# Every request uses a distinct nonexistent controller identity and must
# return a stale-selection error, never a different controller's result.
for clients in 2 3 4; do
    jobs=''
    for player in $(seq 1 "$clients"); do
        (
            for round in $(seq 1 25); do
                jailed_client --snapshot "event90$player" 3 1118 654 272 Controller '' "usb-$player" "/devices/nonexistent/input/input$player" | grep -q '"errorCode":12' || exit 1
            done
        ) & jobs="$jobs $!"
    done
    failed=0
    for job in $jobs; do wait "$job" || failed=1; done
    [ "$failed" = 0 ]
    jailed_client --status | grep -q '"mode":"passive"'
    echo "Concurrent clients=$clients requests=$((clients*25)) all passed"
done
jailed_client --capture-window 1 event999 3 1118 654 272 Controller '' usb /devices/nonexistent | grep -q '"errorCode":12'
rc=0
jailed_client --capture-window 1 event999 3 1118 654 272 Controller '' usb /devices/nonexistent 1 event998 3 1118 654 272 Controller '' usb /devices/other || rc=$?
[ "$rc" = 2 ]
echo 'Capture rejects stale identities and duplicate slots'
jailed_client --capture-start 1 event999 3 1118 654 272 Controller '' usb /devices/nonexistent | grep -q '"errorCode":12'
jailed_client --capture-read 0123456789abcdef0123456789abcdef | grep -q '"errorCode":12'
jailed_client --capture-stop 0123456789abcdef0123456789abcdef | grep -q '"errorCode":12'
echo 'Persistent capture rejects missing devices and unissued tokens'
jailed_client --feedback-start | grep -q '"errorCode":14'
jailed_client --feedback-pilot-prepare rumble 0 | grep -q '"errorCode":14'
kill "$pid"; wait "$pid"; pid=
"$broker" --serve-feedback-simulation "$name" 5904 5000 40 >>"$log" 2>&1 & pid=$!
sleep 1
jailed_client --status | grep -q '"mode":"feedback-simulation"'
# The lab never executes the physical inventory/recovery dispatcher.
jailed_client --snapshot event999 3 1118 654 272 Controller '' usb /devices/nonexistent | grep -q '"errorCode":14'
response=$(jailed_client --feedback-start)
token=$(printf '%s\n' "$response" | sed -n 's/.*"session":"\([0-9a-f]*\)".*/\1/p')
[ "${#token}" = 32 ]
jailed_client --feedback-start | grep -q '"errorCode":11'
jailed_client --feedback-player "$token" 1 1 confirmed | grep -q '"ledMask":1'
jailed_client --feedback-player "$token" 2 1 confirmed | grep -q '"errorCode":11'
jailed_client --feedback-pulse "$token" 1 50 25 500 confirmed | grep -q '"rumbleActive":true'
sleep 1
if jailed_client --feedback-read "$token" | grep -q '"rumbleActive":true'; then exit 1; fi
jailed_client --feedback-disconnect "$token" 1 | grep -q '"slot":1,"connected":false'
jailed_client --feedback-pulse "$token" 1 50 25 500 confirmed | grep -q '"errorCode":11'
jailed_client --feedback-read ffffffffffffffffffffffffffffffff | grep -q '"errorCode":11'
jailed_client --feedback-stop "$token" | grep -q '"simulation":true'
jailed_client --feedback-read "$token" | grep -q '"errorCode":11'
response=$(jailed_client --feedback-start)
token=$(printf '%s\n' "$response" | sed -n 's/.*"session":"\([0-9a-f]*\)".*/\1/p')
[ "${#token}" = 32 ]
sleep 6
jailed_client --feedback-read "$token" | grep -q '"errorCode":11'
echo 'Feedback simulation wire: explicit mode, synthetic-only isolation, independent outputs, stop and lease expiry verified'
response=$(jailed_client --feedback-pilot-prepare led 2)
challenge=$(printf '%s\n' "$response" | sed -n 's/.*"challenge":"\([0-9a-f]*\)".*/\1/p')
[ "${#challenge}" = 32 ]
printf '%s\n' "$response" | grep -q '"phase":"prepared"'
jailed_client --feedback-start | grep -q '"errorCode":11'
response=$(jailed_client --feedback-pilot-arm "$challenge" confirmed)
session=$(printf '%s\n' "$response" | sed -n 's/.*"session":"\([0-9a-f]*\)".*/\1/p')
[ "${#session}" = 32 ] && [ "$session" != "$challenge" ]
printf '%s\n' "$response" | grep -q '"phase":"armed"'
jailed_client --feedback-pilot-fire "$challenge" confirmed | grep -q '"errorCode":11'
jailed_client --feedback-pilot-fire "$session" confirmed | grep -q '"ledMask":2'
jailed_client --feedback-pilot-fire "$session" confirmed | grep -q '"errorCode":11'
response=$(jailed_client --feedback-pilot-cancel "$session")
printf '%s\n' "$response" | grep -q '"cleanup":0'
printf '%s\n' "$response" | grep -q '"ledMask":1'
printf '%s\n' "$response" | grep -q '"physicalVerified":false'
echo 'One-shot synthetic pilot wire: separate tokens, replay rejection and LED restoration verified'
response=$(jailed_client --feedback-pilot-prepare rumble 0)
challenge=$(printf '%s\n' "$response" | sed -n 's/.*"challenge":"\([0-9a-f]*\)".*/\1/p')
[ "${#challenge}" = 32 ]
response=$(jailed_client --feedback-pilot-arm "$challenge" confirmed)
session=$(printf '%s\n' "$response" | sed -n 's/.*"session":"\([0-9a-f]*\)".*/\1/p')
[ "${#session}" = 32 ]
response=$(jailed_client --feedback-pilot-fire "$session" confirmed)
printf '%s\n' "$response" | grep -q '"adapterAttempted":true'
printf '%s\n' "$response" | grep -q '"physicalVerified":false'
sleep 1
jailed_client --feedback-pilot-status "$session" | grep -q '"motorActive":false'
sleep 5
response=$(jailed_client --feedback-pilot-status "$session")
printf '%s\n' "$response" | grep -q '"phase":"closed"'
printf '%s\n' "$response" | grep -q '"cleanup":0'
echo 'One-shot synthetic pilot wire: bounded pulse and nonrenewable lease verified'
kill "$pid"; wait "$pid"; pid=

# Retail webOS owns the final directory as the service UID/GID. The
# immutable parent entry, peer credentials and exact chroot still matter.
chown 5904:5000 "$jail"
chmod 0755 "$jail"
if "$broker" --serve-recovery "$name" 5904 5000 1; then exit 1; fi
if "$broker" --serve-feedback-simulation "$name" 5904 5000 1; then exit 1; fi
if "$broker" --serve "$name" 5905 5000 1; then exit 1; fi
if "$broker" --serve "$name" 5904 5001 1; then exit 1; fi
chmod 0775 "$jail"
if "$broker" --serve "$name" 5904 5000 1; then exit 1; fi
chmod 0755 "$jail"
chmod 0775 /var/palm/jail
if "$broker" --serve "$name" 5904 5000 1; then exit 1; fi
chmod 0755 /var/palm/jail
"$broker" --serve "$name" 5904 5000 30 >>"$log" 2>&1 & pid=$!
sleep 1
jailed_client --status | grep -q '"mode":"passive"'
"$broker" --probe-jail "$name" 5904 5000 | grep -q '"returnValue":true'
if "$broker" --client "$name" --ds3-bt-scan; then exit 1; fi
if setpriv --reuid=5904 --regid=5000 --clear-groups "$broker" --client "$name" --ds3-bt-scan; then exit 1; fi
jailed_client --xinput-inspect event999 3 1118 654 272 Controller '' usb /devices/nonexistent | grep -q '"errorCode":14'
chmod 0700 "$jail"
if jailed_client --status; then exit 1; fi
wait "$pid"; pid=
chmod 0755 "$jail"
echo 'Retail service-owned jail: passive-only, exact UID/GID, protected ancestors, and changed metadata verified'
