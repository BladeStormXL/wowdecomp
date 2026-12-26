#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <vector>
#include "engine/graphics/device/FarGroundRenderer.h"
#include "engine/math/C3Vector.h"
#include "game/world/terrain/CoarseGround.h"
#include "game/world/terrain/CoarseGroundChoice.h"
#include "game/world/terrain/TerrainData.h"

class CMapAreaLow;
class CMapChunk;

/**
 * Has the coarse ground of the newer maps (CoarseGroundKeep.h) drawn by the device (FarGroundRenderer.h) in place of the full chunks that are
 * far, and of the low detail of the map behind them.
 *
 * A tile takes the place of its full ground once all it is drawn with is there, and not one frame before: until then, and wherever a tile has
 * no coarse file, the ground is what it was. The setting modernFarGround at 0 leaves all of it as it was, at once.
 */
namespace CoarseGroundDraw {

/**
 * What one view shows of the far ground, from the start of its culling to its draws. Views do not know each other.
 */
class View {
    public:
    /**
     * A new culling starts: which squares are shown, from where the eye is.
     *
     * @param isMain  as for CoarseGroundKeep::Choose
     */
    void Choose(const C3Vector& eye, uint32_t coarser, bool isMain);
    /// Keeps the chosen squares the frustum of the culling sees, beside those of the calls before.
    void Cull();
    void Clear();

    /**
     * A chunk of the culling is in view.
     *
     * @return true when it is not to be drawn: a square stands in its place, and is drawn whatever the frustum says of its own box, whose
     *         heights are not quite those of the chunk
     */
    bool Replaces(const CMapChunk& chunk);
    /// The low detail of a tile is not to be drawn: the view was made ready, and shows all of the tile before its far end.
    bool Covers(const CMapAreaLow& area) const;

    /// Something is to be drawn.
    bool HasPieces() const { return !this->m_pieces.empty(); }
    /**
     * Makes ready what Cull kept.
     *
     * @return false when nothing of it will be drawn: then every chunk is to be drawn as if Replaces had said no
     */
    bool Prepare(const GroundView& view);
    /// In the same frame. @return false when it drew nothing
    [[nodiscard]] bool Draw(bool afterPrepass) const;

#ifdef WOWDECOMP_DEBUG_FEATURES
    /// By the squares that Prepare made ready, whatever Replaces said.
    uint32_t TimesCovered(const CMapChunk& chunk) const;
#endif

    uint32_t Tiles() const { return static_cast<uint32_t>(this->m_tiles.size()); }
    uint32_t Pieces() const { return static_cast<uint32_t>(this->m_pieces.size()); }

    private:
    struct Tile {
        uint32_t number = 0;
        const CoarseGround* ground = nullptr;
        CoarseGroundChoice::Choice choice;
        std::bitset<CoarseGround::SQUARES> seen;
        /// The chosen square over each place as wide as one of the finest, a row after the other; NO_SQUARE for the full ground.
        std::array<uint8_t, CoarseGround::FINEST_PER_SIDE * CoarseGround::FINEST_PER_SIDE> over = {};
        /// From the eye to the farthest place of the tile.
        float farthest = 0.0f;
    };

    static constexpr uint8_t NO_SQUARE = UINT8_MAX;

    const Tile* Find(uint32_t tile) const { return this->m_numbers[tile] ? &this->m_tiles[this->m_numbers[tile] - 1] : nullptr; }

    std::vector<Tile> m_tiles;
    /// In m_tiles, plus one, by the tile of the map.
    std::array<uint8_t, TERRAIN_TILES_PER_MAP> m_numbers = {};
    std::vector<FarGroundPiece> m_pieces;
    /// FarGroundRenderer::Prepare.
    uint32_t m_prepared = 0;
};

/// The view of the screen.
View& Main();

/** Once a frame, after CoarseGroundKeep::Update: asks for the tiles, makes their meshes on the job threads, and gives a few to the card. */
void Update(const C3Vector& eye);
/** The map is closed, after CoarseGroundKeep::Unload. */
void Unload();

struct Counts {
    /// Told by the keeper, and on the card with all they need.
    uint32_t tiles = 0;
    uint32_t ready = 0;
};

Counts Count();

} // namespace CoarseGroundDraw
