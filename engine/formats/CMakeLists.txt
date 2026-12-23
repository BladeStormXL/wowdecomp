# The readers of the modern file formats: tables (WDC1, WDC5), names by FileDataID, and the chunk walk with the list of
# every known chunk of buildings, terrain and models. Nothing of the client links it yet; FormatCheck does.
file(GLOB_RECURSE PRIVATE_SOURCES CONFIGURE_DEPENDS "*.cpp")

add_library(Formats STATIC EXCLUDE_FROM_ALL
    ${PRIVATE_SOURCES}
)

target_include_directories(Formats
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# The headers use std::span: what includes them is C++20 too.
target_compile_features(Formats PUBLIC cxx_std_20)

# New code: it is held to the warnings.
target_compile_options(Formats PRIVATE -Wall -Wextra -Wconversion -Wno-sign-conversion)
