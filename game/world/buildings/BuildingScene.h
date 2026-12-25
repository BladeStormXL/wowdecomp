#pragma once

#include <cstdint>
#include <span>
#include <vector>
#include "engine/graphics/device/BuildingRenderer.h"
#include "engine/graphics/device/Types.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/CImVector.h"
#include "game/world/buildings/BuildingData.h"
#include "game/world/lighting/ViewFrame.h"

/**
 * What the programs of the player's files are told of the buildings of a frame: the frame of the view (ViewFrame), the places, the
 * materials and the lights of the groups. BuildingDraw gathers it with its own records, and names what it added by the numbers given here,
 * from 0.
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
        /// Of the values of Number.
        static constexpr uint32_t COUNT = 16;

        bool isUnlit = false;
        bool isFogged = false;
        /// The light a material gives by itself is seen.
        bool hasGlow = true;
        /// Nothing is seen through it, and nothing is cut out, however the material mixes.
        bool isSolid = false;

        uint32_t Number() const { return (this->isUnlit ? 1 : 0) + (this->isFogged ? 2 : 0) + (this->hasGlow ? 4 : 0) + (this->isSolid ? 8 : 0); }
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
    /// Whether the programs have something for the way to mix.
    static bool KnowsBlend(EGxBlend blend) { return blend <= GxBlend_Add; }
    /**
     * @param shader    BuildingMaterial::FileShader: that of the file, or another one for a material it does not fit
     * @param textures  WorldRenderer::TextureWord of each, 0 for none
     */
    uint32_t AddSurface(const BuildingMaterial& material, uint32_t shader, EGxBlend blend, std::span<const uint32_t> textures, const SurfaceUse& use);
    uint32_t AddLight(const GroupLight& group);

    void Prepare(BuildingRenderer& renderer, std::span<const BuildingPart> parts);
    bool IsPrepared() const { return this->m_isPrepared; }
    /// The frame of the view, with its fogs, for what else stands on the ground: as good as ViewFrame::OfView. After Open, as the next two.
    const ModernPrograms::BuildingFrame& Frame() const { return this->m_view->Frame(); }

    /** What the passes over the screen do for the frame, told before Prepare. Open forgets it. */
    struct Passes {
        /// They are drawn: the solid surfaces read their pictures.
        bool drawn = false;
        bool occlusion = false;
        /// What was in the prepass is drawn where its depth is equal.
        bool depthEqual = false;
    };

    void SetPasses(const Passes& passes) { this->m_passes = passes; }
    const BuildingSunMaps& Sun() const { return this->m_view->Sun(); }
    /// The lamps whose light comes into the view, that of the player first, then the nearest; none where the settings have no lamps.
    std::span<const ModernPrograms::Lamp> Lamps() { return this->m_view->Lamps(); }

    private:
    bool m_isPrepared = false;
    Passes m_passes;
    /// That of the view, which the ground and the models share.
    ViewFrame* m_view = nullptr;
    std::vector<ModernPrograms::BuildingPlacement> m_places;
    std::vector<BuildingViewSurface> m_surfaces;
    std::vector<ModernPrograms::BuildingLight> m_lights;
};
