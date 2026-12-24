#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>
#include "engine/graphics/device/BuildingRenderer.h"
#include "engine/graphics/device/Types.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/CImVector.h"
#include "game/world/buildings/BuildingData.h"

/**
 * What the programs of the player's files are told of the newer buildings of a frame: the light of the world, the places, the materials and
 * the lights of the groups. BuildingDraw gathers it with its own records, and names what it added by the numbers given here, from 0.
 */
class BuildingScene {
    public:
    /** The light of a group, for the materials that take it the same way. */
    struct GroupLight {
        /// The ambient colour of the rooms.
        CImVector room;
        /// A window: outside and in a room it has a light of its own.
        bool isWindow = false;
        /// Its rooms have the light of outside.
        bool isLitAsOutside = false;
        /// The player points at the building.
        bool isHighlighted = false;
        /// It has the fog of the rooms in place of that of outside.
        bool hasRoomFog = false;
    };

    /// Whether the shader the file names reads a BuildingLayersVertex.
    static bool ReadsLayers(const BuildingMaterial& material);

    /**
     * Forgets the last frame.
     *
     * @param toView  from what is relative to the camera
     */
    void Open(const C44Matrix& toView);
    /// @param toWorld  of the building, relative to the camera
    uint32_t AddPlace(const C44Matrix& toWorld);
    /// @param textures  WorldRenderer::TextureWord of each, 0 for none
    uint32_t AddSurface(const BuildingMaterial& material, EGxBlend blend, std::span<const uint32_t> textures);
    uint32_t AddLight(const GroupLight& group);

    void Prepare(BuildingRenderer& renderer, std::span<const BuildingPart> parts);
    bool IsPrepared() const { return this->m_isPrepared; }

    private:
    bool m_isPrepared = false;
    ModernPrograms::BuildingFrame m_frame;
    std::array<ModernPrograms::Fog, 1> m_fogs;
    /// That of the rooms, for the groups that have it.
    std::array<ModernPrograms::Fog, 1> m_groupFogs;
    bool m_hasFog = false;
    std::vector<ModernPrograms::BuildingPlacement> m_places;
    std::vector<BuildingViewSurface> m_surfaces;
    std::vector<ModernPrograms::BuildingLight> m_lights;
};
