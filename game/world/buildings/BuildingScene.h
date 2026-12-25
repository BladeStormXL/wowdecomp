#pragma once

#include <cstdint>
#include <span>
#include <vector>
#include "engine/graphics/device/BuildingRenderer.h"
#include "engine/graphics/device/Types.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/CImVector.h"
#include "game/world/buildings/BuildingData.h"
#include "game/world/terrain/GroundFogs.h"

class CM2Light;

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
    ///  fogged    the material alone does not say it: the game reads its flag for some batches only
    uint32_t AddSurface(const BuildingMaterial& material, EGxBlend blend, std::span<const uint32_t> textures, bool fogged);
    uint32_t AddLight(const GroupLight& group);
    /**
     * The lamps the files of a building give one of its groups. Two groups may give the same one.
     *
     * @param toWorld  of the building, relative to the camera
     */
    void AddLamps(const BuildingRoot& root, const BuildingGroup& group, const C44Matrix& toWorld);

    void Prepare(BuildingRenderer& renderer, std::span<const BuildingPart> parts);
    bool IsPrepared() const { return this->m_isPrepared; }
    /// The frame of the view, with its fogs, for what else stands on the ground: good until the next Open.
    const ModernPrograms::BuildingFrame& Frame() const { return this->m_frame; }

    private:
    /// Joins the lamps of the models to those of the buildings, the nearest first.
    void FindLamps();

    bool m_isPrepared = false;
    ModernPrograms::BuildingFrame m_frame;
    GroundFogList m_fogs;
    /// Those of the rooms, for the groups that have them.
    GroundFogList m_roomFogs;
    BuildingSunMaps m_sun;
    std::vector<ModernPrograms::BuildingLamp> m_lamps;
    std::vector<const CM2Light*> m_pointLights;
    std::vector<ModernPrograms::BuildingPlacement> m_places;
    std::vector<BuildingViewSurface> m_surfaces;
    std::vector<ModernPrograms::BuildingLight> m_lights;
};
