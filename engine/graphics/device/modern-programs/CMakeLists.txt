# Reads the containers of Direct3D 12 programs a player has and translates a program to SPIR-V. It knows no graphics
# device: it takes bytes and gives words. Nothing of the device, of the models or of the game is included here.
add_library(ModernPrograms STATIC
    Bytes.h
    Bending.cpp
    Bending.h
    Building.cpp
    Building.h
    Container.cpp
    Container.h
    Decal.cpp
    Decal.h
    EdgeSmoothing.cpp
    EdgeSmoothing.h
    FarGround.cpp
    FarGround.h
    Frame.h
    FrameBlocks.cpp
    FrameBlocks.h
    Grass.cpp
    Grass.h
    Ground.cpp
    Ground.h
    Layout.h
    Model.cpp
    Model.h
    Passes.cpp
    Passes.h
    Program.cpp
    Program.h
    ProgramList.cpp
    ProgramList.h
    Scene.cpp
    Scene.h
    SceneBlocks.h
    ScreenFog.cpp
    ScreenFog.h
    Sky.cpp
    Sky.h
    SpirvBarycentrics.cpp
    SpirvBarycentrics.h
    SpirvBones.cpp
    SpirvBones.h
    SpirvModule.h
    SpirvRecords.cpp
    SpirvRecords.h
    SunMaps.cpp
    SunMaps.h
    Translate.cpp
    Translate.h
    Water.cpp
    Water.h
)

target_include_directories(ModernPrograms
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(ModernPrograms
    PRIVATE
        dxil-spirv
        spirv-headers
        zlib
)

target_compile_features(ModernPrograms PRIVATE cxx_std_20)

target_compile_options(ModernPrograms PRIVATE -Wall -Wextra)
