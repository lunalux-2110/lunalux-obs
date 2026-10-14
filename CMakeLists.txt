# LunaLux OBS — an ST 2110-20 source for OBS Studio.
# Copyright (C) 2026 the LunaLux 2110 project. GPLv2-or-later; see LICENSE.
#
# arm64 macOS. The plugin is a C `obs-module` that links libobs (GPL) and a
# Rust staticlib from the sibling `lunalux-engine` repo (MIT arm — see
# NOTICE). Two toolchains, one artifact, and the build is deliberately
# ordinary CMake rather than the obs-plugintemplate: the template's macOS
# path fetches a whole prebuilt OBS dependency set to build against, and all
# this plugin needs is the public headers (cmake/FetchLibObs.cmake) and the
# framework the operator already has installed.

cmake_minimum_required(VERSION 3.24)

project(lunalux-obs VERSION 0.3.1 LANGUAGES C)

if(NOT APPLE OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
    message(FATAL_ERROR
        "LunaLux OBS builds for arm64 macOS only today. The receive path is the most "
        "Darwin-specific code in the project (ADR 0011/0012); see README.md on what "
        "the Windows and Linux question would take.")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
# 11.0 (Big Sur): there is no Apple Silicon Mac older than it, so this costs
# nothing. Matches the engine's own floor (scripts/lib-build.sh).
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "macOS deployment target")

# --- what we build against -------------------------------------------------

set(OBS_APP "/Applications/OBS.app" CACHE PATH "The OBS Studio to build against")
set(OBS_VERSION "" CACHE STRING "OBS version tag; read from OBS_APP when empty")
set(LUNALUX_ENGINE "${CMAKE_CURRENT_SOURCE_DIR}/../lunalux-engine"
    CACHE PATH "The lunalux-engine checkout to link")

if(NOT EXISTS "${OBS_APP}/Contents/Frameworks/libobs.framework")
    message(FATAL_ERROR "No libobs.framework under ${OBS_APP}. Set -DOBS_APP=... .")
endif()

if(OBS_VERSION STREQUAL "")
    execute_process(
        COMMAND /usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString"
                "${OBS_APP}/Contents/Info.plist"
        OUTPUT_VARIABLE OBS_VERSION
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE _plist)
    if(NOT _plist EQUAL 0 OR OBS_VERSION STREQUAL "")
        message(FATAL_ERROR "Could not read the OBS version from ${OBS_APP}; pass -DOBS_VERSION=...")
    endif()
endif()
message(STATUS "Building against OBS ${OBS_VERSION} at ${OBS_APP}")

include(cmake/FetchLibObs.cmake)
lunalux_fetch_libobs("${OBS_VERSION}" LIBOBS_INCLUDE_DIRS)

include(cmake/FetchSimde.cmake)
lunalux_find_simde(SIMDE_INCLUDE_DIRS)
list(APPEND LIBOBS_INCLUDE_DIRS "${SIMDE_INCLUDE_DIRS}")

# --- the engine staticlib --------------------------------------------------

include(cmake/BuildEngine.cmake)
lunalux_build_engine("${LUNALUX_ENGINE}" ENGINE_LIB ENGINE_INCLUDE_DIR)

# --- the plugin ------------------------------------------------------------

# OBS-12: which build this is, as `git describe` says it — the same form
# the engine's `lunalux_version()` and Bench's `/api/status` use, so the
# panel's three versions read alike. Every commit between releases shares
# `PROJECT_VERSION`, which is the ambiguity that has cost bench days; that
# stays the fallback (a source tarball has no git) and the bundle's own
# numeric version, which macOS wants as dotted numbers.
set(PLUGIN_VERSION "${PROJECT_VERSION}")
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" describe --tags --always --dirty
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE _described
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE _describe_result
        ERROR_QUIET)
    if(_describe_result EQUAL 0 AND NOT _described STREQUAL "")
        set(PLUGIN_VERSION "${_described}")
    endif()
    # Configure again when the repo moves, or the header keeps saying the
    # commit it was first configured at. The reflog is appended on every
    # commit, checkout and pull; `--git-dir` finds it in a worktree too.
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" rev-parse --absolute-git-dir
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE _git_dir
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    if(EXISTS "${_git_dir}/logs/HEAD")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_git_dir}/logs/HEAD")
    endif()
endif()
message(STATUS "Plugin version ${PLUGIN_VERSION}")

configure_file(src/plugin-version.h.in plugin-version.h @ONLY)

add_library(lunalux-obs MODULE
    src/plugin-main.c
    src/lunalux-source.c
    src/lunalux-output.c
    src/repack.c
    src/audio-fan.c
    src/audio-drift.c
    src/interface-name.c
    src/group-accept.c
    src/codec-choice.c
    src/carriage.c
    src/source-state.c
    src/report.c
    src/panel.c
    src/latency-trace.c
    src/lipsync.c
    src/runlog.c
    src/frame-hold.c
    src/twin.c)

target_include_directories(lunalux-obs PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}"
    "${ENGINE_INCLUDE_DIR}"
    ${LIBOBS_INCLUDE_DIRS})

target_compile_options(lunalux-obs PRIVATE -Wall -Wextra -Werror)

# `-framework libobs` records the same `@rpath/libobs.framework/...` load
# command OBS's own bundled plugins carry, and the frontend API's dylib
# declares itself as `@rpath/obs-frontend-api.dylib`, so linking the file by
# path records that name rather than this machine's. OBS supplies the rpath
# for both — nothing here needs an install_name fixup.
target_link_libraries(lunalux-obs PRIVATE
    "${ENGINE_LIB}"
    "-F${OBS_APP}/Contents/Frameworks"
    "-framework libobs"
    "${OBS_APP}/Contents/Frameworks/obs-frontend-api.dylib"
    "-framework CoreFoundation"
    "-framework Security"
    # `lunalux-surface` is in the engine staticlib's closure — it reaches
    # `lunalux-ffi` through `lunalux-stream`, whether or not this plugin
    # ever calls it — and its macOS half is IOSurface. A static archive
    # carries no link requirements of its own, so the framework has to be
    # named here or the bundle does not link at all.
    "-framework IOSurface")

