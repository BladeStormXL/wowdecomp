# Checks which level of detail is chosen by a distance, on numbers made in code, so that no file of the game is needed: "ninja DetailLevelsTest", then
# "DetailLevelsTest". It prints each failed check and ends with 1 when there is one.
add_executable(DetailLevelsTest EXCLUDE_FROM_ALL
    DetailLevelsTest.cpp
    ${CMAKE_SOURCE_DIR}/engine/models/DetailLevels.cpp
)

target_include_directories(DetailLevelsTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_compile_features(DetailLevelsTest PRIVATE cxx_std_20)

target_compile_options(DetailLevelsTest PRIVATE -Wall -Wextra)
