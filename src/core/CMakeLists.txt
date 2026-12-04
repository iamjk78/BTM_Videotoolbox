add_library(btm_videotoolbox_core STATIC
    PathIO.hpp
    PathIO.cpp
    VideoMetadata.hpp
    FFmpegWrapper.hpp
    FFmpegWrapper.cpp
    FrameDecoder.hpp
    FrameDecoder.cpp
    FrameConverter.hpp
    FrameConverter.cpp
    FrameComparator.hpp
    FrameComparator.cpp
    ThumbnailGenerator.hpp
    ThumbnailGenerator.cpp
    HWAccelDetector.hpp
    HWAccelDetector.cpp
    ComparisonReport.hpp
    ComparisonEngine.hpp
    ComparisonEngine.cpp
    JpegQualityEstimator.hpp
    JpegQualityEstimator.cpp
    ImageToVideoEncoder.hpp
    ImageToVideoEncoder.cpp
    VideoEncoderCommon.hpp
    VideoEncoderCommon.cpp
    VideoToH26xEncoder.hpp
    VideoToH26xEncoder.cpp
    VideoMergeEncoder.hpp
    VideoMergeEncoder.cpp
    VideowallEncoder.hpp
    VideowallEncoder.cpp
    LedRingEncoder.hpp
    LedRingEncoder.cpp
    ComplexVideoEncoder.hpp
    ComplexVideoEncoder.cpp
    LedShopfrontEncoder.hpp
    LedShopfrontEncoder.cpp
    TrimExtendEncoder.hpp
    TrimExtendEncoder.cpp
    GifEncoder.hpp
    GifEncoder.cpp
    ImageResizeEncoder.hpp
    ImageResizeEncoder.cpp
    SystemUsageMonitor.hpp
    SystemUsageMonitor.cpp
)

target_include_directories(btm_videotoolbox_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(btm_videotoolbox_core PUBLIC
    FFmpeg::avformat
    FFmpeg::avcodec
    FFmpeg::avutil
    FFmpeg::swscale
    FFmpeg::swresample
    $<$<PLATFORM_ID:Windows>:psapi>
)

target_compile_definitions(btm_videotoolbox_core PRIVATE
    __STDC_CONSTANT_MACROS
)
