#!/bin/sh
# Fetches READ-ONLY reference copies of upstream projects at pinned commits, outside the repository.
# Nothing fetched here is built into openvelo; files we adopt are copied explicitly and listed in UPSTREAM.md.
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
DEST=${OPENVELO_REF:-${XDG_CACHE_HOME:-$HOME/.cache}/openvelo-reference}
mkdir -p "$DEST"
get() { # name url commit
    if [ ! -d "$DEST/$1/.git" ]; then git clone --quiet "$2" "$DEST/$1"; fi
    git -C "$DEST/$1" fetch --quiet origin
    git -C "$DEST/$1" checkout --quiet "$3"
    echo "$1 @ $(git -C "$DEST/$1" rev-parse HEAD)"
}
get c606-oss     https://github.com/HighwayStar/c606-oss   ec9f1ee6ef88bda847091ef94180399831e63f87
get c700-pro-oss https://github.com/dhiwarya/C700-pro-oss  5ed46b3eb06cea24e6867ec05c2e0419935f7d60
echo "reference copies in $DEST"
