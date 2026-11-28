#!/usr/bin/env bash
# Puts vendor/scda at the pinned commit with ps5/patches/scda.patch on top.
# Anything changed by hand in vendor/scda is lost: edit there, then refresh the patch with
#   git -C vendor/scda diff > ps5/patches/scda.patch
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
git -C "$root" submodule update --init vendor/scda
git -C "$root/vendor/scda" checkout -q -- .
git -C "$root/vendor/scda" apply "$root/ps5/patches/scda.patch"
