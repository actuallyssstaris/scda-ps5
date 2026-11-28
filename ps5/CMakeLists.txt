# The console build. Configure with the prospero toolchain:
#   cmake -S ps5 -B build/ps5 -G Ninja -DCMAKE_TOOLCHAIN_FILE=ps5/cmake/prospero.cmake
# Needs generated/game from ps5/tools/recomp.sh and vendor/scda patched by ps5/tools/patch.sh.
cmake_minimum_required(VERSION 3.25)
project(scda_ps5 C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(tomlplusplus GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git GIT_TAG v3.4.0 GIT_SHALLOW TRUE)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.91.0 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(tomlplusplus imgui)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(SCDA ${ROOT}/vendor/scda)
set(GEN ${ROOT}/generated/game)
if(NOT EXISTS ${GEN}/x86_func_mapping.cpp)
    message(FATAL_ERROR "no recompiled code in ${GEN}, run ps5/tools/recomp.sh first")
endif()

# the recompiled game: no host headers beyond x86_ops.h, warnings off as upstream has them
file(GLOB CODE_SOURCES CONFIGURE_DEPENDS ${GEN}/x86_recomp.*.cpp)
add_library(scda_code STATIC ${CODE_SOURCES} ${GEN}/x86_func_mapping.cpp)
target_include_directories(scda_code PRIVATE ${SCDA}/src ${GEN})
target_compile_definitions(scda_code PRIVATE X86_GAME_CODE)
target_compile_options(scda_code PRIVATE -O2 -fno-strict-aliasing -w)

# the host side that builds for the console so far; the rest follows as it's ported
set(CORE_SOURCES
    ${SCDA}/src/core/log.cpp
    ${SCDA}/src/cpu/dispatch.cpp
    ${SCDA}/src/kernel/crypto.cpp
    ${SCDA}/src/kernel/disc.cpp
    ${SCDA}/src/kernel/files.cpp
    ${SCDA}/src/kernel/memory.cpp
    ${SCDA}/src/kernel/objects.cpp
    ${SCDA}/src/kernel/threads.cpp
    ${SCDA}/src/kernel/xboxkrnl.cpp
    ${SCDA}/src/kernel/boot.cpp
    ${SCDA}/src/app/game_files.cpp
    ${SCDA}/src/app/settings.cpp
    ${SCDA}/src/app/menu.cpp
    ${SCDA}/src/app/console.cpp
    ${SCDA}/src/core/input.cpp
    ${SCDA}/src/core/gyro.cpp
    ${SCDA}/src/xdk/d3d8.cpp
    ${SCDA}/src/app/fps_counter.cpp
    ${SCDA}/src/app/translations.cpp
    ${SCDA}/src/gpu/shaders.cpp
    ${SCDA}/src/gpu/texture.cpp
    ${SCDA}/src/xdk/bink.cpp
    ${SCDA}/src/xdk/communicator.cpp
    ${SCDA}/src/xdk/crt_math.cpp
    ${SCDA}/src/xdk/dsound.cpp
    ${SCDA}/src/xdk/xapi.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guest_memory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/pad_ps5.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/audio_ps5.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/offline.cpp
    ${SCDA}/src/gpu/d3d12.cpp
    ${SCDA}/src/gpu/render_thread.cpp
    ${SCDA}/src/gpu/pipeline_cache.cpp
    ${SCDA}/src/gpu/vertex.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/d3d12_ps5.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/dxgi_ps5.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/imgui_ps5.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/texturedumper_none.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/compat/src/win32.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/compat/src/handles.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx12.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp)
# the image's hooks
file(GLOB GAME_SOURCES CONFIGURE_DEPENDS ${SCDA}/src/game/*.cpp)
list(APPEND CORE_SOURCES ${GAME_SOURCES})
add_library(scda_core STATIC ${CORE_SOURCES})
# compat/include stands in for the Windows headers upstream includes
target_include_directories(scda_core PRIVATE ${SCDA}/src ${GEN} ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/compat/include ${imgui_SOURCE_DIR})
target_compile_options(scda_core PRIVATE -O2 -fno-strict-aliasing)
target_link_libraries(scda_core PRIVATE tomlplusplus::tomlplusplus)

# the xbe this build was recompiled from, checked at boot (app/game_files.cpp)
file(READ ${ROOT}/generated/game.sha1 XBE_SHA1)
string(STRIP "${XBE_SHA1}" XBE_SHA1)
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/xbe_sha1.cpp CONTENT "extern const char kImageSha1[] = \"${XBE_SHA1}\";\n")
target_sources(scda_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/xbe_sha1.cpp)

# vkd3d, Wine's Direct3D 12 on Vulkan, for upstream's renderer (ps5/tools/setup-vkd3d.sh).
# The parsers and version header come from the host build of the same tree; config.h is the console's.
set(VKD3D ${ROOT}/.deps/vkd3d)
set(VKD3D_HOST ${ROOT}/build/vkd3d-host/src)
if(NOT EXISTS ${VKD3D_HOST}/libs/vkd3d-shader/hlsl.tab.c)
    message(FATAL_ERROR "no vkd3d host build, run ps5/tools/setup-vkd3d.sh first")
endif()
set(VULKAN_HEADERS ${PS5_VULKAN}/../PS5_Mesa/include CACHE PATH "Vulkan headers matching the RADV build")
set(SPIRV_HEADERS ${ROOT}/build/spirv-headers CACHE PATH "a folder holding spirv/unified1")
file(GLOB VKD3D_COMMON ${VKD3D}/libs/vkd3d-common/*.c)
file(GLOB VKD3D_SHADER ${VKD3D}/libs/vkd3d-shader/*.c)
file(GLOB VKD3D_DEVICE ${VKD3D}/libs/vkd3d/*.c)
file(GLOB VKD3D_UTILS ${VKD3D}/libs/vkd3d-utils/*.c)
list(APPEND VKD3D_SHADER
    ${VKD3D_HOST}/libs/vkd3d-shader/hlsl.tab.c ${VKD3D_HOST}/libs/vkd3d-shader/hlsl.yy.c
    ${VKD3D_HOST}/libs/vkd3d-shader/preproc.tab.c ${VKD3D_HOST}/libs/vkd3d-shader/preproc.yy.c)
add_library(vkd3d STATIC ${VKD3D_COMMON} ${VKD3D_SHADER} ${VKD3D_DEVICE} ${VKD3D_UTILS})
target_include_directories(vkd3d PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/vkd3d ${VKD3D}/include ${VKD3D}/include/private
    ${VKD3D_HOST}/include/private ${VKD3D}/libs/vkd3d-shader ${VKD3D_HOST}/libs/vkd3d-shader
    ${VULKAN_HEADERS} ${SPIRV_HEADERS})
# COM methods as plain System V calls on both sides, and our own D3D12CreateDevice (src/d3d12_ps5.cpp)
target_compile_definitions(vkd3d PRIVATE HAVE_CONFIG_H VKD3D_SYSV_ABI VKD3D_UTILS_PS5 _GNU_SOURCE)
target_compile_options(vkd3d PRIVATE -std=gnu11 -w)
set_source_files_properties(${VKD3D_SHADER} PROPERTIES
    COMPILE_DEFINITIONS "LIBVKD3D_SHADER_SOURCE;VKD3D_DEBUG_ENV=VKD3D_SHADER_DEBUG")
set_source_files_properties(${VKD3D_DEVICE} PROPERTIES COMPILE_DEFINITIONS LIBVKD3D_SOURCE)
set_source_files_properties(${VKD3D_UTILS} PROPERTIES COMPILE_DEFINITIONS LIBVKD3D_UTILS_SOURCE)

# the renderer sees vkd3d's Direct3D 12 headers through compat/include
target_include_directories(scda_core PRIVATE ${VKD3D}/include ${VULKAN_HEADERS})
# render_thread.cpp compares draw state with SSE4.1, which Zen 2 has
set_source_files_properties(${SCDA}/src/gpu/render_thread.cpp PROPERTIES COMPILE_OPTIONS -msse4.1)
