file(GLOB SERVICES_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/engine/graphics/camera/*.cpp"
    "${CMAKE_SOURCE_DIR}/engine/graphics/particles/*.cpp"
    "${CMAKE_SOURCE_DIR}/engine/graphics/textures/*.cpp"
    "*.cpp"
)

# The two files named here share their folder with another library.
add_library(Services STATIC
    ${SERVICES_SOURCES}
    ${CMAKE_SOURCE_DIR}/engine/graphics/fonts/TextBlock.cpp
    ${CMAKE_SOURCE_DIR}/engine/models/ModelBlob.cpp
)

target_include_directories(Services
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Services
    PUBLIC
        Formats
        freetype
)
