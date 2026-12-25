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
        /// A window has a light of its own. Between inside and outside that is the light of outside alone, and the room keeps its own.
        bool isWindow = false;
        /// Each vertex says how much of it is outside.
        bool isBetween = false;
        /// A surface without light. Between inside and outside only its part outside is: the room lights the rest.
        bool isUnlit = false;
        /// Its rooms have the light of outside.
        bool isLitAsOutside = false;
        /// The player points at the building.
        bool isHighlighted = false;
        /// It has the fog of the rooms in place of that of outside.
        bool hasRoomFog = false;
    };

    /** What the flags of a material do to a batch. The material alone does not say it: the game hears them for some batches only. */
    struct SurfaceUse {
        bool isUnlit = false;
        bool isFogged = false;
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
    uint32_t AddSurface(const BuildingMaterial& material, EGxBlend blend, std::span<const uint32_t> textures, const SurfaceUse& use);
    uint32_t AddLight(const GroupLight& group);

    /// What Prepare asks of a picture, by whether the sun has maps.
    static void FindQuality(bool hasSunMaps, ModernPrograms::BuildingQuality& quality, ModernPrograms::SceneWays& ways);
    void Prepare(BuildingRenderer& renderer, std::span<const BuildingPart> parts);
    bool IsPrepared() const { return this->m_isPrepared; }
    /// The frame of the view, with its fogs, for what else stands on the ground: good until the next Open.
    const ModernPrograms::BuildingFrame& Frame() const { return this->m_frame; }

    /** What the passes over the screen do for the frame, told before Prepare. Open forgets it. */
    struct Passes {
        /// They are drawn: the solid surfaces read their pictures.
        bool drawn = false;
        bool occlusion = false;
        /// What was in the prepass is drawn where its depth is equal.
        bool depthEqual = false;
    };

    void SetPasses(const Passes& passes) { this->m_passes = passes; }
    const BuildingSunMaps& Sun() const { return this->m_sun; }
    /// The lamps whose light comes into the view, that of the player first, then the nearest; none where the settings have no lamps.
    std::span<const ModernPrograms::BuildingLamp> Lamps();

    private:
    /**
     * The lamp of the player, then those of the models and of the files of the buildings, the nearest first: all whose light comes into the
     * view. What gives a lamp
     * may be out of sight itself.
     */
    void FindLamps();

    bool m_isPrepared = false;
    Passes m_passes;
    bool m_hasLamps = false;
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
