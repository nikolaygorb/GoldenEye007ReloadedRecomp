# goldeneye007reloadedrecomp - ReXGlue Recompiled Project
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
project(goldeneye007reloadedrecomp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Fix git symlinks on Windows (libmspack in SDK uses symlinks)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/fix_symlinks.cmake)

# CPU optimization presets
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/build_optimizations.cmake)

# Build ReXGlue SDK from source (git submodule)
set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rexglue-sdk" CACHE PATH "Path to rexglue-sdk source tree" FORCE)

# Enable both graphics backends
if(WIN32)
    set(REXGLUE_USE_D3D12 ON CACHE BOOL "Enable D3D12 graphics backend")
    set(REXGLUE_USE_D3D11 ON CACHE BOOL "Enable D3D11 graphics backend [experimental]")
endif()
set(REXGLUE_USE_VULKAN ON CACHE BOOL "Enable Vulkan graphics backend")

include(generated/rexglue.cmake)

set(GOLDENEYE007RELOADEDRECOMP_SOURCES
    src/main.cpp
    src/game_patches.cpp
    src/game_cvars.cpp
    src/fov/fov_hook.cpp
    src/fov/fov_settings.cpp
    src/mod/third_person.cpp
    src/mod/aim_assist.cpp
    src/mod/free_look.cpp
    src/mouse/mouse_look.cpp
    src/mouse/mouse_look_hook.cpp
    src/settings/catalog.cpp
    src/settings/config_rollback.cpp
    src/settings/compare/compare.cpp
    src/settings/compare/controls.cpp
    src/settings/compare/divider.cpp
    src/settings/compare/frame_settler.cpp
    src/settings/compare/layout.cpp
    src/settings/compare/options.cpp
    src/settings/compare/pad_input.cpp
    src/settings/compare/picture.cpp
    src/settings/compare/preview.cpp
    src/settings/compare/text.cpp
    src/settings/compare/upscaler_report.cpp
    src/settings/compare/viewer.cpp
    src/settings/input/capture.cpp
    src/settings/pages.cpp
    src/settings/session.cpp
    src/settings/persistence.cpp
    src/settings/enginex/hooks.cpp
    src/settings/enginex/main_menu.cpp
    src/settings/enginex/menu_pointer.cpp
    ${REXSDK_DIR}/src/launcher/launcher_manifest.cpp
    ${REXSDK_DIR}/src/launcher/launcher_settings.cpp
    ${REXSDK_DIR}/src/launcher/launcher_bindings.cpp
    src/render/aspect_ratio.cpp
    src/render/gpu_wait_hook.cpp
    src/render/shader_prepare_hooks.cpp
    src/render/post_effects.cpp
    src/render/engine/engine.cpp
    src/render/engine/scene_probe.cpp
    src/render/engine/render_hooks.cpp
    src/render/engine/fixes/physics_timing.cpp
    src/render/engine/fixes/input_latch_fix.cpp
    src/render/engine/fixes/qte_timing_fix.cpp
    src/render/engine/fixes/stick_corner_fix.cpp
    src/render/native_memory_hook.cpp)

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

rexglue_setup_target(goldeneye007reloadedrecomp GPU_PLUGINS xenos native)
target_link_libraries(goldeneye007reloadedrecomp PRIVATE fmt::fmt)
target_include_directories(goldeneye007reloadedrecomp PRIVATE
    ${REXSDK_DIR}/src/launcher
    ${REXSDK_DIR}/thirdparty/renderdoc)

# Stage updated plugin/runtime DLLs even when the executable did not relink.
add_custom_target(ge_stage_runtime
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:rexruntime> $<TARGET_FILE:rexgpu-native> $<TARGET_FILE:rexgpu-xenos>
            $<TARGET_FILE_DIR:goldeneye007reloadedrecomp>
    DEPENDS rexruntime rexgpu-native rexgpu-xenos
    VERBATIM)
add_dependencies(goldeneye007reloadedrecomp ge_stage_runtime)

rexglue_add_launcher(goldeneye007reloadedrecomp ICON_RC src/goldeneye007reloadedrecomp.rc)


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
