#!/bin/sh
#
# Copyright (c) 2026 luke8086
# Distributed under the terms of MIT License
#
# File: serve.sh - Serve a login shell on a serial port
#

set -eu

DEFAULT_SHELL=${SHELL:-/bin/sh}

speed=${NT_SPEED:-}
shell=${NT_SHELL:-$DEFAULT_SHELL}
device=${NT_DEVICE:-}

#
# Make sure socat is installed
#
if ! command -v socat > /dev/null; then
    echo "$0: socat not found, install it with your package manager" >&2
    exit 1
fi

#
# Make sure $NT_DEVICE and $NT_SPEED are set
#
if [ -z "$device" ] || [ -z "$speed" ]; then
    cat >&2 << EOF
Usage: NT_DEVICE=DEVICE NT_SPEED=SPEED [NT_SHELL=$DEFAULT_SHELL] $0

Serve a login shell on a serial port.

SPEED must match serial speed from NEONTERM.INI, e.g. 115200.

Typical device files of RS232-to-USB adapters:
  Linux: /dev/ttyUSB0, /dev/ttyS0
  Mac:   /dev/cu.CUSTOM-NAME
EOF

    exit 1
fi

#
# Make sure $NT_DEVICE exists
#
if [ ! -e "$device" ]; then
    echo "$0: $device not found" >&2
    exit 1
fi

#
# Make sure $NT_DEVICE is readable and writable
#
if [ ! -r "$device" ] || [ ! -w "$device" ]; then
    group=$(ls -ld "$device" | awk '{ print $4 }')
    user=$(id -un)

    cat >&2 << EOF
$0: no permission to use $device
Add '$user' to group '$group', then log out and back in
EOF

    exit 1
fi

#
# Prepare speed opts for socat
# Linux systems with musl or old glibc need different ones
#
socat_needs_bspeed() {
    if [ "$(uname -s)" != Linux ]; then
        return 1
    fi

    glibc=$(getconf GNU_LIBC_VERSION 2> /dev/null || true)

    case $glibc in
    "glibc 2."*)
        minor=${glibc#glibc 2.}
        minor=${minor%%.*}
        [ "$minor" -lt 42 ]
        ;;
    *)
        return 0
        ;;
    esac
}

if socat_needs_bspeed; then
    speed_opts="b$speed"
else
    speed_opts="ispeed=$speed,ospeed=$speed"
fi

#
# Run socat
#
echo "Serving a shell on $device at $speed bps..."

SHELL=$shell TERM=xterm-256color exec socat \
    "$device,raw,echo=0,$speed_opts,clocal=1,crtscts=1" \
    'SYSTEM:stty rows 34 cols 80; exec $SHELL -l,pty,setsid,ctty,stderr,sane'
