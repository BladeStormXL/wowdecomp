# ModelBlob.cpp of this folder belongs to Services (engine/services): a new .cpp must be added to one of the two lists
# by hand.
add_library(Model2 STATIC
    DetailLevels.cpp
    DetailSettings.cpp
    ExtraModel.cpp
    M2Cache.cpp
    M2ElementSort.cpp
    M2Light.cpp
    M2LightRecords.cpp
    M2Model.cpp
    M2ModelLight.cpp
    M2Model_Debug.cpp
    M2ParticleBatches.cpp
    M2Scene.cpp
    M2Shared.cpp
    ModelBatchSurfaces.cpp
    ModelBoneSets.cpp
    ModelDrawnBatches.cpp
    ModelDraws.cpp
    ModelFileLoad.cpp
    ModelFileParticles.cpp
    ModelFilePrograms.cpp
    ModelFormulas.cpp
    ModelGeometry.cpp
    ModelGroups.cpp
    ModelKeysLoad.cpp
    ModelLevels.cpp
    ModelMaterials.cpp
    ModelSkeletonFile.cpp
    ModelStockShaders.cpp
    ModelSurfaces.cpp
)

target_include_directories(Model2
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Model2 PRIVATE unordered_dense ModelData)

add_subdirectory(data)
