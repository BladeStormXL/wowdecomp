# The two allocators of engine/memory are part of this library; the other files of that folder belong to ObjectAlloc.
file(GLOB BASE_SOURCES CONFIGURE_DEPENDS "*.cpp")

add_library(Base STATIC
    ${BASE_SOURCES}
    ${CMAKE_SOURCE_DIR}/engine/memory/CDataAllocator.cpp
    ${CMAKE_SOURCE_DIR}/engine/memory/CDataRecycler.cpp
)

target_include_directories(Base
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)
