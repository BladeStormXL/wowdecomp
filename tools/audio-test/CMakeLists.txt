# Tests of the sound engine with no window, no device and no game data: "ninja AudioTest", then "AudioTest".
# "AudioTest bench [channels]" times the mix; "AudioTest scene [channels]" gives one number for the whole output of
# a fixed scene; "AudioTest decode <files>" decodes loose files; "AudioTest compare a.wav b.wav" compares two
# recordings and "AudioTest levels a.wav" gives the level of each channel of one; "AudioTest starve <queue ms> <0|1 raised priority> <seconds>" counts the frames a stand-in
# device lacks on two busy processors, and "AudioTest burn <seconds>" keeps all the others busy meanwhile.
add_executable(AudioTest EXCLUDE_FROM_ALL
    AudioTest.cpp
)

target_compile_features(AudioTest PRIVATE cxx_std_20)
target_compile_options(AudioTest PRIVATE -fstrict-aliasing -fno-wrapv -Wall -Wextra)

target_link_libraries(AudioTest
    PRIVATE
        Audio
)
