# Checks the fogs the light of a place gives to the ground, the bodies of fog of a map and which plants grow on it, on states made in code, so that no file
# of the game is needed: "ninja GroundFogsTest", then "GroundFogsTest". It prints each failed check and ends with 1 when there is one.
# They are compiled here rather than taken from the game library, which needs the whole client.
add_executable(GroundFogsTest EXCLUDE_FROM_ALL
    GroundFogsTest.cpp
    ${CMAKE_SOURCE_DIR}/game/world/terrain/FogHeights.cpp
    ${CMAKE_SOURCE_DIR}/game/world/terrain/GrassRoom.cpp
    ${CMAKE_SOURCE_DIR}/game/world/terrain/GroundFogs.cpp
    ${CMAKE_SOURCE_DIR}/game/world/terrain/GroundPlants.cpp
    ${CMAKE_SOURCE_DIR}/game/world/terrain/SeenFogs.cpp
    ${CMAKE_SOURCE_DIR}/game/world/lighting/MapFogsRead.cpp
    ${CMAKE_SOURCE_DIR}/engine/graphics/device/ScreenFogLevel.cpp
    ${CMAKE_SOURCE_DIR}/engine/math/C2Vector.cpp
    ${CMAKE_SOURCE_DIR}/engine/math/C3Vector.cpp
    ${CMAKE_SOURCE_DIR}/engine/math/cmath.cpp
    ${CMAKE_SOURCE_DIR}/engine/math/crandom.cpp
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
