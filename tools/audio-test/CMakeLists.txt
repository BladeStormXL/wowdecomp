# Tests of the sound engine with no window, no device and no game data: "ninja AudioTest", then "AudioTest".
# "AudioTest bench" times the mix; "AudioTest decode <files>" decodes loose files; "AudioTest compare a.wav b.wav"
# compares two recordings.
add_executable(AudioTest EXCLUDE_FROM_ALL
    AudioTest.cpp
)

target_compile_features(AudioTest PRIVATE cxx_std_20)
target_compile_options(AudioTest PRIVATE -fstrict-aliasing -fno-wrapv -Wall -Wextra)

target_link_libraries(AudioTest
    PRIVATE
        Audio
)
