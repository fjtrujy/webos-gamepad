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
jailed_client --snapshot event999 3 1118 654 272 Controller '' usb /devices/nonexistent | grep -q '"errorCode":12'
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
jailed_client --xinput-inspect event999 3 1118 654 272 Controller '' usb /devices/nonexistent | grep -q '"errorCode":12'
jailed_client --xinput-activate event999 3 1118 654 272 Controller '' usb /devices/nonexistent token confirmed actuated | grep -q '"errorCode":12'
echo 'Explicit recovery mode rejects missing devices; passive mode rejects all recovery requests'
