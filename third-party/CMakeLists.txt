add_library(zlib STATIC
    zlib/adler32.c
    zlib/compress.c
    zlib/crc32.c
    zlib/deflate.c
    zlib/gzio.c
    zlib/infback.c
    zlib/inffast.c
    zlib/inflate.c
    zlib/inftrees.c
    zlib/trees.c
    zlib/uncompr.c
    zlib/zutil.c
)

target_include_directories(zlib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/zlib
)

add_library(blast STATIC
    zlib/contrib/blast/blast.c
)

target_include_directories(blast
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/zlib/contrib/blast
)

add_library(bzip2 STATIC
    bzip2/blocksort.c
    bzip2/bzlib.c
    bzip2/compress.c
    bzip2/crctable.c
    bzip2/decompress.c
    bzip2/huffman.c
    bzip2/randtable.c
)

target_include_directories(bzip2
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/bzip2
)

add_library(lzma STATIC
    lzma/LzmaDecode.c
)

target_include_directories(lzma
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/lzma
)

add_library(freetype STATIC
    freetype/src/base/ftsystem.c
    freetype/src/base/ftinit.c
    freetype/src/base/ftdebug.c
    freetype/src/base/ftbase.c
    freetype/src/autohint/autohint.c
    freetype/src/cff/cff.c
    freetype/src/cid/type1cid.c
    freetype/src/psaux/psaux.c
    freetype/src/psnames/psnames.c
    freetype/src/raster/raster.c
    freetype/src/sfnt/sfnt.c
    freetype/src/smooth/smooth.c
    freetype/src/truetype/truetype.c
    freetype/src/type1/type1.c
    freetype/src/winfonts/winfnt.c
)

target_include_directories(freetype
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/freetype/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/freetype/src
)

add_library(expat STATIC
    expat/lib/xmlparse.c
    expat/lib/xmlrole.c
    expat/lib/xmltok.c
)

target_compile_definitions(expat
    PUBLIC
        _STATIC
    PRIVATE
        COMPILED_FROM_DSP
        _LIB
)

target_include_directories(expat
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/expat/lib
)

add_library(pcre STATIC
    pcre/pcre.c
    pcre/get.c
    pcre/study.c
    pcre/maketables.c
)

target_compile_definitions(pcre
    PUBLIC
        PCRE_STATIC
    PRIVATE
        SUPPORT_UTF8
        SUPPORT_UCP
)

target_include_directories(pcre
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/pcre
)

# Xvid 1.3.7, the C code only (no assembly): the x64 movie decoder.
file(GLOB_RECURSE XVIDCORE_SOURCES CONFIGURE_DEPENDS "xvidcore/src/*.c")

add_library(xvidcore STATIC ${XVIDCORE_SOURCES})

target_include_directories(xvidcore
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/xvidcore/src
)

target_compile_definitions(xvidcore
    PRIVATE
        ARCH_IS_GENERIC
        ARCH_IS_64BIT
        ARCH_IS_LITTLE_ENDIAN
)

add_library(DivxDecoder INTERFACE)

target_include_directories(DivxDecoder
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/divx-decoder
)

if (WOWDECOMP_ARCH_32)
    set(DIVXDECODER_IMPORT_LIB ${CMAKE_CURRENT_BINARY_DIR}/DivxDecoder.lib)

    execute_process(
        COMMAND ${CMAKE_AR} /NOLOGO /MACHINE:X86 /DEF:${CMAKE_CURRENT_SOURCE_DIR}/divx-decoder/DivxDecoder.def /OUT:${DIVXDECODER_IMPORT_LIB}
        RESULT_VARIABLE DIVXDECODER_RESULT
    )

    if (NOT DIVXDECODER_RESULT EQUAL 0)
        message(FATAL_ERROR "DivxDecoder: creating the import library failed")
    endif ()

    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/divx-decoder/DivxDecoder.def)

    target_link_libraries(DivxDecoder
        INTERFACE
            ${DIVXDECODER_IMPORT_LIB}
    )

    set(DIVXDECODER_DLL ${CMAKE_CURRENT_SOURCE_DIR}/divx-decoder/DivxDecoder.dll)

    if (EXISTS ${DIVXDECODER_DLL})
        add_custom_target(DivxDecoderDll
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/bin/Win
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${DIVXDECODER_DLL} ${CMAKE_SOURCE_DIR}/bin/Win/DivxDecoder.dll
        )

        add_dependencies(DivxDecoder DivxDecoderDll)
    else ()
        message(WARNING "DivxDecoder: ${DIVXDECODER_DLL} is missing. Copy DivxDecoder.dll from a 3.3.5a (12340) client there; Win32 builds need it next to the executables.")
    endif ()
