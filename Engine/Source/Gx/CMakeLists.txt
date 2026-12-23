file(GLOB_RECURSE PRIVATE_SOURCES CONFIGURE_DEPENDS "*.cpp")

if (NOT WIN32)
    list(FILTER PRIVATE_SOURCES EXCLUDE REGEX "/CGxDevice(D3d|D3d9Ex|OpenGL)/")
endif ()

add_library(Gx STATIC
    ${PRIVATE_SOURCES}
)

target_include_directories(Gx
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Gx
    PRIVATE
        d3d9
        volk
        vulkan-memory-allocator
        spirv-headers
        unordered_dense
        opengl32
)

# Gx/Vulkan is C++20; the headers the rest of the client includes stay C++17.
target_compile_features(Gx PRIVATE cxx_std_20)

wowdecomp_ide_layout()
