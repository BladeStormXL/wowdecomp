file(GLOB FRAME_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/engine/ui/animations/*.cpp"
    "*.cpp"
    "${CMAKE_SOURCE_DIR}/engine/ui/regions/*.cpp"
    "${CMAKE_SOURCE_DIR}/engine/ui/widgets/*.cpp"
)

add_library(Frame STATIC
    ${FRAME_SOURCES}
)

target_include_directories(Frame
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Frame
    PUBLIC
        DivxDecoder
        freetype
)
