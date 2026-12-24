# RenderBench64: draws the game world with no server nor login, saves pictures and measures the frame times, to compare
# one state of the renderer with another. It links the engine and the client libraries as the client does, and defines itself
# what the client's executable defines for them (Startup.cpp).
file(GLOB PRIVATE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_executable(RenderBench
    ${PRIVATE_SOURCES}
    ${CMAKE_SOURCE_DIR}/game/app/Hardware.cpp
    ${CMAKE_SOURCE_DIR}/game/app/WowSysMessageOutput.cpp
)

# The interface of the world's renderer (Formula.cpp) is in C++20.
target_compile_features(RenderBench PRIVATE cxx_std_20)

set_target_properties(RenderBench PROPERTIES
    OUTPUT_NAME RenderBench64
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/Win
)

# The clock, the C random numbers, the present and the waits go through the bench (Clock.cpp, Bench.cpp), with no change to the
# engine: the scenes are the same from one run to the next, and the present and
# the sleep of the event loop are timed apart.
target_link_options(RenderBench PRIVATE
    "-Wl,--entry=start"
    "-Wl,--stack,0x800000"
    "-Wl,--wrap=_Z16OsGetAsyncTimeMsv"
    "-Wl,--wrap=_Z14GxScenePresentv"
    "-Wl,--wrap=_ZN11SSyncObject4WaitEj"
    "-Wl,--wrap=rand"
)

# The libraries of WowClientMain (game/CMakeLists.txt), without the client's own objects.
get_target_property(CLIENT_LIBRARIES WowClientMain INTERFACE_LINK_LIBRARIES)

# It reads the buildings with the client's readers, whose structures use std::span.
target_compile_features(RenderBench PRIVATE cxx_std_20)

target_link_libraries(RenderBench
    PRIVATE
        ${CLIENT_LIBRARIES}
        dbghelp
)

# The check of the device (Device.cpp) reads what the device found out about the card.
target_link_libraries(RenderBench PRIVATE volk vulkan-memory-allocator unordered_dense)

# What the program of the particles makes, for Particles.cpp to compare.
wowdecomp_add_hlsl(RenderBench ReadParticles.hlsl ENTRY ReadParticles PROFILE cs_6_6)

# The check of the models (Models.cpp) reads them with the readers of the client's own structures.
target_link_libraries(RenderBench PRIVATE ModelData)
