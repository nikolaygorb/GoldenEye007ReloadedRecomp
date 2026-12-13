# goldeneye007reloadedrecomp - ReXGlue Recompiled Project

cmake_minimum_required(VERSION 3.25)
project(goldeneye007reloadedrecomp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Fix git symlinks on Windows (libmspack in SDK uses symlinks)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/fix_symlinks.cmake)

# CPU optimization presets
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/build_optimizations.cmake)

# Build ReXGlue SDK from source (git submodule) and connect the project to
# codegen with the SDK's new project integration.
set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rexglue-sdk" CACHE PATH "Path to rexglue-sdk source tree" FORCE)
add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
rexglue_project(goldeneye007reloadedrecomp)

set(GOLDENEYE007RELOADEDRECOMP_SOURCES
    src/main.cpp
    src/game_patches.cpp
    src/game_settings.cpp
    src/fov/fov_hook.cpp
    src/fov/fov_settings.cpp
    src/mod/third_person.cpp
    src/mod/aim_assist.cpp
    src/mod/free_look.cpp
    src/physics_timing.cpp
    src/mouse/mouse_look.cpp
    src/mouse/mouse_look_hook.cpp
    src/render/gpu_wait_hook.cpp
    src/render/engine/engine.cpp
    src/render/engine/scene_probe.cpp
    src/render/engine/render_hooks.cpp)
# src/render/native_memory_hook.cpp is out: rex/kernel/crt/native_memory.h
# (the host memcpy/memset/memmove fast path) left the SDK with no direct
# replacement, so the recompiled guest routines run as they are.

if(WIN32)
    list(APPEND GOLDENEYE007RELOADEDRECOMP_SOURCES
        src/goldeneye007reloadedrecomp.rc
    )
endif()

if(WIN32)
    add_executable(goldeneye007reloadedrecomp WIN32 ${GOLDENEYE007RELOADEDRECOMP_SOURCES})
else()
    add_executable(goldeneye007reloadedrecomp ${GOLDENEYE007RELOADEDRECOMP_SOURCES})
endif()

rexglue_setup_target(goldeneye007reloadedrecomp)

# SDL looks for this file (name set by settings/mapping.toml's
# hid_mappings_file) next to the exe at startup to fill in gamepads it
# doesn't already recognize. Sourced from
# https://github.com/mdqinc/SDL_GameControllerDB, see settings/README.md.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/settings/gamecontrollerdb.txt")
    add_custom_command(TARGET goldeneye007reloadedrecomp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/settings/gamecontrollerdb.txt"
                "$<TARGET_FILE_DIR:goldeneye007reloadedrecomp>/gamecontrollerdb.txt"
        COMMENT "Copying gamecontrollerdb.txt next to goldeneye007reloadedrecomp.exe")
endif()
