#pragma once

#include <cstdint>
#include <span>
#include <vector>
#include "engine/models/M2Data.h"

/**
 * The geometry of a skin of a file.
 */
struct ModelGeometry {
    std::span<const M2Batch> batches;
    std::span<const M2SkinSection> sections;
    /// Three for each triangle, in vertices.
    std::span<const uint16_t> indices;
    /// Their places in points.
    std::span<const uint16_t> vertices;
    std::span<const M2Vertex> points;
};

/**
 * Finds the batches of a file that lie over one another: the layers of a section, and the sections that have a triangle in common.
 *
 * Such batches pass each other's depth test only where their depths are equal, which two programs do not promise.
 *
 * @return for each batch, a bit for the surface it shares with others; 0 for one that is alone. Past 63 surfaces, some have the same bit
 */
std::vector<uint64_t> FindSharedSurfaces(const ModelGeometry& geometry);

/**
 * Who draws the surfaces of a model: our own programs or those of the game.
 */
class SurfaceSides {
    public:
    /// @param surfaces  those of a batch, of FindSharedSurfaces
    void Add(uint64_t surfaces, bool ours) {
        (ours ? this->m_ours : this->m_theirs) |= surfaces;
    }

    /// Whether no surface is drawn by both.
    bool AreApart() const {
        return !(this->m_ours & this->m_theirs);
    }

    private:
    uint64_t m_ours = 0;
    uint64_t m_theirs = 0;
};
