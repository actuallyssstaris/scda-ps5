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
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gpu_none.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/compat/src/win32.cpp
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
