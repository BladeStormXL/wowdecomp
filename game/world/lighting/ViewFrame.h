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
     * Reads the light, the fogs and the maps of the sun of the view that is drawn now. Between DayNight::UpdateFog and the end of the
     * frame, once the maps of the sun are drawn.
     *
     * @param toView  from what is relative to the camera
     */
    void Open(const C44Matrix& toView);
    /// With its fogs and those of the rooms: good until the next Open.
    const ModernPrograms::SceneFrame& Frame() const { return this->m_frame; }
    /// The maps of the outside, none where the client has none now.
    const BuildingSunMaps& Sun() const { return this->m_sun; }
    /// How many fogs the rooms have of their own: 0 where they have those of the view.
    uint32_t RoomFogCount() const { return this->m_roomFogs.count; }
    /**
     * The lamps of the models and those of the files of the buildings whose light comes into the view, the nearest first. What gives a
     * lamp may be out of sight itself. They are looked for at each call.
     */
    std::span<const ModernPrograms::Lamp> FindLamps();

    /// What a picture may ask of the programs with the settings of now, by whether the sun has maps.
    static void FindQuality(bool hasSunMaps, ModernPrograms::BuildingQuality& quality, ModernPrograms::SceneWays& ways);

    private:
    ModernPrograms::SceneFrame m_frame;
    GroundFogList m_fogs;
    /// Those of the rooms, for what stands in one that has them.
    GroundFogList m_roomFogs;
    BuildingSunMaps m_sun;
    std::vector<ModernPrograms::Lamp> m_lamps;
    std::vector<const CM2Light*> m_pointLights;
};
