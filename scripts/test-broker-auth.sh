#!/bin/sh
# Run only in a disposable Linux container with CAP_SYS_PTRACE and chroot.
set -eu
[ "$(id -u)" = 0 ] && [ -f /.dockerenv ] || { echo 'Disposable root container required' >&2; exit 1; }
broker=${1:?broker executable required}
jail=/var/palm/jail/com.fjtrujy.webosgamepad.service
[ ! -e "$jail" ] || { echo 'Refusing existing service jail' >&2; exit 1; }
command -v setpriv >/dev/null
mkdir -p "$jail"
log=$(mktemp)
name=wgp-pilot-0123456789abcdef
pid=
cleanup() {
    if [ -n "$pid" ]; then kill "$pid" 2>/dev/null || true; wait "$pid" || true; fi
    cat "$log"; rm -f "$log"; rmdir "$jail"
}
trap cleanup EXIT
"$broker" --serve "$name" 5904 5000 30 >"$log" 2>&1 & pid=$!
for n in 1 2 3 4 5; do grep -q 'BROKER READY' "$log" && break; sleep 1; done
grep -q 'BROKER READY' "$log"
"$broker" --probe-jail "$name" 5904 5000 | grep -q '"returnValue":true'
if "$broker" --client "$name"; then exit 1; fi
if "$broker" --probe-jail "$name" 5905 5000; then exit 1; fi
if "$broker" --probe-jail "$name" 5904 5001; then exit 1; fi
if setpriv --reuid=5904 --regid=5000 --clear-groups "$broker" --client "$name"; then exit 1; fi
"$broker" --probe-jail "$name" 5904 5000 | grep -q '"returnValue":true'
echo 'Broker peer credentials and jail identity verified'