set_target_properties(lunalux-obs PROPERTIES
    BUNDLE TRUE
    BUNDLE_EXTENSION "plugin"
    OUTPUT_NAME "lunalux-obs"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in"
    MACOSX_BUNDLE_BUNDLE_NAME "lunalux-obs"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.lunalux2110.obs"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")

# The locale OBS reads out of the bundle's Resources.
add_custom_command(TARGET lunalux-obs POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/data"
            "$<TARGET_BUNDLE_CONTENT_DIR:lunalux-obs>/Resources"
    COMMENT "Staging plugin data")

# Ad-hoc signature so the bundle loads on this machine and on any machine it
# is copied to by hand. A Developer ID signature, notarization and stapling
# are the .pkg's business (scripts/package.sh, and O-04).
add_custom_command(TARGET lunalux-obs POST_BUILD
    COMMAND codesign --force --sign - --timestamp=none
            "$<TARGET_BUNDLE_DIR:lunalux-obs>"
    COMMENT "Ad-hoc signing the plugin bundle")

# --- tests -----------------------------------------------------------------

enable_testing()
add_executable(test-audio-fan tests/test_audio_fan.c src/audio-fan.c)
target_include_directories(test-audio-fan PRIVATE src)
target_compile_options(test-audio-fan PRIVATE -Wall -Wextra -Werror)
add_test(NAME audio-fan COMMAND test-audio-fan)

# OBS-07: the drift loop against a model of the engine's ring, for simulated
# minutes. A few seconds of CPU; it is the only place two clocks can be made
# to disagree on demand.
add_executable(test-audio-drift tests/test_audio_drift.c src/audio-drift.c)
target_include_directories(test-audio-drift PRIVATE src)
target_compile_options(test-audio-drift PRIVATE -Wall -Wextra -Werror)
add_test(NAME audio-drift COMMAND test-audio-drift)

add_executable(test-repack tests/test_repack.c src/repack.c)
target_include_directories(test-repack PRIVATE src)
target_compile_options(test-repack PRIVATE -Wall -Wextra -Werror)
add_test(NAME repack COMMAND test-repack)

add_executable(test-group-accept tests/test_group_accept.c src/group-accept.c)
target_include_directories(test-group-accept PRIVATE src)
target_compile_options(test-group-accept PRIVATE -Wall -Wextra -Werror)
add_test(NAME group-accept COMMAND test-group-accept)

add_executable(test-interface-name tests/test_interface_name.c src/interface-name.c)
target_include_directories(test-interface-name PRIVATE src)
target_compile_options(test-interface-name PRIVATE -Wall -Wextra -Werror)
add_test(NAME interface-name COMMAND test-interface-name)

add_executable(test-source-state tests/test_source_state.c src/source-state.c)
target_include_directories(test-source-state PRIVATE src)
target_compile_options(test-source-state PRIVATE -Wall -Wextra -Werror)
add_test(NAME source-state COMMAND test-source-state)

# OBS-10: the codec picker's list, what a source advertises it can decode,
# and the verdict that refuses a rate the encoder cannot sustain.
add_executable(test-codec-choice tests/test_codec_choice.c src/codec-choice.c)
target_include_directories(test-codec-choice PRIVATE src)
target_compile_options(test-codec-choice PRIVATE -Wall -Wextra -Werror)
add_test(NAME codec-choice COMMAND test-codec-choice)

# OBS-13: what the node advertises is what the wire carries, and what each
# setting needs to reach the wire.
add_executable(test-carriage tests/test_carriage.c src/carriage.c)
target_include_directories(test-carriage PRIVATE src)
target_compile_options(test-carriage PRIVATE -Wall -Wextra -Werror)
add_test(NAME carriage COMMAND test-carriage)

# OBS-14: the panel's four lines as text, the report's layout, and the ring
# the plugin's own log lines are kept in for it.
add_executable(test-report tests/test_report.c src/report.c)
target_include_directories(test-report PRIVATE src)
target_compile_options(test-report PRIVATE -Wall -Wextra -Werror)
add_test(NAME report COMMAND test-report)

# LAT-02: the latency pattern's strip read off a plane, and the budget's
# stages, matching and text.
add_executable(test-latency-trace tests/test_latency_trace.c src/latency-trace.c)
target_include_directories(test-latency-trace PRIVATE src)
target_compile_options(test-latency-trace PRIVATE -Wall -Wextra -Werror)
add_test(NAME latency-trace COMMAND test-latency-trace)

# OBS-19: how long the output's picture waits for its sound, and the line
# of frames it waits in.
add_executable(test-lipsync tests/test_lipsync.c src/lipsync.c src/frame-hold.c)
target_include_directories(test-lipsync PRIVATE src)
target_compile_options(test-lipsync PRIVATE -Wall -Wextra -Werror)
add_test(NAME lipsync COMMAND test-lipsync)

# OBS-22: the PyroWave twin's pairing with the picture, and when a restarted
# stream goes on from where the last one left off. `twin.h` takes the
# engine's `LlSenderContinuity`, so the test sees the engine's header.
add_executable(test-twin tests/test_twin.c src/twin.c)
target_include_directories(test-twin PRIVATE src "${ENGINE_INCLUDE_DIR}")
target_compile_options(test-twin PRIVATE -Wall -Wextra -Werror)
add_test(NAME twin COMMAND test-twin)
