#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include "engine/graphics/device/WorldRenderer.h"
#include "game/world/buildings/BuildingData.h"

class BuildingScene;
class CM2Lighting;
class CMapObj;
class CMapObjDef;
class CMapObjDefGroup;
class CMapObjGroup;

/** What the drawing keeps of a newer building from one frame to the next. The building owns it. */
struct BuildingDrawData {
    struct Material {
        MaterialNumber number;
        WorldPipeline pipeline;
        /// The textures of its record: one that comes back under another number needs another record.
        std::array<uint32_t, BuildingMaterial::MAX_TEXTURES> words = {};
        /// TextureReplacements when they were found: they hold until it changes.
        uint32_t replacements = 0;
        /// The frame the rest was found for.
        uint32_t frame = 0;
        /// All its textures are there.
        bool ready = false;
        /// Rows of parameters: the light it gives by itself, without and with the highlight of the building. 0 while there is none.
        std::array<uint32_t, 2> glow = {};
        /// Its places in the scene of the player's programs by BuildingScene::SurfaceUse, first unlit and then fogged, and one more. 0 while
        /// it has none.
        std::array<std::array<uint32_t, 2>, 2> surfaces = {};
    };

    BuildingDrawData() = default;
    /// The frames under way may still read the materials: the renderer waits for them.
    ~BuildingDrawData();
    BuildingDrawData(const BuildingDrawData&) = delete;
    BuildingDrawData& operator=(const BuildingDrawData&) = delete;

    /// One for each of the root.
    std::vector<Material> materials;
};

/**
 * Draws the newer buildings with the programs of the world (WorldRenderer.h). The stock ones keep the client's own.
 *
 * The visible groups are gathered between Begin and End, which draws the solid surfaces in the order the groups came in. The ones that
 * are seen through write no depth, so what is drawn after them would cover them: they wait for DrawSeenThrough, and go from the
 * farthest group to the nearest. Inside a group the order of the file is kept, since some surfaces lie on others.
 *
 * What has no room or no memory is left out of the frame and asked again in the next one; one whose second stream has none is drawn
 * with the plain program. On the main thread.
 *
 * A frame does not wait for the program of a surface: until it is made, or where the card refuses it, the surface is drawn with a
 * plain one, which shows its first texture in the same light. One that is met during play may be left out for the frames the
 * plain one is made in.
 */
namespace BuildingDraw {

/** Has the programs of a newer building made, as soon as its root is read, the plain ones first. A stock one needs none. */
void Prepare(const BuildingRoot& root);

/** Waits for the plain programs of the buildings that were read, behind a loading screen. */
void FinishPlain();

/** Before the visible groups, once the shadow maps are drawn and the view is set. */
void Begin();

/**
 * The placed group the next calls of AddGroup are for. All three have to live until then.
 *
 * @param lighting     the lights that reach it
 * @param highlighted  whether the building is one the player points at
 */
void SetGroup(const CMapObjDef& def, const CMapObjDefGroup& group, const CM2Lighting& lighting, bool highlighted);

/**
 * Adds what the current frustum sees of the group and was not added yet.
 *
 * @param index  0 for the first frustum of the group in this frame
 * @return       false when the group is not for these programs: the caller draws it
 */
bool AddGroup(CMapObjGroup& group, uint32_t index);

/** Draws what was added, but for what is seen through. */
void End();

/**
 * Draws the rest, once: after the sky, the solid models and the liquids, and before the models that are seen through. Without
 * anything to draw it does nothing. What it was not called for is forgotten at the next Begin.
 */
void DrawSeenThrough();

/**
 * The scene the buildings of this view opened for the programs of the player's files, made ready for the frame being recorded: the models
 * of the view share it. From the first group of a view to the next Begin, or from End where the passes over the screen opened it.
 *
 * @return null when neither a building of the view nor the passes opened one
 */
BuildingScene* PrepareScene();

/** For the tools: false has the client's own programs draw the newer buildings too, as far as they can. */
void SetEnabled(bool enabled);

/** For the tools: false leaves the programs of the player's files out. */
void UsePlayersPrograms(bool use);

} // namespace BuildingDraw
