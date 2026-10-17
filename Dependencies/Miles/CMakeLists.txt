set(MILES_SRC
    mss/mss.h
    MilesLoader.cpp
    MilesLoader.h
)

# x64: mss32.dll only exists as a 32-bit DLL. The Miles API the game uses is
# emulated on top of miniaudio instead (see MilesEmulation.h).
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    list(APPEND MILES_SRC
        MilesEmulation.cpp
        MilesEmulation.h
        miniaudio_impl.c
    )
endif()

add_library(deps_miles STATIC)

target_sources(deps_miles PRIVATE ${MILES_SRC})

target_include_directories(deps_miles PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/mss
)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    target_include_directories(deps_miles PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../x64-deps/miniaudio
    )
    target_compile_definitions(deps_miles PUBLIC GGC_MILES_EMULATION)
endif()

target_link_libraries(deps_miles PRIVATE
    depsi_always # Gives force included headers. Link early.
    deps_utility
)
