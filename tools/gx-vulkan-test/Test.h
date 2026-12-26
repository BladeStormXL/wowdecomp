#pragma once

#include <string>
#include "engine/graphics/device/vulkan/Bindless.h"
#include "engine/graphics/device/vulkan/Context.h"
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/graphics/device/vulkan/GamePipelines.h"
#include "engine/graphics/device/vulkan/Pipelines.h"
#include "engine/graphics/device/vulkan/Swapchain.h"

/**
 * The parts of the layer a check works with, a target and a triangle.
 */
struct Test {
    GxVk::Context context;
    GxVk::Frames frames;
    GxVk::Bindless bindless;
    GxVk::Pipelines pipelines;
    /// The threads that make those of the world.
    GxVk::GamePipelines makers;
    GxVk::Swapchain swapchain;
    GxVk::Image color;
    GxVk::Image depth;
    /// With several samples, what the draws go to: `color` gets their mean at the end of a pass.
    GxVk::Image samples;
    GxVk::Buffer readback;
    GxVk::PipelineDesc desc;

    bool Create(HWND window, const char* cacheFile);
    void Destroy();
    void MakeTargets(uint32_t width, uint32_t height, VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT);
    /// Opens a pass on the targets, cleared to blue, and sets every dynamic state.
    VkCommandBuffer BeginPass();
    void Draw(VkPrimitiveTopology topology, uint32_t draws);
    void ReadBack();
    const uint8_t* Pixel(uint32_t x, uint32_t y) const { return this->readback.mapped + (y * this->color.width + x) * 4; }
};

/**
 * Prints a check; one that does not hold is a failure of the test.
 */
void Expect(bool condition, const char* what);

/// Layouts.cpp: the records and the blocks both languages read.
void CheckLayouts();

namespace GxVk {
class WorldTables;
}

/// WorldPipelines.cpp: the pipelines of our world programs, and what these draw.
void CheckWorldPipelines(Test& test);
/// ModelDrawnBatches.cpp: which batches of a stock skin are drawn as one.
void CheckModelDrawnBatches();
/// ModelMaterials.cpp: the records of the models of a file.
void CheckModelMaterials();
/// WorldTables.cpp: the tables our world programs read.
void CheckWorldTables(Test& test);
/// Particles.cpp: the styles of the particles, their room in a frame, and quads drawn from them.
void CheckParticles(Test& test);
/// Ground.cpp: the ground of the newer maps. It leaves other targets.
void CheckGround(Test& test);
/// GroundLighting.cpp: the shadows and the lamps of the same ground, in pictures of the screen. It leaves other targets.
void CheckGroundLighting(Test& test);
/// PlayerGround.cpp: the same ground drawn by the programs of a player's files. @param folder  of these, null for none
void CheckPlayerGround(Test& test, const char* folder);
/// Buildings.cpp: the newer buildings, drawn by the same. It leaves other targets.
void CheckBuildings(Test& test, const char* folder);
/// Grass.cpp: the plants of the ground, chosen by the card and drawn by small programs and by those of a player's files. It leaves other targets.
void CheckGrass(Test& test, const char* folder);
/// Bending.cpp: the particles that bend the scene, by small programs and by those of a player's files. It leaves other targets.
void CheckBending(Test& test, const char* folder);
/// Decals.cpp: a sheet that is laid on what is behind it, by small programs and by those of a player's files. It leaves other targets.
void CheckDecals(Test& test, const char* folder);
/// FarGround.cpp: a tile of the ground seen from far, by small programs and by those of a player's files. It leaves other targets.
void CheckFarGround(Test& test, const char* folder);
/// Smoothing.cpp: the smoothing of the edges of a picture, by small programs and by those of a player's files.
void CheckSmoothing(Test& test, const char* folder);
/// WaterPlaces.cpp: where the programs of the water read the pictures of the screen. It leaves other targets.
void CheckWaterPlaces(Test& test);
/// Translates the files "vertex" and "pixel" of a folder with a cache, for several of these at once. @return what the process ends with
int TranslateOnly(const char* files, const char* cache);
/// Begins the same with a translator that ends the process.
int TranslateAndDie(const char* files, const char* cache);
/// ProgramPacks.cpp: the file that keeps the translations of the start, and the start that fills it. No device.
void CheckProgramPacks();
/// What a program started by these checks does. @return what the process ends with
int RunProgramPackChild(const char* mode, const char* folder, const char* value);
/// Blends.cpp: two blends in one pipeline.
void CheckBlends(Test& test);
/// GamePipelines.cpp: the pipelines of the game, linked, replaced, and known from a file.
void CheckGamePipelines(Test& test, const std::string& file);
/// Leaves a material, a style and a texture in the tables, whose device goes away.
void LeaveWorldTables(Test& test, GxVk::WorldTables& tables);
/// Finds them again with another device.
void CheckRestoredTables(Test& test, GxVk::WorldTables& tables);
