#!/usr/bin/env bash
#
# Copyright (c) 2026 luke8086
# Distributed under the terms of MIT License
#
# File: release.sh - Rebuild all and create NEONTERM.ZIP
#

set -eu

TAG=latest-release

cd "$(dirname "$0")/.."

if [ -n "$(git status --porcelain)" ]; then
    echo "$0: aborted due to uncommitted changes" >&2
    git status --short >&2
    exit 1
fi

./tools/clean.sh
./tools/build.sh

mkdir -p build/NEONTERM
cp -r NEONTERM.EXE NEONTERM.INI licenses build/NEONTERM/
(cd build && zip -rkX ../NEONTERM.ZIP NEONTERM)
cp serve.sh build/NEONTERM/
(cd build && zip -X ../NEONTERM.ZIP NEONTERM/serve.sh)

echo "Created NEONTERM.ZIP"
