#pragma once

#include <cstdint>
#include <span>

class CChunkLiquid;

namespace Liquid {
class CRenderer;
class ISheet;
}

/**
 * Has the water of the maps of CMap::DrawsNewer drawn with the programs of the player's files (WaterRenderer.h): the rivers, the lakes
 * and the seas whose row of the newer LiquidType says it is that water. All other liquids stay with their materials (Liquid.h), and so
 * does a sheet that is not ready: nothing waits, and nothing is missing.
 *
 * It takes the colours of the light tables from the day and night code, and the light and the fogs of the view from ViewFrame.
 *
 * They are choices of the player, read each frame: modernWater (0 for the water of the game), waterDetail, reflectionMode, rippleDetail and
 * refraction. On the main thread.
 */
namespace WaterDraw {

/** Once, with the other settings of the world. */
void Register();

/// Whether the newer tables say a liquid of the files is water of these programs, whether or not they can draw it now.
bool IsWater(uint32_t type);

/**
 * What draws the liquids of a batch in the place of their material, whatever the settings say now.
 *
 * @param liquids  of one liquid of the files. They stay as long as what is returned
 * @return null where the tables have no such water: its material draws it always
 */
Liquid::ISheet* MakeSheet(std::span<CChunkLiquid* const> liquids);

/// Draws what it can of the blended liquids that are queued, and takes them out of the queue. Before CRenderer::Flush.
void Draw(Liquid::CRenderer& renderer);

/// Gives the pictures of the liquids back. Once no sheet is left.
void Close();

} // namespace WaterDraw
