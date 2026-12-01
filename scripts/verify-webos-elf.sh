#!/bin/sh
set -eu

binary=$1
export LC_ALL=C
header=$(readelf -h "$binary")
printf '%s\n' "$header" | grep -Eq 'Class:.*ELF32'
printf '%s\n' "$header" | grep -Eq 'Machine:.*ARM$'
printf '%s\n' "$header" | grep -Eq 'Flags:.*Version5 EABI, soft-float ABI'
readelf -l "$binary" | grep -F '[Requesting program interpreter: /lib/ld-linux.so.3]'
dynamic=$(readelf -d "$binary")
if printf '%s\n' "$dynamic" | grep -Eq '\((RPATH|RUNPATH)\)'; then
    echo "Unexpected runtime library path" >&2
    exit 1
fi
needed=$(printf '%s\n' "$dynamic" | sed -n 's/.*(NEEDED).*\[\(.*\)\].*/\1/p')
allowed=libc.so.6
# Monotonic readers and broker use clock_gettime (librt on older glibc).
# Only explicitly opted-in executables can link librt; all others stay libc-only.
if [ "${2:-}" = "--allow-librt" ]; then
    needed=$(printf '%s\n' "$needed" | sort)
    if [ "$needed" != "libc.so.6" ]; then
        allowed=$(printf 'libc.so.6\nlibrt.so.1')
    fi
fi
# The separate operator-only DS3 pilot uses the retail Luna/PBNJSON ABI.
# Never broaden the dependencies allowed for the normal broker or IPK.
if [ "${2:-}" = "--allow-webos-ds3-pilot" ]; then
    needed=$(printf '%s\n' "$needed" | sort)
    allowed=$(printf 'libc.so.6\nlibglib-2.0.so.0\nlibluna-service2.so.3\nlibpbnjson_c.so.2\nlibrt.so.1')
fi
if [ "$needed" != "$allowed" ]; then
    echo "Unexpected dynamic dependencies: $needed" >&2
    exit 1
fi
# The primary target provides glibc 2.24. Reject newer or private symbols.
readelf -V "$binary" | awk '
    /Name: GLIBC_/ {
        for (i = 1; i < NF; i++) if ($i == "Name:") {
            version = $(i+1)
            if (version !~ /^GLIBC_[0-9]+\.[0-9]+(\.[0-9]+)?$/) exit 1
            sub(/^GLIBC_/, "", version)
            split(version, part, ".")
            if (part[1]+0 > 2 || (part[1]+0 == 2 && part[2]+0 > 24)) exit 1
            seen = 1
        }
    }
    END { if (!seen) exit 1 }
'
echo "Verified ARM EABI5 soft-float, allowed dependencies, glibc <= 2.24: $binary"
