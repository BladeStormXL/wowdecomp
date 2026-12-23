# FormatCheck: reads every modern file of a data folder with the client's own readers and says what it found:
# "ninja FormatCheck", then "FormatCheck --help".
file(GLOB PRIVATE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_executable(FormatCheck EXCLUDE_FROM_ALL
    ${PRIVATE_SOURCES}
    ${CMAKE_SOURCE_DIR}/tools/formats-test/Built.cpp
)

target_include_directories(FormatCheck
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(FormatCheck
    PRIVATE
        Formats
        psapi
)

target_compile_features(FormatCheck PRIVATE cxx_std_20)

target_compile_options(FormatCheck PRIVATE -Wall -Wextra)
