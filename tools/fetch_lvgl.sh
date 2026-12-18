#!/bin/sh
# Fetches the pinned LVGL release into build/deps/lvgl and verifies the commit.
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
TAG=v9.2.2
COMMIT=7f07a129e8d77f4984fff8e623fd5be18ff42e74
cd "$(dirname "$0")/.."
DEST=build/deps/lvgl
if [ -d "$DEST/.git" ] && [ "$(git -C "$DEST" rev-parse HEAD)" = "$COMMIT" ]; then
    echo "LVGL $TAG already present"; exit 0
fi
mkdir -p build/deps
git clone --quiet --depth 1 --branch "$TAG" https://github.com/lvgl/lvgl "$DEST"
got=$(git -C "$DEST" rev-parse HEAD)
if [ "$got" != "$COMMIT" ]; then
    echo "LVGL commit mismatch: expected $COMMIT, got $got" >&2; exit 1
fi
echo "LVGL $TAG ($COMMIT) ready in $DEST"
