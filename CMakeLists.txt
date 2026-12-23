cmake_minimum_required(VERSION 3.21)

if (${CMAKE_SOURCE_DIR} STREQUAL ${CMAKE_BINARY_DIR})
    message(FATAL_ERROR
        "In-source builds not allowed.
        Please make a new directory (called a build directory) and run CMake from there.
        You may need to remove CMakeCache.txt."
    )
endif ()

project(wowdecomp CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (NOT MINGW OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    message(FATAL_ERROR "wowdecomp builds with clang for mingw-w64 (llvm-mingw): pass --toolchain cmake/toolchain/llvm-mingw-x86_64.cmake, or use build.sh.")
endif ()

# -fms-extensions: __try/__except and __declspec. -fms-volatile: volatile orders memory between threads, which the locks
# rely on. The three others: the code follows the original binary, which reads memory through other types, lets signed
# integers wrap and tests pointers it has already used.
add_compile_options(-fms-extensions -fms-volatile -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks)

# No toolchain DLL next to the executables.
add_link_options(-static)

# ThinLTO: a function can be inlined into the ones of another file or library. The cache keeps the machine code of the
# files a change does not reach from one link to the next.
option(WOWDECOMP_THIN_LTO "Optimize the Release build across files (ThinLTO)" ON)
if (WOWDECOMP_THIN_LTO)
    add_compile_options($<$<CONFIG:Release>:-flto=thin>)
    add_link_options($<$<CONFIG:Release>:-flto=thin> "$<$<CONFIG:Release>:-Wl,--thinlto-cache-dir=${CMAKE_BINARY_DIR}/lto-cache>")
endif ()

# RelWithDebInfo: a .pdb next to each executable, which the crash logger reads for function names and lines.
add_compile_options($<$<CONFIG:RelWithDebInfo>:-gcodeview>)
add_link_options($<$<CONFIG:RelWithDebInfo>:-Wl,--pdb=>)


# x64 is the target. The Win32 branches follow the 32-bit original (Wow.exe 3.3.5a, 12340) but have no llvm-mingw
# toolchain file yet.
if (CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(WOWDECOMP_ARCH_64 1)
    add_compile_definitions(WOWDECOMP_ARCH_64=1)
elseif (CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(WOWDECOMP_ARCH_32 1)
    add_compile_definitions(WOWDECOMP_ARCH_32=1)
    # 32-bit time_t like the original build: time/localtime/mktime resolve to _time32/_localtime32/_mktime32.
    add_compile_definitions(_USE_32BIT_TIME_T)
else ()
    message(FATAL_ERROR "Unsupported pointer size.")
endif ()

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_compile_definitions(
    WIN32
    _WINDOWS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)

# Off by default: the client checks MPQ file MD5s (signaturefile) and GlueXML/FrameXML/AddOn .toc.sig files like the
# original. ON accepts unsigned or modified game data and interface files.
option(WOWDECOMP_DISABLE_SIGNATURE_CHECKS "Skip MPQ file signature and .toc signature checks" OFF)
if (WOWDECOMP_DISABLE_SIGNATURE_CHECKS)
    add_compile_definitions(DISABLE_SIGNATURE_CHECKS=1)
endif ()

# Off by default: debug features (0.5.3 debug commands, CVars and render modes stripped from the 3.3.5 release build)
# are compiled only when ON, and the console is then always available (no -console argument needed).
# The release build stays identical to the original.
option(WOWDECOMP_DEBUG_FEATURES "Build the debug-feature shells stripped from the release client" OFF)
if (WOWDECOMP_DEBUG_FEATURES)
    add_compile_definitions(WOWDECOMP_DEBUG_FEATURES=1)
endif ()

# A client faithful to the release comes from a build tree with it OFF.
if (WOWDECOMP_DEBUG_FEATURES)
    message(STATUS "wowdecomp: debug features ON; this tree's game client is not the release one")
endif ()

# Off by default: the debug assertions found in the 3.3.5.12213 Mac build (SErrDisplayError with
# STORM_ERROR_ASSERTION). The 3.3.5a Windows release compiled them out; ON restores them (STORM_ASSERT).
option(WOWDECOMP_ASSERTIONS "Build the debug assertions compiled out of the release client" OFF)
if (WOWDECOMP_ASSERTIONS)
    add_compile_definitions(WOWDECOMP_ASSERTIONS=1)
endif ()

# Off by default: RenderBench (Tools/RenderBench), which draws the game world with no server to compare and measure the
# renderer.
option(WOWDECOMP_RENDER_BENCH "Build the RenderBench tool" OFF)

# Off by default: frame profiling with Tracy. ON compiles the Tracy client in and turns the PROFILE_* macros of
# Engine/Source/Base/Profile.h into zones; OFF, the macros expand to nothing and Tracy is not built.
option(WOWDECOMP_PROFILING "Build the client with Tracy profiling zones" OFF)
if (WOWDECOMP_PROFILING)
    add_compile_definitions(WOWDECOMP_PROFILING=1)
    message(STATUS "wowdecomp: profiling ON; this tree's game client carries the Tracy client")
endif ()

# Game identity (build 12340, version 3.3.5, client name) lives in GameVersion.h at the repository root.
# WaystoneVersion.h is regenerated from git on every build; the login screen shows its build number.
set(WAYSTONE_VERSION_HEADER ${CMAKE_BINARY_DIR}/generated/WaystoneVersion.h)
add_custom_target(WaystoneVersion
    COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DOUTPUT=${WAYSTONE_VERSION_HEADER} -P ${CMAKE_SOURCE_DIR}/cmake/GenerateWaystoneVersion.cmake
    BYPRODUCTS ${WAYSTONE_VERSION_HEADER}
    VERBATIM
)
include_directories(${CMAKE_BINARY_DIR}/generated)

include(${CMAKE_SOURCE_DIR}/cmake/Hlsl.cmake)

# Third-party code is linked, not decompiled, for now.
if (EXISTS ${CMAKE_SOURCE_DIR}/ThirdParty/CMakeLists.txt)
    add_subdirectory(ThirdParty)
endif ()

# Every engine and game library may hold zones.
if (WOWDECOMP_PROFILING)
    link_libraries(TracyClient)
endif ()

add_subdirectory(Engine/Source/BLPFile)
add_subdirectory(Engine/Source/Base)
add_subdirectory(Engine/Source/BlizzardCore)
add_subdirectory(Engine/Source/ComSat)
add_subdirectory(Engine/Source/ConsoleBase)
add_subdirectory(Engine/Source/Event)
add_subdirectory(Engine/Source/FFX)
add_subdirectory(Engine/Source/Frame)
add_subdirectory(Engine/Source/FrameScript)
add_subdirectory(Engine/Source/FrameXML)
add_subdirectory(Engine/Source/Gx)
add_subdirectory(Engine/Source/Gxu)
add_subdirectory(Engine/Source/Images)
add_subdirectory(Engine/Source/jpeg)
add_subdirectory(Engine/Source/lua-5.1)
add_subdirectory(Engine/Source/Model2)
add_subdirectory(Engine/Source/Os)
add_subdirectory(Engine/Source/pcre)
add_subdirectory(Engine/Source/Scrn)
add_subdirectory(Engine/Source/Services)
add_subdirectory(Engine/Source/ShaderEffect)
add_subdirectory(Engine/Source/SoundEngine)
add_subdirectory(Engine/Source/SteelseriesMouse)
add_subdirectory(Engine/Source/Storm)
add_subdirectory(Engine/Source/Tempest)
add_subdirectory(WoW/Common)
add_subdirectory(WoW/Source/Battlenet)
add_subdirectory(WoW/Source/Console)
add_subdirectory(WoW/Source/ConsoleDevice)
add_subdirectory(WoW/Source/DB)
add_subdirectory(WoW/Source/Game)
add_subdirectory(WoW/Source/Glue)
add_subdirectory(WoW/Source/Magic)
add_subdirectory(WoW/Source/LiquidSystem)
add_subdirectory(WoW/Source/Minigame)
add_subdirectory(WoW/Source/Net)
add_subdirectory(WoW/Source/Object)
add_subdirectory(WoW/Source/ObjectAlloc)
add_subdirectory(WoW/Source/ObjectMgrClient)
add_subdirectory(WoW/Source/SoundInterface)
add_subdirectory(WoW/Source/UIUtil)
add_subdirectory(WoW/Source/Ui)
add_subdirectory(WoW/Source/WorldClient)
add_subdirectory(WoW/Source/WowServices)
add_subdirectory(WoW/Source/WowSvcs)
add_subdirectory(WoW/Source)
if (WIN32)
    add_subdirectory(Tools/WowClient)
    add_subdirectory(Tools/GxVulkanTest)
    add_subdirectory(Tools/ShaderTranslatorTest)
endif ()
if (WOWDECOMP_ARCH_64)
    add_subdirectory(Tools/XvidDecoder)
endif ()
if (WIN32 AND WOWDECOMP_RENDER_BENCH)
    add_subdirectory(Tools/RenderBench)
endif ()

add_dependencies(Glue WaystoneVersion)
add_dependencies(Ui WaystoneVersion)

foreach (target Wow WowClient)
    target_sources(${target} PRIVATE ${CMAKE_SOURCE_DIR}/waystone.rc)
endforeach ()
