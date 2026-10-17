# Prebuilt FFmpeg for the x64 build (Bink cutscenes through VideoDevice/FFmpeg).
#
# scripts/win64/fetch-ffmpeg.py downloads an LGPL shared build into
# Dependencies/x64-deps/ffmpeg (include/, lib/, bin/). When that folder exists,
# the build enables the FFmpeg video player (RTS_HAS_FFMPEG) and copies the
# FFmpeg DLLs next to the executables. Without it, cutscenes stay disabled as
# before (Bink only exists as a 32-bit DLL).

set(GGC_FFMPEG_DIR "${CMAKE_SOURCE_DIR}/Dependencies/x64-deps/ffmpeg")
set(GGC_FFMPEG_FOUND OFF)

if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND NOT RTS_BUILD_OPTION_FFMPEG
   AND EXISTS "${GGC_FFMPEG_DIR}/include/libavcodec/avcodec.h"
   AND EXISTS "${GGC_FFMPEG_DIR}/lib/avcodec.lib")
    set(GGC_FFMPEG_FOUND ON)
    set(GGC_FFMPEG_LIBS avformat avcodec avutil swscale swresample)

    add_library(ggc_ffmpeg INTERFACE)
    target_include_directories(ggc_ffmpeg INTERFACE "${GGC_FFMPEG_DIR}/include")
    foreach(lib IN LISTS GGC_FFMPEG_LIBS)
        target_link_libraries(ggc_ffmpeg INTERFACE "${GGC_FFMPEG_DIR}/lib/${lib}.lib")
    endforeach()

    file(GLOB GGC_FFMPEG_DLLS "${GGC_FFMPEG_DIR}/bin/*.dll")
    file(COPY ${GGC_FFMPEG_DLLS} DESTINATION "${CMAKE_BINARY_DIR}/GeneralsMD")
    message(STATUS "FFmpeg (x64 prebuilt): ${GGC_FFMPEG_DIR}")
else()
    message(STATUS "FFmpeg (x64 prebuilt): not found, cutscenes disabled (run scripts/win64/fetch-ffmpeg.py)")
endif()
