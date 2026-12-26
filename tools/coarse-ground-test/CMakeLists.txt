# Checks the reader of the coarse ground of a tile, whole and damaged, and which squares of it a view shows: "ninja CoarseGroundTest", then "CoarseGroundTest",
# which makes its tile in code, or "CoarseGroundTest <folder>" for the _lod.adt files of a map too. It prints each failed check and ends with 1 when there is one.
# They are compiled here rather than taken from the game library, which needs the whole client.
add_executable(CoarseGroundTest EXCLUDE_FROM_ALL
    CoarseGroundTest.cpp
    ${CMAKE_SOURCE_DIR}/game/world/terrain/CoarseGroundChoice.cpp
    ${CMAKE_SOURCE_DIR}/game/world/terrain/CoarseGroundRead.cpp
    ${CMAKE_SOURCE_DIR}/engine/math/C3Vector.cpp
    ${CMAKE_SOURCE_DIR}/engine/math/cmath.cpp
    ${CMAKE_SOURCE_DIR}/engine/models/DetailLevels.cpp
)

target_include_directories(CoarseGroundTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_compile_features(CoarseGroundTest PRIVATE cxx_std_20)

target_compile_options(CoarseGroundTest PRIVATE -Wall -Wextra)