else ()
    target_link_libraries(DivxDecoder
        INTERFACE
            XvidDecoder
    )
endif ()

if (WIN32)
    add_library(lgLcd STATIC
        lg-lcd/lglcd.cpp
    )

    target_include_directories(lgLcd
        PUBLIC
            ${CMAKE_SOURCE_DIR}
    )
endif ()

add_library(vulkan-headers INTERFACE)

target_include_directories(vulkan-headers
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/vulkan-headers/include
)

target_compile_definitions(vulkan-headers
    INTERFACE
        VK_USE_PLATFORM_WIN32_KHR
)

add_library(volk STATIC
    volk/volk.c
)

target_include_directories(volk
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/volk
)

target_link_libraries(volk
    PUBLIC
        vulkan-headers
)

# Header only: VulkanMemoryAllocator, SPIRV-Headers and unordered_dense.
add_library(vulkan-memory-allocator INTERFACE)

target_include_directories(vulkan-memory-allocator
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/vulkan-memory-allocator/include
)

target_compile_definitions(vulkan-memory-allocator
    INTERFACE
        VMA_STATIC_VULKAN_FUNCTIONS=0
        VMA_DYNAMIC_VULKAN_FUNCTIONS=1
)

target_link_libraries(vulkan-memory-allocator
    INTERFACE
        volk
)

add_library(spirv-headers INTERFACE)

target_include_directories(spirv-headers
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/spirv-headers/include
)

add_library(unordered_dense INTERFACE)

target_include_directories(unordered_dense
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/unordered-dense/include
)

# flecs 4.2.0 (MIT, flecs/LICENSE), the entity component system behind game/ecs. A small build: the core, the systems
# and the query plans (without them a query takes every term as required), without its checks, without REST and HTTP.
# Only the Ecs library links it and sees its header.
add_library(flecs STATIC
    flecs/flecs.c
)

target_compile_definitions(flecs
    PUBLIC
        FLECS_CUSTOM_BUILD
        FLECS_SYSTEM
        FLECS_QUERY_PLANS
        FLECS_OS_API_IMPL
        FLECS_NDEBUG
        FLECS_NO_REST
        FLECS_NO_HTTP
    PRIVATE
        NDEBUG
)

# Debug-feature builds keep the assertions of flecs, and its log to carry their text: a wrong use of it stops there and
# game/ecs reports it as an assertion of the client, with the message, the file and the line.
if (WOWDECOMP_DEBUG_FEATURES)
    target_compile_definitions(flecs PUBLIC FLECS_KEEP_ASSERT FLECS_LOG)
endif ()

target_compile_options(flecs PRIVATE -w)

target_include_directories(flecs
    SYSTEM PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/flecs
)

# flecs.c prints a backtrace with dbghelp when it aborts.
target_link_libraries(flecs
    PUBLIC
        dbghelp
)

# Tracy 0.15.1, the client library only: compiled into profiling builds.
if (WOWDECOMP_PROFILING)
    add_library(TracyClient STATIC
        tracy/public/TracyClient.cpp
    )

    # On demand: nothing is recorded until a capture connects. No crash handler: the client has its own, and reads
    # memory under __try. No system tracing, sampling or call stacks: they need administrator rights or dbghelp.
    target_compile_definitions(TracyClient
        PUBLIC
            TRACY_ENABLE
            TRACY_ON_DEMAND
            TRACY_ONLY_LOCALHOST
            TRACY_NO_BROADCAST
            TRACY_NO_SYSTEM_TRACING
            TRACY_NO_SAMPLING
            TRACY_NO_CALLSTACK
            TRACY_NO_CRASH_HANDLER
    )

    target_compile_options(TracyClient PRIVATE -w)

    target_include_directories(TracyClient
        SYSTEM PUBLIC
            ${CMAKE_CURRENT_SOURCE_DIR}/tracy/public
    )

    target_link_libraries(TracyClient
        PUBLIC
            ws2_32
            dbghelp
            advapi32
            user32
            secur32
    )
endif ()

# Sound devices and decoders. Its warnings are its own.
add_library(miniaudio STATIC
    miniaudio/miniaudio_build.c
)

target_include_directories(miniaudio
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/miniaudio
)

target_compile_options(miniaudio PRIVATE -w)

target_link_libraries(miniaudio
    INTERFACE
        ole32
        winmm
)
