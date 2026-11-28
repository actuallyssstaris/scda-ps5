#!/usr/bin/env bash
# Turns the game's xbe into C++ under generated/game. Runs on the build machine, never the console:
# on PC the game does this at first launch, a title can't run a compiler.
#   ps5/tools/recomp.sh /path/to/default.xbe
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
xbe=${1:-$root/assets/default.xbe}
[[ -f $xbe ]] || { echo "no xbe at $xbe (pass the path to default.xbe from your copy)" >&2; exit 2; }

host=$root/build/host
cmake -S "$root/ps5/host" -B "$host" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ >/dev/null
ninja -C "$host" xbe_recomp

# the xbe the title is made from, checked at boot like the PC build does
mkdir -p "$root/generated"
sha1sum "$xbe" | cut -c1-40 > "$root/generated/game.sha1"
"$host/xbe_recomp" "$root/vendor/scda/config/scda_v2.toml" "$xbe" "$root/generated/game"
