# TextBlock.cpp of engine/graphics/fonts belongs to Services (engine/services): a new .cpp there must be added to one of
# the two lists by hand.
file(GLOB GXU_SOURCES CONFIGURE_DEPENDS "*.cpp")

add_library(Gxu STATIC
    ${GXU_SOURCES}
    ${CMAKE_SOURCE_DIR}/engine/graphics/fonts/GxuFontFace.cpp
    ${CMAKE_SOURCE_DIR}/engine/graphics/fonts/GxuFontFont.cpp
    ${CMAKE_SOURCE_DIR}/engine/graphics/fonts/GxuFontMain.cpp
    ${CMAKE_SOURCE_DIR}/engine/graphics/fonts/GxuFontMiscClasses.cpp
    ${CMAKE_SOURCE_DIR}/engine/graphics/fonts/GxuFontString.cpp
    ${CMAKE_SOURCE_DIR}/engine/graphics/fonts/GxuFontTextureCache.cpp
    ${CMAKE_SOURCE_DIR}/engine/graphics/fonts/GxuFontUtil.cpp
    ${CMAKE_SOURCE_DIR}/engine/graphics/fonts/IGxuFontGlyph.cpp
)

target_include_directories(Gxu
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Gxu
    PUBLIC
        freetype
)
