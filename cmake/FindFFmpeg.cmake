# FindFFmpeg.cmake — locate FFmpeg libraries and headers
# Sets: FFmpeg::avformat, FFmpeg::avcodec, FFmpeg::avutil, FFmpeg::swscale,
#       FFmpeg::swresample

find_path(FFMPEG_INCLUDE_DIR
    NAMES libavformat/avformat.h
    PATH_SUFFIXES include
)

find_library(FFMPEG_avformat_LIBRARY NAMES avformat)
find_library(FFMPEG_avcodec_LIBRARY NAMES avcodec)
find_library(FFMPEG_avutil_LIBRARY NAMES avutil)
find_library(FFMPEG_swscale_LIBRARY NAMES swscale)
# libavcodec (dekodér Opus) na swresample interně volá — u dynamických
# .dylib (Homebrew) se to vyřeší samo přes load-command závislosti, ale
# statické .a (vcpkg) žádné vlastní závislosti nenesou, takže bez
# explicitního slinkování skončí build chybou "undefined symbols: _swr_*".
find_library(FFMPEG_swresample_LIBRARY NAMES swresample)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(FFmpeg DEFAULT_MSG
    FFMPEG_INCLUDE_DIR
    FFMPEG_avformat_LIBRARY
    FFMPEG_avcodec_LIBRARY
    FFMPEG_avutil_LIBRARY
    FFMPEG_swscale_LIBRARY
    FFMPEG_swresample_LIBRARY
)

if (FFmpeg_FOUND)
    if (NOT TARGET FFmpeg::avformat)
        add_library(FFmpeg::avformat UNKNOWN IMPORTED)
        set_target_properties(FFmpeg::avformat PROPERTIES
            IMPORTED_LOCATION "${FFMPEG_avformat_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
        )
    endif ()

    if (NOT TARGET FFmpeg::avcodec)
        add_library(FFmpeg::avcodec UNKNOWN IMPORTED)
        set_target_properties(FFmpeg::avcodec PROPERTIES
            IMPORTED_LOCATION "${FFMPEG_avcodec_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
        )
    endif ()

    if (NOT TARGET FFmpeg::avutil)
        add_library(FFmpeg::avutil UNKNOWN IMPORTED)
        set_target_properties(FFmpeg::avutil PROPERTIES
            IMPORTED_LOCATION "${FFMPEG_avutil_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
        )
    endif ()

    if (NOT TARGET FFmpeg::swscale)
        add_library(FFmpeg::swscale UNKNOWN IMPORTED)
        set_target_properties(FFmpeg::swscale PROPERTIES
            IMPORTED_LOCATION "${FFMPEG_swscale_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
        )
    endif ()

    if (NOT TARGET FFmpeg::swresample)
        add_library(FFmpeg::swresample UNKNOWN IMPORTED)
        set_target_properties(FFmpeg::swresample PROPERTIES
            IMPORTED_LOCATION "${FFMPEG_swresample_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
        )
    endif ()
endif ()

mark_as_advanced(
    FFMPEG_INCLUDE_DIR
    FFMPEG_avformat_LIBRARY
    FFMPEG_avcodec_LIBRARY
    FFMPEG_avutil_LIBRARY
    FFMPEG_swscale_LIBRARY
    FFMPEG_swresample_LIBRARY
)
