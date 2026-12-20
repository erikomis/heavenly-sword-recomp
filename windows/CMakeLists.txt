# Separate Windows native build (x86_64, Vulkan by default with D3D12 fallback).
# Structured like android/CMakeLists.txt so Windows configuration, dependencies
# and Vulkan shader tooling stay cleanly separated from the macOS and Android
# builds.
#
# Recommended invocation (via tools/windows/build.ps1):
#   cmake -S windows -B build/windows-x64 -G Ninja \
#         -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl \
#         -DCMAKE_BUILD_TYPE=Release \
#         -DPS3RECOMP_DIR=<path/to/ps3recomp-hs> \
#         -DRECOMP_DIR=<path/to/recompiled/BCUS98132> \
#         -DSPU_DIR=<path/to/port/spu>
#
# Optional:
#   -DHS_WINDOWS_VULKAN=ON|OFF       Build the Vulkan RSX backend (default ON)
#   -DHS_GLSLANG_SOURCE=<dir>        Build glslang + SPIRV-Tools from source
#                                    (same layout as android/; otherwise uses
#                                    find_package(glslang CONFIG) from Vulkan SDK)
#   -DHS_FFMPEG_INCLUDE_DIR=<dir>    Enable run-time FFmpeg PAMF video decode
cmake_minimum_required(VERSION 3.20)
project(HeavenlySwordWindows C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "windows/ is the Windows native build (use port/ on macOS/Linux or android/ on Android)")
endif()

if(MSVC AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR
        "windows/ requires clang-cl (LLVM) rather than cl.exe: the ps3recomp "
        "runtime and lifted PPU/SPU code use __int128 and __atomic_* builtins.\n"
        "Pass -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl "
        "(or run tools/windows/build.ps1).")
endif()

option(HS_WINDOWS_VULKAN "Build Windows with the Vulkan RSX backend enabled (reuses the Android/Linux Vulkan renderer)" ON)

# Optional in-tree glslang + SPIRV-Tools (same tree as Android uses).
# When HS_GLSLANG_SOURCE is omitted, ps3recomp's CMakeLists looks up glslang
# via find_package(glslang CONFIG) (e.g. from the LunarG Vulkan SDK or vcpkg).
set(HS_GLSLANG_SOURCE "" CACHE PATH
    "Optional glslang source tree (with External/spirv-tools) to build HLSL->SPIR-V in-tree")
if(HS_WINDOWS_VULKAN AND HS_GLSLANG_SOURCE)
    if(NOT EXISTS "${HS_GLSLANG_SOURCE}/CMakeLists.txt")
        message(FATAL_ERROR "HS_GLSLANG_SOURCE does not point at a glslang source tree (${HS_GLSLANG_SOURCE})")
    endif()
    set(BUILD_SHARED_LIBS         OFF CACHE BOOL "" FORCE)
    set(ENABLE_HLSL               ON  CACHE BOOL "" FORCE)
    set(ENABLE_GLSLANG_BINARIES   OFF CACHE BOOL "" FORCE)
    set(ENABLE_SPVREMAPPER        OFF CACHE BOOL "" FORCE)
    set(GLSLANG_TESTS             OFF CACHE BOOL "" FORCE)
    set(GLSLANG_ENABLE_INSTALL    OFF CACHE BOOL "" FORCE)
    set(SPIRV_SKIP_EXECUTABLES    ON  CACHE BOOL "" FORCE)
    set(SPIRV_SKIP_TESTS          ON  CACHE BOOL "" FORCE)
    set(SPIRV_WERROR              OFF CACHE BOOL "" FORCE)
    set(SKIP_SPIRV_TOOLS_INSTALL  ON  CACHE BOOL "" FORCE)
    if(IS_DIRECTORY "${HS_GLSLANG_SOURCE}/External/spirv-tools/external/spirv-headers/include")
        set(ENABLE_OPT            ON  CACHE BOOL "" FORCE)
        set(BUILD_EXTERNAL        ON  CACHE BOOL "" FORCE)
    else()
        set(ENABLE_OPT            OFF CACHE BOOL "" FORCE)
        set(BUILD_EXTERNAL        OFF CACHE BOOL "" FORCE)
    endif()
    add_subdirectory("${HS_GLSLANG_SOURCE}" glslang EXCLUDE_FROM_ALL)
    foreach(t glslang SPIRV glslang-default-resource-limits SPIRV-Tools-static SPIRV-Tools-opt)
        if(TARGET ${t})
            target_compile_options(${t} PRIVATE /O2 /w)
        endif()
    endforeach()
    set(_glslang_shim "${CMAKE_BINARY_DIR}/glslang_shim")
    file(MAKE_DIRECTORY "${_glslang_shim}/glslang")
    if(NOT EXISTS "${_glslang_shim}/glslang/SPIRV")
        file(CREATE_LINK "${HS_GLSLANG_SOURCE}/SPIRV" "${_glslang_shim}/glslang/SPIRV" SYMBOLIC)
    endif()
    target_include_directories(SPIRV INTERFACE "$<BUILD_INTERFACE:${_glslang_shim}>")
endif()

if(HS_WINDOWS_VULKAN)
    set(PS3RECOMP_RSX_VULKAN ON CACHE BOOL "" FORCE)
else()
    set(PS3RECOMP_RSX_VULKAN OFF CACHE BOOL "" FORCE)
endif()

set(HS_FFMPEG_INCLUDE_DIR "" CACHE PATH
    "Optional FFmpeg headers directory (containing libavcodec/avcodec.h) for run-time PAMF decode")
if(HS_FFMPEG_INCLUDE_DIR)
    set(PS3RECOMP_FFMPEG_RUNTIME ON CACHE BOOL "" FORCE)
    set(PS3RECOMP_FFMPEG_INCLUDE_DIR "${HS_FFMPEG_INCLUDE_DIR}" CACHE PATH "" FORCE)
endif()

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../port" port)
