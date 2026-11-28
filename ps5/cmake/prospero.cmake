# PS5 cross build: Clang 18 with the payload SDK from PS5_Vulkan, the same flags as its prospero-clang18 wrapper.
# cmake -DCMAKE_TOOLCHAIN_FILE=ps5/cmake/prospero.cmake -DPS5_VULKAN=~/work/PS5_Vulkan

set(CMAKE_SYSTEM_NAME FreeBSD)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES PS5_VULKAN)

if(NOT PS5_VULKAN)
    set(PS5_VULKAN "$ENV{PS5_VULKAN}")
endif()
if(NOT PS5_VULKAN)
    set(PS5_VULKAN "$ENV{HOME}/work/PS5_Vulkan")
endif()
set(PS5_SDK "${PS5_VULKAN}/.deps/native/ps5-payload-sdk")
if(NOT IS_DIRECTORY "${PS5_SDK}/target/include")
    message(FATAL_ERROR "no payload SDK in ${PS5_SDK}, run tools/setup-native-dependencies.sh in PS5_Vulkan")
endif()
set(PS5_VULKAN "${PS5_VULKAN}" CACHE PATH "PS5_Vulkan checkout")

find_program(PS5_CLANG NAMES clang-18 clang REQUIRED)
find_program(PS5_CLANGXX NAMES clang++-18 clang++ REQUIRED)
set(CMAKE_C_COMPILER ${PS5_CLANG})
set(CMAKE_CXX_COMPILER ${PS5_CLANGXX})
set(CMAKE_AR "${PS5_SDK}/bin/llvm-ar" CACHE FILEPATH "")
set(CMAKE_RANLIB "${PS5_SDK}/bin/llvm-ranlib" CACHE FILEPATH "")
set(CMAKE_C_COMPILER_TARGET x86_64-sie-ps5)
set(CMAKE_CXX_COMPILER_TARGET x86_64-sie-ps5)
set(CMAKE_SYSROOT "${PS5_SDK}")

# Exceptions on: the recompiled code unwinds guest SEH frames with C++ throw.
# IEEE denormals: the target's default assumes a flush-to-zero MXCSR the title doesn't have,
# and the x87 code the recompiler emits is exact about them anyway
set(_ps5_flags "-fexceptions -fvisibility-nodllstorageclass=default -fno-stack-protector -fno-plt -femulated-tls -fdenormal-fp-math=ieee -march=znver2")
set(CMAKE_C_FLAGS_INIT "-isystem ${PS5_SDK}/target/include ${_ps5_flags}")
set(CMAKE_CXX_FLAGS_INIT "-fcxx-exceptions -isystem ${PS5_SDK}/target/include/c++/v1 -isystem ${PS5_SDK}/target/include ${_ps5_flags}")

set(CMAKE_FIND_ROOT_PATH "${PS5_SDK}/target")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
