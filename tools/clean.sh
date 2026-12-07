#!/usr/bin/env bash
#
# Copyright (c) 2026 luke8086
# Distributed under the terms of MIT License
#
# File: clean.sh - Delete build artifacts
#

set -eu

cd "$(dirname "$0")/.."

git clean -fdX build
rm -f NEONTERM.EXE NEONTERM.ZIP NEONTERM.LOG
