# Checks the fogs the light of a place gives to the ground, on states made in code, so that no file of the game is
# needed: "ninja GroundFogsTest", then "GroundFogsTest". It prints each failed check and ends with 1 when there is one.
# The fogs are compiled here rather than taken from the game library, which needs the whole client.
add_executable(GroundFogsTest EXCLUDE_FROM_ALL
    GroundFogsTest.cpp
    ${CMAKE_SOURCE_DIR}/game/world/terrain/GroundFogs.cpp
)

target_include_directories(GroundFogsTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(GroundFogsTest
    PRIVATE
        ModernPrograms
)

target_compile_features(GroundFogsTest PRIVATE cxx_std_20)

target_compile_options(GroundFogsTest PRIVATE -Wall -Wextra)
