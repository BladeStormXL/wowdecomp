# This folder holds two libraries: a new .cpp must be added to one of the lists by hand.
add_library(BLPFile STATIC
    blp.cpp
)

target_include_directories(BLPFile
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

add_library(Images STATIC
    ImageWriter.cpp
    blit.cpp
    funcs.cpp
    tga.cpp
)

target_include_directories(Images
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Images
    PRIVATE
        jpeg
)
