# ---------------------------------------------------------------------------
# Offline (vendored) third-party dependencies
# ---------------------------------------------------------------------------
# Several dependencies are normally cloned from GitHub at configure time:
#
#     gamespy  -> TheSuperHackers/GamespySDK
#     dx8      -> TheSuperHackers/min-dx8-sdk
#     stb      -> TheSuperHackers/stb
#     lzhl     -> TheSuperHackers/lzhl-1.0
#     zlib     -> TheSuperHackers/zlib-1.1.4
#     googletest / googlebenchmark (optional)
#
# On machines without access to github.com that configure step fails and the
# whole build stops before a single file is compiled.
#
# A snapshot of every dependency is therefore vendored under
# `Dependencies/x64-deps/`.  This module wires those snapshots up through the
# stock `FETCHCONTENT_SOURCE_DIR_<NAME>` mechanism, so `MakeAvailable()`
# consumes them instead of hitting the network.
#
# lzhl and zlib are special-cased: they use `FetchContent_Populate(... SOURCE_DIR
# ...)`, which bypasses the FETCHCONTENT_SOURCE_DIR_ override, so their own
# cmake modules probe for the vendored tree directly.
#
# Configure with -DRTS_OFFLINE_DEPS=OFF to ignore the snapshots and fetch from
# GitHub (useful when refreshing the snapshots themselves).
# ---------------------------------------------------------------------------

option(RTS_OFFLINE_DEPS
    "Use the vendored sources in Dependencies/x64-deps instead of cloning from GitHub"
    ON)

set(RTS_OFFLINE_DEPS_DIR "${CMAKE_SOURCE_DIR}/Dependencies/x64-deps"
    CACHE PATH "Location of the vendored third-party sources")

if(NOT RTS_OFFLINE_DEPS)
    return()
endif()

if(NOT IS_DIRECTORY "${RTS_OFFLINE_DEPS_DIR}")
    message(STATUS
        "offline-deps: RTS_OFFLINE_DEPS is ON but '${RTS_OFFLINE_DEPS_DIR}' does "
        "not exist; dependencies will be fetched from GitHub.")
    return()
endif()

# FetchContent upper-cases the dependency name when building the override
# variable, hence the SCREAMING_CASE entries below.
set(_rts_offline_names GAMESPY DX8         STB   LZHL    ZLIB    GOOGLETEST   GOOGLEBENCHMARK)
set(_rts_offline_dirs  gamespy  min-dx8-sdk stb   lzhl    zlib    googletest   googlebenchmark)

list(LENGTH _rts_offline_names _rts_offline_count)
math(EXPR _rts_offline_last "${_rts_offline_count} - 1")

foreach(_rts_i RANGE ${_rts_offline_last})
    list(GET _rts_offline_names ${_rts_i} _rts_name)
    list(GET _rts_offline_dirs  ${_rts_i} _rts_dir)
    set(_rts_path "${RTS_OFFLINE_DEPS_DIR}/${_rts_dir}")

    if(NOT IS_DIRECTORY "${_rts_path}")
        message(STATUS "offline-deps: '${_rts_dir}' not vendored, will be fetched")
        continue()
    endif()

    # Pre-set the cache entry so FetchContent_Declare/MakeAvailable skip the
    # download+update steps entirely.
    set(FETCHCONTENT_SOURCE_DIR_${_rts_name} "${_rts_path}" CACHE PATH
        "Vendored source for the '${_rts_name}' dependency" FORCE)
    message(STATUS "offline-deps: ${_rts_name} -> ${_rts_path}")
endforeach()
