# vcpkg-toolchain.cmake — automatická integrace vcpkg, pokud je dostupný.
#
# Pořadí hledání vcpkg root:
#   1. -DVCPKG_ROOT=... (CMake cache)
#   2. Proměnná prostředí VCPKG_ROOT
#   3. Submodul ./vcpkg v repozitáři
#
# Pokud vcpkg není nalezen, konfigurace pokračuje se systémovými
# knihovnami (homebrew/apt) — vhodné pro lokální vývoj.

if(DEFINED CMAKE_TOOLCHAIN_FILE)
    # Toolchain už byl nastaven zvenčí — nepřepisujeme.
    return()
endif()

set(_vcpkg_root "")

# Pozn.: záměrně NEdetekujeme ENV{VCPKG_INSTALLATION_ROOT} — GitHub runnery
# ho mají nastavený na všech OS, což by nechtěně zaplo vcpkg i na Linux/macOS,
# kde používáme systémový FFmpeg (apt/brew). Na Windows se vcpkg zapíná tím,
# že se CMAKE_TOOLCHAIN_FILE předá explicitně (viz build.yml).
if(DEFINED VCPKG_ROOT AND EXISTS "${VCPKG_ROOT}")
    set(_vcpkg_root "${VCPKG_ROOT}")
elseif(DEFINED ENV{VCPKG_ROOT} AND EXISTS "$ENV{VCPKG_ROOT}")
    set(_vcpkg_root "$ENV{VCPKG_ROOT}")
elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../vcpkg/scripts/buildsystems/vcpkg.cmake")
    get_filename_component(_vcpkg_root "${CMAKE_CURRENT_LIST_DIR}/../vcpkg" ABSOLUTE)
endif()

if(_vcpkg_root)
    set(_toolchain "${_vcpkg_root}/scripts/buildsystems/vcpkg.cmake")
    if(EXISTS "${_toolchain}")
        message(STATUS "Using vcpkg toolchain: ${_toolchain}")
        set(CMAKE_TOOLCHAIN_FILE "${_toolchain}" CACHE STRING "vcpkg toolchain" FORCE)
        # Statické triplety pro zero-install distribuci
        if(WIN32)
            set(VCPKG_TARGET_TRIPLET "x64-windows-static" CACHE STRING "")
        elseif(APPLE)
            set(VCPKG_TARGET_TRIPLET "arm64-osx" CACHE STRING "")
        else()
            set(VCPKG_TARGET_TRIPLET "x64-linux" CACHE STRING "")
        endif()
    endif()
else()
    message(STATUS "vcpkg nenalezen — používám systémové knihovny (homebrew/apt).")
endif()
