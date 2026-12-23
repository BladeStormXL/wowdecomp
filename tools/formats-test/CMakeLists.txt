# Checks the readers of the modern formats on files made in code, byte by byte, so that no file of the game is
# needed: "ninja FormatsTest", then "FormatsTest". It prints each failed check and ends with 1 when there is one.
add_executable(FormatsTest EXCLUDE_FROM_ALL
    FormatsTest.cpp
    Built.cpp
)

target_link_libraries(FormatsTest
    PRIVATE
        Formats
        psapi
)

target_compile_features(FormatsTest PRIVATE cxx_std_20)

target_compile_options(FormatsTest PRIVATE -Wall -Wextra)
