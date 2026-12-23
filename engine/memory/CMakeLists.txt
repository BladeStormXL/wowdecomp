# CDataAllocator.cpp and CDataRecycler.cpp of this folder belong to Base (engine/base): a new .cpp must be added to one
# of the two lists by hand.
add_library(ObjectAlloc STATIC
    HeapUsage.cpp
    HeapUsage_CVar.cpp
    HeapUsage_Console.cpp
    ObjectAlloc.cpp
)

target_include_directories(ObjectAlloc
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)
