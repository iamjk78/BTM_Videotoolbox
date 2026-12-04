cmake_minimum_required(VERSION 3.21)

# vcpkg toolchain — musí být PŘED project(). Nastaví CMAKE_TOOLCHAIN_FILE,
# pokud je vcpkg dostupný; jinak se použijí systémové knihovny.
include(${CMAKE_CURRENT_LIST_DIR}/cmake/vcpkg-toolchain.cmake)

project(BTMVideotoolbox VERSION 0.2.24 LANGUAGES CXX C)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/cmake)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Varování překladače. Platí jen na cíle sestavované v tomhle projektu
# (Qt i FFmpeg jsou imported targety, ty se odsud nepřekládají), takže
# hlášky chodí výhradně z vlastního kódu. Zatím bez -Werror — až bude
# build trvale čistý, dává smysl ho zapnout aspoň v CI.
if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra)
endif()

find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    OpenGL
    OpenGLWidgets
    Concurrent
    Network
)

# Workaround: nejnovější macOS SDK odstranily legacy framework AGL, ale
# imported targety OpenGL::GL / Qt6::OpenGL ho stále mohou uvádět v link
# interface → "ld: framework 'AGL' not found". Odstraníme AGL z těchto
# targetů; moderní OpenGL (přes QOpenGLFunctions) ho nepotřebuje.
if(APPLE)
    foreach(_gl_target OpenGL::GL Qt6::OpenGL)
        if(TARGET ${_gl_target})
            get_target_property(_gl_libs ${_gl_target} INTERFACE_LINK_LIBRARIES)
            if(_gl_libs)
                list(FILTER _gl_libs EXCLUDE REGEX "[Aa][Gg][Ll]")
                set_target_properties(${_gl_target} PROPERTIES
                    INTERFACE_LINK_LIBRARIES "${_gl_libs}")
            endif()
        endif()
    endforeach()
endif()

# FFmpeg (libavformat, libavcodec, libavutil, libswscale, libswresample)
find_package(FFmpeg REQUIRED
    COMPONENTS
    avformat
    avcodec
    avutil
    swscale
    swresample
)

add_subdirectory(src)
