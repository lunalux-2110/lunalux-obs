# simde — the one header-only dependency libobs's *public* headers need.
#
# On anything that is not x86, `libobs/util/sse-intrin.h` maps SSE2
# intrinsics onto the host's own SIMD through simde, and it does so in a
# header `obs.h` pulls in transitively. So a plugin on Apple Silicon cannot
# compile without simde on the include path, even though the plugin itself
# contains no intrinsics. OBS's own build gets it from the obs-deps bundle;
# this build finds it or fetches it.
#
# Found first, fetched second, deliberately in that order: a machine that
# already has simde (Homebrew, a system package, a CI image) should use it,
# and only a machine that does not should pay for a clone.

set(SIMDE_VERSION "v0.8.2" CACHE STRING "simde tag to fetch if none is installed")

function(lunalux_find_simde OUT_INCLUDE_DIR)
    find_path(SIMDE_INCLUDE_DIR
        NAMES simde/x86/sse2.h
        HINTS /opt/homebrew/include /usr/local/include /usr/include
        DOC "Directory containing simde/x86/sse2.h")

    if(SIMDE_INCLUDE_DIR)
        message(STATUS "Using installed simde at ${SIMDE_INCLUDE_DIR}")
        set(${OUT_INCLUDE_DIR} "${SIMDE_INCLUDE_DIR}" PARENT_SCOPE)
        return()
    endif()

    set(_root "${CMAKE_BINARY_DIR}/simde-${SIMDE_VERSION}")
    if(NOT EXISTS "${_root}/simde/x86/sse2.h")
        message(STATUS "Fetching simde ${SIMDE_VERSION}")
        file(REMOVE_RECURSE "${_root}")
        execute_process(
            COMMAND git clone --depth 1 --branch "${SIMDE_VERSION}"
                    https://github.com/simd-everywhere/simde "${_root}"
            RESULT_VARIABLE _clone
            OUTPUT_QUIET)
        if(NOT _clone EQUAL 0)
            message(FATAL_ERROR
                "Could not fetch simde ${SIMDE_VERSION}. Install it instead "
                "(`brew install simde`) or pass -DSIMDE_INCLUDE_DIR=... .")
        endif()
    endif()
    set(${OUT_INCLUDE_DIR} "${_root}" PARENT_SCOPE)
endfunction()
