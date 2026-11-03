# psp.cmake - PlayStation Portable (Allegrex) build branch for OptiCraft.
cmake_minimum_required(VERSION 3.21)

include(${CMAKE_SOURCE_DIR}/cmake/SourceSelection.cmake)

set(MC_LOG_LEVEL "0" CACHE STRING "Unified diagnostic verbosity: 0=off, 1=info, 2=debug, 3=trace")
set_property(CACHE MC_LOG_LEVEL PROPERTY STRINGS 0 1 2 3)

# SDK roots
if(NOT DEFINED PSPDEV)
    if(DEFINED ENV{PSPDEV})
        set(PSPDEV "$ENV{PSPDEV}")
    else()
        set(PSPDEV "/usr/local/pspdev")
    endif()
endif()

message(STATUS "PSP build: PSPDEV=${PSPDEV}")

# Enable ccache for fast compilation if available
find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
    message(STATUS "PSP build: Using ccache: ${CCACHE_PROGRAM}")
    set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
endif()

# Collect common and PSP platform sources recursively
mcbeta_collect_platform_sources(PSP_SOURCES psp)
mcbeta_exclude_remote_stats_sources(PSP_SOURCES)

# Minizip sources
set(PSP_MINIZIP_SOURCES
    "${CMAKE_SOURCE_DIR}/external/zlib/contrib/minizip/ioapi.c"
    "${CMAKE_SOURCE_DIR}/external/zlib/contrib/minizip/unzip.c"
)
list(APPEND PSP_SOURCES ${PSP_MINIZIP_SOURCES})
set_source_files_properties(${PSP_MINIZIP_SOURCES}
    PROPERTIES COMPILE_DEFINITIONS USE_FILE32API
)

# Same reason the Wii toolchain carries -DULONG_LONG_MAX (see
# cmake/wii_toolchain.cmake): newlib hides the C99 long-long limit macros in
# strict-ANSI C++, and minizip's ints.h #errors without one of them. The PSP
# build uses devkitPro's own pspdev.cmake toolchain file, so there is no
# _MACHDEP string of ours to extend -- the define goes on the whole build
# instead. C and C++ both: harmless for the C sources, which never needed it.
add_compile_definitions(ULONG_LONG_MAX=0xFFFFFFFFFFFFFFFFULL)

# Platform backends
mcbeta_select_platform_backends(PSP_SOURCES PSP GL PSP)

# Exclude unused network code
mcbeta_exclude_sources(PSP_SOURCES "[/\\]java[/\\]JavaNetwork\\.cpp$")

# Target executable
add_executable(OptiCraft ${PSP_SOURCES})

set_target_properties(OptiCraft PROPERTIES
    SUFFIX ".elf"
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
if(CCACHE_PROGRAM)
    set_target_properties(OptiCraft PROPERTIES
        C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}"
        CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}"
    )
endif()

target_include_directories(OptiCraft PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/src/pc"
    "${CMAKE_SOURCE_DIR}/src/psp"
    "${CMAKE_SOURCE_DIR}/src/net/minecraft/src"
    "${CMAKE_SOURCE_DIR}/src/mods"
    "${PSPDEV}/psp/include"
    "${PSPDEV}/psp/include/SDL2"
    "${PSPDEV}/psp/sdk/include"
    "${CMAKE_SOURCE_DIR}/external/stb"
    "${CMAKE_SOURCE_DIR}/external/miniaudio"
    "${CMAKE_SOURCE_DIR}/external/zlib/contrib/minizip"
)

target_compile_definitions(OptiCraft PRIVATE
    PSP=1
    __PSP__=1
    PSP_PLATFORM=1
    PLATFORM_PSP=1
    _PSP_FW_VERSION=600
    NO_SOUND=1
    MC_LOG_LEVEL=1
)

target_compile_options(OptiCraft PRIVATE
    -O2
    -pipe
    $<$<COMPILE_LANGUAGE:CXX>:-frtti>
    -fno-math-errno
    -fno-trapping-math
)

target_link_directories(OptiCraft PRIVATE
    "${PSPDEV}/psp/lib"
    "${PSPDEV}/psp/sdk/lib"
)

target_link_libraries(OptiCraft PRIVATE
    -Wl,-zmax-page-size=128
    SDL2main
    SDL2
    GL
    GLU
    pspvram
    pspaudio
    pspvfpu
    pspdisplay
    pspgu
    pspge
    psphprm
    pspctrl
    psppower
    atomic
    z
    m
    stdc++
)

# The 1.8.9 encryption (EncryptionAdapter_189) is compiled into the common
# sources on every platform, so this build needs a TLS library whether or not
# the login flow is reachable: without one the link dies on
# mbedtls_aes_crypt_cfb8. The root CMakeLists attaches the vendored stack only
# to the desktop target, and the console branches return() before that, so
# like cmake/3ds.cmake this links the portlib copies devkitPro ships under
# $PSPDEV/psp/lib. Found explicitly, with a hard error, so the failure mode is
# "the portlib is missing" here at configure time instead of an undefined
# reference 1100 objects later.
set(PSP_TLS_LIBS "")
foreach(_psp_tls_lib IN ITEMS mbedcrypto mbedx509 mbedtls)
    find_library(PSP_MBEDTLS_${_psp_tls_lib} NAMES ${_psp_tls_lib}
        HINTS "${PSPDEV}/psp/lib" NO_CMAKE_FIND_ROOT_PATH)
    if(NOT PSP_MBEDTLS_${_psp_tls_lib})
        message(FATAL_ERROR
            "PSP build: lib${_psp_tls_lib}.a not found under ${PSPDEV}/psp/lib.\n"
            "The 1.8.9 encryption calls into mbedTLS; the devkitPro portlibs\n"
            "package provides it.")
    endif()
    list(APPEND PSP_TLS_LIBS ${PSP_MBEDTLS_${_psp_tls_lib}})
endforeach()
target_link_libraries(OptiCraft PRIVATE ${PSP_TLS_LIBS})

# Generate EBOOT.PBP target
include("${PSPDEV}/psp/share/CreatePBP.cmake")
create_pbp_file(
    TARGET OptiCraft
    TITLE "OptiCraft Heritage"
    MEMSIZE 1
    OUTPUT_DIR "${CMAKE_BINARY_DIR}/bin/psp"
)
