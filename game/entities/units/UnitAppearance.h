#pragma once

#include <cstdint>
#include "game/entities/units/Types.h"

class CCharacterComponent;
class CM2Model;
class CreatureDisplayInfoExtraRec;
class CreatureDisplayInfoRec;
class CreatureModelDataRec;
class CreatureSoundDataRec;
class UnitBloodLevelsRec;

/**
 * What decides how a unit looks: the records of its display, the parts of its body and the weapons it shows. Every unit
 * has this box from its constructor to the end of its destructor. The records belong to the client database and the
 * component to the unit, which frees it or hands it on before the box goes: the box frees nothing but itself.
 */
struct UnitAppearance {
    const CreatureDisplayInfoRec* m_displayInfo = nullptr;
    const CreatureDisplayInfoExtraRec* m_displayInfoExtra = nullptr;
    const CreatureModelDataRec* m_modelData = nullptr;
    const CreatureSoundDataRec* m_soundData = nullptr;
    const CreatureSoundDataRec* m_soundDataOverride = nullptr;
    const UnitBloodLevelsRec* m_bloodRec = nullptr;
    uint32_t m_critterDisplayCreatureId = 0;
    int32_t m_displayId = 0; // the display the records above were read for
    float m_modelScale = 1.0f;
    uint8_t m_shapeshiftSuppressed = 0;
    CM2Model* m_rangedWeaponModel = nullptr; // the unit holds one reference
    CM2Model* m_ammoModel = nullptr;         // the unit holds one reference
    uint32_t m_ammoDisplayId = 0;
    CCharacterComponent* m_characterComponent = nullptr; // of a unit drawn from the parts of a character
    WEAPONMODE m_previousSheatheState = static_cast<WEAPONMODE>(0);
    WEAPONMODE m_sheatheState = static_cast<WEAPONMODE>(0);
};
