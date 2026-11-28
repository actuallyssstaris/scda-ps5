#!/usr/bin/env bash
# Unpacks vkd3d 2.1 into .deps/vkd3d with ps5/patches/vkd3d.patch, then builds it once for this
# machine in build/vkd3d-host. The console build takes its bison/flex output and version header
# from there. Same arrangement as PS5_MarioGalaxy's setup-vkd3d.sh (GPL-3.0, griches).
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
version=2.1
deps=$root/.deps
src=$deps/vkd3d
host=$root/build/vkd3d-host
patch=$root/ps5/patches/vkd3d.patch
stamp="$version $(sha256sum "$patch" | cut -c1-16)"

if [[ $(cat "$src/.stamp" 2>/dev/null) != "$stamp" ]]; then
    mkdir -p "$deps/dl"
    tarball=$deps/dl/vkd3d-$version.tar.xz
    [[ -f $tarball ]] || curl -fsSL -o "$tarball" "https://dl.winehq.org/vkd3d/source/vkd3d-$version.tar.xz"
    rm -rf "$src" "$deps/vkd3d-$version"
    tar -xf "$tarball" -C "$deps"
    mv "$deps/vkd3d-$version" "$src"
    patch -d "$src" -p1 --quiet < "$patch"
    echo "$stamp" > "$src/.stamp"
    rm -rf "$host"
fi

if [[ $(cat "$host/.stamp" 2>/dev/null) != "$stamp" ]]; then
    rm -rf "$host" && mkdir -p "$host"
    cp -a "$src" "$host/src"
    (
        cd "$host/src"
        ./configure CC=gcc --disable-tests --disable-doxygen-doc --without-ncurses --without-xcb \
            > ../configure.log 2>&1 || { tail -30 ../configure.log >&2; exit 1; }
        make -j"$(nproc)" > ../make.log 2>&1 || { tail -30 ../make.log >&2; exit 1; }
    )
    echo "$stamp" > "$host/.stamp"
fi
echo "$host/src"
