#!/usr/bin/env bash
#
# Copyright (c) 2026 luke8086
# Distributed under the terms of MIT License
#
# File: deploy.sh - Push NEONTERM.ZIP do GitHub
#

set -eu

TAG=latest-release

cd "$(dirname "$0")/.."

if [ ! -f NEONTERM.ZIP ]; then
    echo "$0: NEONTERM.ZIP not found" >&2
    exit 1
fi


git tag -f "$TAG"
git push origin "$TAG" --force
gh release upload "$TAG" NEONTERM.ZIP --clobber
gh release edit "$TAG" --notes "Last updated: `date -u`" --prerelease --latest
