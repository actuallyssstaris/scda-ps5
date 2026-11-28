# The console build. Configure with the prospero toolchain:
#   cmake -S ps5 -B build/ps5 -G Ninja -DCMAKE_TOOLCHAIN_FILE=ps5/cmake/prospero.cmake
# Needs generated/game from ps5/tools/recomp.sh and vendor/scda patched by ps5/tools/patch.sh.
cmake_minimum_required(VERSION 3.25)
project(scda_ps5 C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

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
    ${SCDA}/src/app/fps_counter.cpp
    ${SCDA}/src/app/translations.cpp
    ${SCDA}/src/gpu/shaders.cpp
    ${SCDA}/src/gpu/texture.cpp
    ${SCDA}/src/xdk/bink.cpp
    ${SCDA}/src/xdk/communicator.cpp
    ${SCDA}/src/xdk/crt_math.cpp
    ${SCDA}/src/xdk/dsound.cpp
    ${SCDA}/src/xdk/xapi.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guest_memory.cpp)
# the image's hooks, all but the exit menu (it posts to the window)
file(GLOB GAME_SOURCES CONFIGURE_DEPENDS ${SCDA}/src/game/*.cpp)
list(FILTER GAME_SOURCES EXCLUDE REGEX "/exit_menu\\.cpp$")
list(APPEND CORE_SOURCES ${GAME_SOURCES})
add_library(scda_core STATIC ${CORE_SOURCES})
target_include_directories(scda_core PRIVATE ${SCDA}/src ${GEN} ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(scda_core PRIVATE -O2 -fno-strict-aliasing)
