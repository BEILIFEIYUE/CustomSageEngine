# Prefer the vendored snapshot in Dependencies/x64-deps so configure works on
# machines that cannot reach github.com; otherwise clone from GitHub.
# (FetchContent_Populate with an explicit SOURCE_DIR bypasses the
#  FETCHCONTENT_SOURCE_DIR_LZHL override, hence the explicit probe here.)
set(LZHL_DIR "")

foreach(_lzhl_candidate IN ITEMS
        "${CMAKE_SOURCE_DIR}/Dependencies/x64-deps/lzhl/CompLibHeader"
        "${CMAKE_SOURCE_DIR}/Dependencies/x64-deps/lzhl")
    if(EXISTS "${_lzhl_candidate}/Lzhl.cpp")
        set(LZHL_DIR "${_lzhl_candidate}")
        break()
    endif()
endforeach()
unset(_lzhl_candidate)

if(LZHL_DIR)
    message(STATUS "lzhl: using vendored source at ${LZHL_DIR}")
else()
    set(LZHL_DIR ${CMAKE_CURRENT_BINARY_DIR}/_deps/lzhl-src/CompLibHeader)

    FetchContent_Populate(lzhl DOWNLOAD_EXTRACT_TIMESTAMP
        GIT_REPOSITORY https://github.com/TheSuperHackers/lzhl-1.0
        GIT_TAG        dfd96e2ca64adaddb35dd4ebadd6add7d5586783
        SOURCE_DIR     ${LZHL_DIR}
    )
endif()

add_library(liblzhl STATIC)

target_sources(liblzhl PRIVATE
    "${LZHL_DIR}/_huff.h"
    "${LZHL_DIR}/_lz.h"
    "${LZHL_DIR}/_lzhl.h"
    "${LZHL_DIR}/Huff.cpp"
    "${LZHL_DIR}/Lz.cpp"
    #"${LZHL_DIR}/Lzhl_tcp.cpp"
    #"${LZHL_DIR}/Lzhl_tcp.h"
    "${LZHL_DIR}/Lzhl.cpp"
    "${LZHL_DIR}/lzhl.h"
)

target_include_directories(liblzhl PUBLIC ${LZHL_DIR} ${LZHL_DIR}/..)
