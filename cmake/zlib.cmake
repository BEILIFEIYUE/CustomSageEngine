# Prefer the vendored snapshot in Dependencies/x64-deps so configure works on
# machines that cannot reach github.com; otherwise clone from GitHub.
# (FetchContent_Populate with an explicit SOURCE_DIR bypasses the
#  FETCHCONTENT_SOURCE_DIR_ZLIB override, hence the explicit probe here.)
set(ZLIB_DIR "")

foreach(_zlib_candidate IN ITEMS
        "${CMAKE_SOURCE_DIR}/Dependencies/x64-deps/zlib/ZLib"
        "${CMAKE_SOURCE_DIR}/Dependencies/x64-deps/zlib")
    if(EXISTS "${_zlib_candidate}/adler32.c")
        set(ZLIB_DIR "${_zlib_candidate}")
        break()
    endif()
endforeach()
unset(_zlib_candidate)

if(ZLIB_DIR)
    message(STATUS "zlib: using vendored source at ${ZLIB_DIR}")
else()
    set(ZLIB_DIR ${CMAKE_CURRENT_BINARY_DIR}/_deps/zlib-1.1.4-src/ZLib)

    FetchContent_Populate(zlib DOWNLOAD_EXTRACT_TIMESTAMP
        GIT_REPOSITORY https://github.com/TheSuperHackers/zlib-1.1.4
        GIT_TAG        ac753eee3990a2f592bd4807ff0b30ff572c2104
        SOURCE_DIR     ${ZLIB_DIR}
    )
endif()

add_library(libzlib STATIC)

target_sources(libzlib PRIVATE
    "${ZLIB_DIR}/adler32.c"
    "${ZLIB_DIR}/compress.c"
    "${ZLIB_DIR}/crc32.c"
    "${ZLIB_DIR}/gzio.c"
    "${ZLIB_DIR}/uncompr.c"
    "${ZLIB_DIR}/deflate.c"
    "${ZLIB_DIR}/trees.c"
    "${ZLIB_DIR}/zutil.c"
    "${ZLIB_DIR}/inflate.c"
    "${ZLIB_DIR}/infblock.c"
    "${ZLIB_DIR}/inftrees.c"
    "${ZLIB_DIR}/infcodes.c"
    "${ZLIB_DIR}/infutil.c"
    "${ZLIB_DIR}/inffast.c"
)

target_include_directories(libzlib PUBLIC ${ZLIB_DIR})

target_compile_definitions(libzlib PUBLIC Z_PREFIX)
