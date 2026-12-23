# The sound engine: mixer, effects, decoders, device. It depends on nothing of the client.
add_library(Audio STATIC
    Decoder.cpp
    Device.cpp
    Effects.cpp
    Engine.cpp
    Mixer.cpp
    Thread.cpp
)

target_include_directories(Audio
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_compile_features(Audio PRIVATE cxx_std_20)

# New code: none of the flags the code that follows the original binary needs, and every warning.
target_compile_options(Audio PRIVATE -fstrict-aliasing -fno-wrapv -Wall -Wextra)

target_link_libraries(Audio
    PRIVATE
        miniaudio
        # The system's class for sound threads.
        $<$<PLATFORM_ID:Windows>:avrt>
)
