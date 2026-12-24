# Checks how much each texture goes without while video memory is short (engine/graphics/textures/LevelsChoice.h), with the numbers of
# cards of any size and no card: "ninja TextureLevelsTest", then "TextureLevelsTest". It exits with the number of checks that failed.
add_executable(TextureLevelsTest EXCLUDE_FROM_ALL
    TextureLevelsTest.cpp
    ${CMAKE_SOURCE_DIR}/engine/graphics/textures/LevelsChoice.cpp
)

target_include_directories(TextureLevelsTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_compile_features(TextureLevelsTest PRIVATE cxx_std_23)
