# Checks the Vulkan layer of Gx (engine/graphics/device/vulkan) on the machine's GPU, without the client: it compiles the
# layer's sources and gives them a log of its own. Run it with WOW_VK_VALIDATION=1. It opens a window: start it on a desktop
# that is not shown, where it works the same.
set(GX_VULKAN ${CMAKE_SOURCE_DIR}/engine/graphics/device/vulkan)

file(GLOB TRANSLATOR_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/engine/graphics/device/shader-translator/*.cpp")

add_executable(GxVulkanTest EXCLUDE_FROM_ALL
    GxVulkanTest.cpp
    Bending.cpp
    Blends.cpp
    Buildings.cpp
    Decals.cpp
    FarGround.cpp
    GamePipelines.cpp
    Ground.cpp
    Layouts.cpp
    Grass.cpp
    ModelDrawnBatches.cpp
    ModelMaterials.cpp
    Particles.cpp
    GroundLighting.cpp
    PlayerGround.cpp
    ProgramPacks.cpp
    Smoothing.cpp
    WaterPlaces.cpp
    WorldPipelines.cpp
    WorldTables.cpp
    ${GX_VULKAN}/BendingPass.cpp
    ${GX_VULKAN}/Bindless.cpp
    ${GX_VULKAN}/Buildings.cpp
    ${GX_VULKAN}/Context.cpp
    ${GX_VULKAN}/FarGround.cpp
    ${GX_VULKAN}/Frames.cpp
    ${GX_VULKAN}/GamePipelines.cpp
    ${GX_VULKAN}/Grass.cpp
    ${GX_VULKAN}/Ground.cpp
    ${GX_VULKAN}/GroundLighting.cpp
    ${GX_VULKAN}/GroundMemory.cpp
    ${GX_VULKAN}/GroundPipelines.cpp
    ${GX_VULKAN}/GroundPrograms.cpp
    ${GX_VULKAN}/PlayerGroundPrograms.cpp
    ${GX_VULKAN}/PlayerPrograms.cpp
    ${GX_VULKAN}/ProgramNeeds.cpp
    ${GX_VULKAN}/ProgramPack.cpp
    ${GX_VULKAN}/ProgramSetup.cpp
    ${GX_VULKAN}/TranslatedPrograms.cpp
    ${GX_VULKAN}/TranslationMarker.cpp
    ${GX_VULKAN}/Releases.cpp
    ${GX_VULKAN}/Models.cpp
    ${GX_VULKAN}/ParticleStyles.cpp
    ${GX_VULKAN}/PipelineList.cpp
    ${GX_VULKAN}/Pipelines.cpp
    ${GX_VULKAN}/ShaderPack.cpp
    ${GX_VULKAN}/ScreenPasses.cpp
    ${GX_VULKAN}/SlotRuns.cpp
    ${GX_VULKAN}/SmoothingPass.cpp
    ${GX_VULKAN}/SunMaps.cpp
    ${GX_VULKAN}/Swapchain.cpp
    ${GX_VULKAN}/Vma.cpp
    ${GX_VULKAN}/WholeFile.cpp
    ${GX_VULKAN}/WorldPipelines.cpp
    ${GX_VULKAN}/WorldTables.cpp
    # What makes and compiles small programs.
    ${CMAKE_SOURCE_DIR}/tools/modern-programs-test/Compiler.cpp
    ${CMAKE_SOURCE_DIR}/tools/modern-programs-test/Made.cpp
    ${CMAKE_SOURCE_DIR}/tools/modern-programs-test/Validator.cpp
    ${TRANSLATOR_SOURCES}
    ${CMAKE_SOURCE_DIR}/engine/graphics/device/BuildingFormulas.cpp
    ${CMAKE_SOURCE_DIR}/engine/graphics/device/LampCells.cpp
    ${CMAKE_SOURCE_DIR}/engine/graphics/device/gpu-resources/Buffer.cpp
    ${CMAKE_SOURCE_DIR}/engine/math/C2Vector.cpp
    ${CMAKE_SOURCE_DIR}/engine/math/C3Vector.cpp
    ${CMAKE_SOURCE_DIR}/engine/models/ModelDrawnBatches.cpp
    ${CMAKE_SOURCE_DIR}/engine/models/ModelFormulas.cpp
    ${CMAKE_SOURCE_DIR}/engine/models/ModelMaterials.cpp
    ${CMAKE_SOURCE_DIR}/engine/models/ModelSurfaces.cpp
)

target_include_directories(GxVulkanTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(GxVulkanTest
    PRIVATE
        ModelData
        ModernPrograms
        volk
        vulkan-memory-allocator
        spirv-headers
        unordered_dense
        zlib
)

target_compile_definitions(GxVulkanTest PRIVATE DXC_EXECUTABLE="${DXC_EXECUTABLE}")

target_compile_features(GxVulkanTest PRIVATE cxx_std_20)

wowdecomp_add_hlsl(GxVulkanTest Blends.hlsl ENTRY LayerVs PROFILE vs_6_6)
wowdecomp_add_hlsl(GxVulkanTest Blends.hlsl ENTRY LayerPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest Blends.hlsl ENTRY LayerJoinedPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ReadDepth.hlsl ENTRY ReadDepthPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ReadScreen.hlsl ENTRY ReadScreenPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ReadFromClip.hlsl ENTRY ReadFromClipVs PROFILE vs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ReadFromClip.hlsl ENTRY ReadFromClipPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ReadTables.hlsl ENTRY ReadTables PROFILE cs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/World.hlsl ENTRY WorldVs PROFILE vs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/World.hlsl ENTRY WorldPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/World.hlsl ENTRY WorldVs PROFILE vs_6_6 NAME WorldTwoStreamsVs DEFINITIONS WORLD_TWO_STREAMS=1)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/World.hlsl ENTRY WorldPs PROFILE ps_6_6 NAME WorldTwoStreamsPs DEFINITIONS WORLD_TWO_STREAMS=1)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/World.hlsl ENTRY WorldVs PROFILE vs_6_6 NAME WorldDepthVs DEFINITIONS WORLD_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/World.hlsl ENTRY WorldDepthPs PROFILE ps_6_6 DEFINITIONS WORLD_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/World.hlsl ENTRY WorldVs PROFILE vs_6_6 NAME WorldTwoStreamsDepthVs DEFINITIONS WORLD_TWO_STREAMS=1 WORLD_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/World.hlsl ENTRY WorldDepthPs PROFILE ps_6_6 NAME WorldTwoStreamsDepthPs DEFINITIONS WORLD_TWO_STREAMS=1 WORLD_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/Model.hlsl ENTRY ModelVs PROFILE vs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/Model.hlsl ENTRY ModelPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/Model.hlsl ENTRY ModelVs PROFILE vs_6_6 NAME ModelDepthVs DEFINITIONS MODEL_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/Model.hlsl ENTRY ModelDepthPs PROFILE ps_6_6 DEFINITIONS MODEL_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/Particle.hlsl ENTRY ParticleVs PROFILE vs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/Particle.hlsl ENTRY ParticlePs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/Particle.hlsl ENTRY ParticleJoinedPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/Ground.hlsl ENTRY GroundVs PROFILE vs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/Ground.hlsl ENTRY GroundPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/GroundLighting.hlsl ENTRY GroundShadowVs PROFILE vs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/GroundLighting.hlsl ENTRY GroundShadowPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/GroundLighting.hlsl ENTRY GroundLampsVs PROFILE vs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/GroundLighting.hlsl ENTRY GroundLampsPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/GroundMove.hlsl ENTRY GroundMove PROFILE cs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/GrassCull.hlsl ENTRY GrassTest PROFILE cs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/GrassCull.hlsl ENTRY GrassCount PROFILE cs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/GrassCull.hlsl ENTRY GrassBegin PROFILE cs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/GrassCull.hlsl ENTRY GrassPlace PROFILE cs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/SunMaps.hlsl ENTRY SunMapVs PROFILE vs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/world-programs/SunMaps.hlsl ENTRY SunMapPs PROFILE ps_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/shader-translator/Fixed.hlsl ENTRY FixedVs PROFILE vs_6_6)
wowdecomp_add_hlsl(GxVulkanTest ${CMAKE_SOURCE_DIR}/engine/graphics/device/shader-translator/Fixed.hlsl ENTRY FixedPs PROFILE ps_6_6)

