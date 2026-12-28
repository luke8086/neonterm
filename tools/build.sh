#!/usr/bin/env bash
#
# Copyright (c) 2026 luke8086
# Distributed under the terms of MIT License
#
# File: build.sh - Build NeonTerm in DOSBox-X
#

set -eu

LOG_PATH=build/MAKE.LOG
STATUS_PATH=build/STATUS

cd "$(dirname "$0")/.."

if ! command -v dosbox-x > /dev/null; then
    echo "$0: dosbox-x not found" >&2
    exit 1
fi

rm -f "$LOG_PATH" "$STATUS_PATH"

echo "Building NeonTerm, please wait..." >&2

timeout -s KILL 300 \
    dosbox-x \
        -silent \
        -fastlaunch \
        -nopromptfolder \
        -set "cpu cycles=999999" \
        -c "mount c ." \
        -c "c:" \
        -c "call env.bat" \
        -c "wmake -e $* > BUILD\\MAKE.LOG" \
        -c "if errorlevel 1 echo failed > BUILD\\STATUS" \
        -c "exit" \
        > /dev/null 2>&1 \
    || {
        echo "$0: DOSBox-X failed or timed out" >&2
        exit 1
    }

if [ ! -f "$LOG_PATH" ]; then
    echo "$0: no output from wmake" >&2
    exit 1
fi

tr -d '\r' < "$LOG_PATH"

if grep -q failed "$STATUS_PATH" 2> /dev/null; then
    echo "$0: wmake failed" >&2
    exit 1
fi
