file(GLOB_RECURSE PRIVATE_SOURCES CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "*.cpp")
# modern-programs is a library of its own, with its own CMakeLists.txt. The paths are taken from this folder, so that
# a folder of that name above it excludes nothing.
list(FILTER PRIVATE_SOURCES EXCLUDE REGEX "^modern-programs/")

add_library(Gx STATIC
    ${PRIVATE_SOURCES}
)

target_include_directories(Gx
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(Gx
    PRIVATE
        ModernPrograms
        volk
        vulkan-memory-allocator
        spirv-headers
        unordered_dense
        zlib
)

# The Vulkan device is C++20; the headers the rest of the client includes stay C++17.
target_compile_features(Gx PRIVATE cxx_std_20)

wowdecomp_add_hlsl(Gx shader-translator/Fixed.hlsl ENTRY FixedVs PROFILE vs_6_6)
wowdecomp_add_hlsl(Gx shader-translator/Fixed.hlsl ENTRY FixedPs PROFILE ps_6_6)
wowdecomp_add_hlsl(Gx world-programs/World.hlsl ENTRY WorldVs PROFILE vs_6_6)
wowdecomp_add_hlsl(Gx world-programs/World.hlsl ENTRY WorldPs PROFILE ps_6_6)
wowdecomp_add_hlsl(Gx world-programs/World.hlsl ENTRY WorldVs PROFILE vs_6_6 NAME WorldTwoStreamsVs DEFINITIONS WORLD_TWO_STREAMS=1)
wowdecomp_add_hlsl(Gx world-programs/World.hlsl ENTRY WorldPs PROFILE ps_6_6 NAME WorldTwoStreamsPs DEFINITIONS WORLD_TWO_STREAMS=1)
wowdecomp_add_hlsl(Gx world-programs/World.hlsl ENTRY WorldVs PROFILE vs_6_6 NAME WorldDepthVs DEFINITIONS WORLD_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(Gx world-programs/World.hlsl ENTRY WorldDepthPs PROFILE ps_6_6 DEFINITIONS WORLD_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(Gx world-programs/World.hlsl ENTRY WorldVs PROFILE vs_6_6 NAME WorldTwoStreamsDepthVs DEFINITIONS WORLD_TWO_STREAMS=1 WORLD_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(Gx world-programs/World.hlsl ENTRY WorldDepthPs PROFILE ps_6_6 NAME WorldTwoStreamsDepthPs DEFINITIONS WORLD_TWO_STREAMS=1 WORLD_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(Gx world-programs/Model.hlsl ENTRY ModelVs PROFILE vs_6_6)
wowdecomp_add_hlsl(Gx world-programs/Model.hlsl ENTRY ModelPs PROFILE ps_6_6)
wowdecomp_add_hlsl(Gx world-programs/Model.hlsl ENTRY ModelVs PROFILE vs_6_6 NAME ModelDepthVs DEFINITIONS MODEL_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(Gx world-programs/Model.hlsl ENTRY ModelDepthPs PROFILE ps_6_6 DEFINITIONS MODEL_DEPTH_NORMALS=1)
wowdecomp_add_hlsl(Gx world-programs/Particle.hlsl ENTRY ParticleVs PROFILE vs_6_6)
wowdecomp_add_hlsl(Gx world-programs/Particle.hlsl ENTRY ParticlePs PROFILE ps_6_6)
wowdecomp_add_hlsl(Gx world-programs/Particle.hlsl ENTRY ParticleJoinedPs PROFILE ps_6_6)
wowdecomp_add_hlsl(Gx world-programs/Ground.hlsl ENTRY GroundVs PROFILE vs_6_6)
wowdecomp_add_hlsl(Gx world-programs/Ground.hlsl ENTRY GroundPs PROFILE ps_6_6)
wowdecomp_add_hlsl(Gx world-programs/GroundLighting.hlsl ENTRY GroundShadowVs PROFILE vs_6_6)
wowdecomp_add_hlsl(Gx world-programs/GroundLighting.hlsl ENTRY GroundShadowPs PROFILE ps_6_6)
wowdecomp_add_hlsl(Gx world-programs/GroundLighting.hlsl ENTRY GroundLampsVs PROFILE vs_6_6)
wowdecomp_add_hlsl(Gx world-programs/GroundLighting.hlsl ENTRY GroundLampsPs PROFILE ps_6_6)
wowdecomp_add_hlsl(Gx world-programs/GroundMove.hlsl ENTRY GroundMove PROFILE cs_6_6)
wowdecomp_add_hlsl(Gx world-programs/GrassCull.hlsl ENTRY GrassTest PROFILE cs_6_6)
wowdecomp_add_hlsl(Gx world-programs/GrassCull.hlsl ENTRY GrassCount PROFILE cs_6_6)
wowdecomp_add_hlsl(Gx world-programs/GrassCull.hlsl ENTRY GrassBegin PROFILE cs_6_6)
wowdecomp_add_hlsl(Gx world-programs/GrassCull.hlsl ENTRY GrassPlace PROFILE cs_6_6)
wowdecomp_add_hlsl(Gx world-programs/SunMaps.hlsl ENTRY SunMapVs PROFILE vs_6_6)
wowdecomp_add_hlsl(Gx world-programs/SunMaps.hlsl ENTRY SunMapPs PROFILE ps_6_6)
