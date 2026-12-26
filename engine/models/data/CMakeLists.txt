# What the files of a model hold, in structures of the client's own, and the readers that fill them. Nothing draws
# from them yet: the check of RenderBench reads every model of the data through them.
add_library(ModelData STATIC EXCLUDE_FROM_ALL
    ModelJoinSkeletons.cpp
    ModelRead.cpp
    ModelReadBlock.cpp
    ModelReadKeys.cpp
    ModelReadNewer.cpp
    ModelReadParts.cpp
    ModelReadSkin.cpp
    ModelReadStock.cpp
)

target_include_directories(ModelData
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(ModelData
    PUBLIC
        Formats
)

target_compile_features(ModelData PUBLIC cxx_std_20)

# New code: it is held to the warnings.
target_compile_options(ModelData PRIVATE -Wall -Wextra -Wconversion -Wno-sign-conversion -Wno-unused-parameter)
