#pragma once

#include <cstdint>
#include <span>
#include <vector>
#include "engine/graphics/device/BuildingRenderer.h"
#include "engine/graphics/device/modern-programs/Scene.h"
#include "game/world/terrain/GroundFogs.h"

class C44Matrix;
class CM2Light;

/**
 * What the programs of the player's files are told of a view, whatever they draw in it and whatever the map: where the camera is, the
 * light of the place with its ambient colour by side, the fogs of the view and of the rooms, the maps of the sun and the lamps. All of it
 * is what the client has for the view at that time, so a stock map gives it as a newer one does: one colour for all sides, one fog made
 * of the line of the client, the lights of the models as lamps.
 *
 * Buildings, models and ground that take their numbers here are lit alike and go into the fog together.
 */
class ViewFrame {
    public:
    /**
     * The one of the view that is drawn now, good until another view asks for it. The first who asks has it read the light, the fogs and the
     * maps of the sun, which hold for the view: the ground, the buildings and the models share it. Between DayNight::UpdateFog and the end of
     * the frame, once the maps of the sun are drawn. On the main thread.
     *
     * @param toView  from what is relative to the camera
     */
    static ViewFrame& OfView(const C44Matrix& toView);
    /// With its fogs and those of the rooms.
    const ModernPrograms::SceneFrame& Frame() const { return this->m_frame; }
    /// The maps of the outside, none where the client has none now or the sun gives no shadow.
    const BuildingSunMaps& Sun() const { return this->m_sun; }
    /// How many fogs the rooms have of their own: 0 where they have those of the view.
    uint32_t RoomFogCount() const { return this->m_roomFogs.count; }
    /// The lamps whose light comes into the view, that of the player first, then the nearest; none where the settings have no lamps.
    std::span<const ModernPrograms::Lamp> Lamps();

    /**
     * Fits the light of what these programs draw among things the programs of the game draw: those leave most of the light in a shadow,
     * these take all of the sun away. A part of the sun becomes ambient light, so that the shade is as dark as that around it and what
     * faces the sun stays about as bright. What faces away from the sun gets lighter by it.
     */
    static void FitToGameShadows(ModernPrograms::Light& light);
    /// What a picture may ask of the programs with the settings of now, by whether the sun has maps.
    static void FindQuality(bool hasSunMaps, ModernPrograms::BuildingQuality& quality, ModernPrograms::SceneWays& ways);

    private:
    void Open(const C44Matrix& toView);
    /**
     * The lamp of the player, then those of the models and of the files of the buildings, the nearest first: all whose light comes into the
     * view. What gives a lamp may be out of sight itself.
     */
    void FindLamps();

    bool m_hasLamps = false;
    ModernPrograms::SceneFrame m_frame;
    GroundFogList m_fogs;
    /// Those of the rooms, for what stands in one that has them.
    GroundFogList m_roomFogs;
    BuildingSunMaps m_sun;
    std::vector<ModernPrograms::Lamp> m_lamps;
    std::vector<const CM2Light*> m_pointLights;
};
