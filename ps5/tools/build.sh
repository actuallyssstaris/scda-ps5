#!/usr/bin/env bash
# Cross builds the title and packs it into dist/PPSA70741, as PS5_Vulkan's
# tools/build-radv-title.sh does for its RADV test title.
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
vk=${PS5_VULKAN:-$HOME/work/PS5_Vulkan}
sdk="$vk/.deps/native/ps5-payload-sdk"
native="$vk/tooling/native"
tool="$vk/build/host/ps5-native-tool"
radv=${RADV_ARCHIVE:-$vk/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a}
param="$root/ps5/sce_sys/param.json"
build="$root/build/ps5"
work="$build/link"

for file in "$tool" "$radv" "$sdk/bin/prospero-lld" "$vk/runtime/libc.prx"; do
    [[ -e $file ]] || { echo "missing $file" >&2; exit 2; }
done
[[ -d $root/generated/game ]] || { echo "run ps5/tools/recomp.sh first" >&2; exit 2; }

bash "$root/ps5/tools/setup-vkd3d.sh" > /dev/null
# vkd3d wants spirv/unified1 on its include path, and /usr/include itself can't go there
spirv=${SPIRV_HEADERS:-/usr/include/spirv}
[[ -f $spirv/unified1/spirv.h ]] || { echo "no SPIR-V headers in $spirv (apt install spirv-headers)" >&2; exit 2; }
mkdir -p "$root/build/spirv-headers" && ln -sfn "$spirv" "$root/build/spirv-headers/spirv"

cmake -S "$root/ps5" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$root/ps5/cmake/prospero.cmake" -DPS5_VULKAN="$vk" > /dev/null
ninja -C "$build"

mkdir -p "$work/obj" "$work/stubs"
cc() { PS5_PAYLOAD_SDK="$sdk" sh "$vk/tooling/prospero-clang18" "$@"; }
for unit in app_crt app_cpp_runtime; do
    cc -std=c++20 -O2 -fno-exceptions -fno-rtti -c "$native/$unit.cpp" -o "$work/obj/$unit.o"
done
# RADV imports AGC; the system modules have it, these stubs only name it for the link
stub() {
    cc -std=c11 -O2 -fPIC -c "$vk/$2" -o "$work/obj/$1_stub.o"
    "$sdk/bin/prospero-lld" --shared -soname "$1.prx" -o "$work/stubs/$1.so" "$work/obj/$1_stub.o"
}
stub libSceAgc vendor/ps5/sdk/stubs/agc_canary_link_stub.c
stub libSceAgcDriver vendor/ps5/sdk/stubs/agc_driver_canary_link_stub.c

source "$vk/tools/radv-link.sh"
radv_link_recipe "$vk" "$sdk" "$radv" || exit 2
# --no-dynamic-linker: Mesa's dispatch tables leave thousands of weak references unresolved, and
# without it each becomes an import the converter can't find (PS5_Vulkan docs/M5_PHASE_B.md)
"$sdk/bin/prospero-lld" "${radv_linker_script[@]}" --eh-frame-hdr --no-dynamic-linker "${radv_link_flags[@]}" \
    --version-script "$native/app-symbols.map" --exclude-libs=ALL \
    -e _start -o "$work/llvm-pie.elf" \
    "$work/obj/app_crt.o" "$work/obj/app_cpp_runtime.o" \
    --start-group "$build/libscda_core.a" "$build/libscda_code.a" "$build/libvkd3d.a" --end-group \
    "$work/stubs/libSceAgc.so" "$work/stubs/libSceAgcDriver.so" \
    "${radv_link_inputs[@]}" \
    --as-needed "$sdk"/target/lib/*.so
"$tool" link --in "$work/llvm-pie.elf" --out "$work/eboot.elf" \
    --stub-dir "$sdk/target/lib" --stub "$work/stubs/libSceAgc.so" \
    --stub "$work/stubs/libSceAgcDriver.so" --module-sdk 0x02000009 \
    --companion-sdk 0x08050001 --file-name eboot.elf

title=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["titleId"])' "$param")
app="$root/dist/$title"
rm -rf -- "$app"
mkdir -p "$app/sce_sys" "$app/sce_module"
"$tool" self --sign --in "$work/eboot.elf" --out "$app/eboot.bin" --magic 0x1D3D154F
cp "$param" "$root/ps5/sce_sys/icon0.png" "$app/sce_sys/"
cp "$vk/runtime/libc.prx" "$app/sce_module/"
"$tool" self --inspect --file "$app/eboot.bin" > /dev/null
echo "$app ($(stat -c %s "$app/eboot.bin") bytes)"
