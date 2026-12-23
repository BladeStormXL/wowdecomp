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

# A product and a sum stay two operations, each rounded: a function built for processors that can merge them gives the
# same bits as the plain one. Positions, collisions and what goes to the server must not depend on the processor.
add_compile_options(-ffp-contract=off)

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

# Off by default: RenderBench (tools/render-bench), which draws the game world with no server to compare and measure the
# renderer.
option(WOWDECOMP_RENDER_BENCH "Build the RenderBench tool" OFF)

# Off by default: ScriptedWorld (tools/scripted-world), the client with a scripted server in place of its connection, to
# prove it in a world with no server and no person.
option(WOWDECOMP_SCRIPTED_WORLD "Build the ScriptedWorld tool" OFF)

# Off by default: frame profiling with Tracy. ON compiles the Tracy client in and turns the PROFILE_* macros of
# engine/base/Profile.h into zones; OFF, the macros expand to nothing and Tracy is not built.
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
if (EXISTS ${CMAKE_SOURCE_DIR}/third-party/CMakeLists.txt)
    add_subdirectory(third-party)
endif ()

# Every engine and game library may hold zones.
if (WOWDECOMP_PROFILING)
    link_libraries(TracyClient)
endif ()

# These three are added after link_libraries, like the engine and game libraries, and not in third-party/CMakeLists.txt.
add_subdirectory(third-party/jpeg)
add_subdirectory(third-party/lua-5.1)
add_subdirectory(third-party/pcre-posix)

# One library a folder; where a library has files in other folders, its CMakeLists.txt names them.
add_subdirectory(engine/audio)
add_subdirectory(engine/base)
add_subdirectory(engine/blizzard-core)
add_subdirectory(engine/console)
add_subdirectory(engine/event)
add_subdirectory(engine/formats)
add_subdirectory(engine/graphics/device)
add_subdirectory(engine/graphics/images)
add_subdirectory(engine/graphics/post-effects)
add_subdirectory(engine/graphics/screen)
add_subdirectory(engine/graphics/shader-effects)
add_subdirectory(engine/graphics/util)
add_subdirectory(engine/math)
add_subdirectory(engine/memory)
add_subdirectory(engine/models)
add_subdirectory(engine/platform)
add_subdirectory(engine/services)
add_subdirectory(engine/sound)
add_subdirectory(engine/steelseries-mouse)
add_subdirectory(engine/storm)
add_subdirectory(engine/ui/frames)
add_subdirectory(engine/ui/script)
add_subdirectory(engine/ui/xml)
add_subdirectory(engine/voice)
add_subdirectory(game)
if (WIN32)
    add_subdirectory(tools/wow-client)
    add_subdirectory(tools/gx-vulkan-test)
    add_subdirectory(tools/shader-translator-test)
    add_subdirectory(tools/hardware-test)
    add_subdirectory(tools/ecs-host-test)
    add_subdirectory(tools/ext-host-test)
    add_subdirectory(tools/ext-tables-test)
    add_subdirectory(tools/field-observer-test)
    add_subdirectory(tools/format-check)
    add_subdirectory(tools/formats-test)
    add_subdirectory(tools/hidden-run)
    add_subdirectory(tools/audio-test)
endif ()
if (WOWDECOMP_ARCH_64)
    add_subdirectory(tools/xvid-decoder)
endif ()
if (WIN32 AND WOWDECOMP_RENDER_BENCH)
    add_subdirectory(tools/render-bench)
endif ()
if (WIN32 AND WOWDECOMP_ARCH_64 AND WOWDECOMP_SCRIPTED_WORLD)
    add_subdirectory(tools/scripted-world)
endif ()

add_dependencies(Glue WaystoneVersion)
add_dependencies(Ui WaystoneVersion)

foreach (target Wow WowClient)
    target_sources(${target} PRIVATE ${CMAKE_SOURCE_DIR}/resources/waystone.rc)
endforeach ()
