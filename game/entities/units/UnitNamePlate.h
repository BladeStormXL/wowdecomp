#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitState.h"

class C2Vector;
class CGNamePlateFrame;
class CGWorldFrame;

/**
 * What a unit keeps for its name plate. A unit has no such box while it shows no plate. The frame is the interface's: it
 * goes from one unit to the next, holds its own place on the screen, and stays when the box goes.
 */
struct UnitNamePlate {
    CGNamePlateFrame* m_frame = nullptr;
};

/** The plate over the head of a unit, and the bubble of what it says. */
namespace Units {
    void UnitNameplatesReposition(CGWorldFrame* worldFrame);
    void ClearNamePlateFocus();
    void SetNamePlateFocus(const C2Vector& position);
    void NamePlateClearAll();

    // Deferred name plate refresh requests, named after their NamePlate* setters.
    enum NAMEPLATE_FLAGS : uint32_t {
        NAMEPLATE_FLAG_RESORT_ALL = 0x1,
        NAMEPLATE_FLAG_UPDATE_LEVELS = 0x2,
        NAMEPLATE_FLAG_UPDATE_COLOR = 0x4,
    };
    extern uint32_t s_namePlateFlags; // NAMEPLATE_FLAGS
    extern CGNamePlateFrame* s_namePlateFocus;
    void NamePlateSetResortAll(bool enable);
    void NamePlateUpdateLevels(bool enable);
    void NamePlateUpdateColor(bool enable);
    void StopNamePlateSpellbar(Unit unit);
    void ChatBubbleShow(Unit unit, int32_t type, const char* text);
    void ChatBubbleRemove(Unit unit);
    void RecreateNamePlate(Unit unit);
    void NamePlateAddOrUpdate(Unit unit, const C3Vector& position, CGWorldFrame* worldFrame);
    BOOL ShouldShowNamePlate(Unit unit, CGWorldFrame* worldFrame, C3Vector* position);

    /** The frame of its name plate, null while it shows none. */
    inline CGNamePlateFrame* GetNamePlateFrame(Unit unit) {
        return unit.State().m_namePlate ? unit.State().m_namePlate->m_frame : nullptr;
    }
    void MakeNamePlate(Unit unit, CGNamePlateFrame* frame);
    void ReleaseNamePlate(Unit unit);
    void DestroyNamePlate(Unit unit);
    void NamePlateUpdateRaidTarget(Unit unit);
    extern TSList<CGNamePlateFrame> s_unusedNamePlates;
}
