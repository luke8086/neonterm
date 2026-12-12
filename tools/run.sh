#!/usr/bin/env bash
#
# Copyright (c) 2026 luke8086
# Distributed under the terms of MIT License
#
# File: run.sh - Run NeonTerm in DOSBox-X
#

set -eu

PORT=${PORT:-5150}

cd "$(dirname "$0")/.."

for cmd in dosbox-x socat; do
    if ! command -v "$cmd" > /dev/null; then
        echo "$0: $cmd not found" >&2
        exit 1
    fi
done

if [ ! -f NEONTERM.EXE ]; then
    echo "$0: NEONTERM.EXE not found, run tools/build.sh first" >&2
    exit 1
fi

COM=$(sed -n 's/^port *= *COM\([1-4]\).*/\1/p' NEONTERM.INI | head -n 1)
COM=${COM:-1}

TERM=xterm-256color socat \
    "TCP-LISTEN:$PORT,bind=127.0.0.1,reuseaddr" \
    "SYSTEM:stty rows 34 cols 80; exec ${SHELL:-/bin/sh} -l,pty,setsid,ctty,stderr,sane" &
SOCAT_PID=$!

trap 'kill "$SOCAT_PID" 2> /dev/null || true' EXIT

dosbox-x \
    -fastlaunch \
    -nopromptfolder \
    -set "serial serial$COM=nullmodem server:127.0.0.1 port:$PORT transparent:1 usedtr:1" \
    -set "cpu cycles=999999" \
    -set "dosbox quit warning=false" \
    -c "mount c ." \
    -c "c:" \
    -c "neonterm.exe" \
    -c "if not errorlevel 1 exit" \
    > /dev/null 2>&1
