#!/usr/bin/env bash

# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Make a worktree for an implementation session: everything except re/ (CLEANROOM.md).
#
# Usage: tools/clean_worktree.sh BRANCH [BASE]   (BASE defaults to origin/trunk)
# Creates ../libspt-clean-BRANCH. Start the implementation session there, never in this checkout.
set -euo pipefail

branch=${1:?usage: tools/clean_worktree.sh BRANCH [BASE]}
base=${2:-origin/trunk}
root=$(git rev-parse --show-toplevel)
target="$(dirname "$root")/libspt-clean-$branch"

git -C "$root" worktree add --no-checkout -b "$branch" "$target" "$base"
git -C "$target" sparse-checkout set --no-cone '/*' '!/re/'
git -C "$target" checkout -q "$branch"

if [[ -e "$target/re" ]]; then
    echo "re/ is still there, not a clean worktree" >&2
    exit 1
fi
echo "$target"
echo "Start the implementation session there and tell it: You are a libspt implementation session."
