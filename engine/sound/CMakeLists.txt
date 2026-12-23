file(GLOB SOUNDENGINE_SOURCES CONFIGURE_DEPENDS "*.cpp")

add_library(SoundEngine STATIC
    ${SOUNDENGINE_SOURCES}
)

target_include_directories(SoundEngine
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_compile_features(SoundEngine PRIVATE cxx_std_20)

target_link_libraries(SoundEngine
    PUBLIC
        Audio
)
