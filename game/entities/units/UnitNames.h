#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitBehaviour.h"

class ChrClassesRec;
class ChrRacesRec;
class NameCache;

void NameQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
const char* GetObjectNameFromGuid(const WOWGUID& guid);

/** How a unit is called: its name, its title, its race and its class, what is written over it. */
namespace Units {
    const char* GetDisplayClassNameFromRecord(const ChrClassesRec* rec, int32_t sex, int32_t* displaySex);
    const char* GetDisplayRaceNameFromRecord(const ChrRacesRec* rec, int32_t sex, int32_t* displaySex);
    const char* GetDisplayClassName(Unit unit, const NameCache* name);
    const char* GetDisplayRaceName(Unit unit, const NameCache* name);
    const char* GetDisplayRaceName(Unit unit, const NameCache* name, int32_t* displaySex);
    const char* GetDisplayClassName(Unit unit, const NameCache* name, int32_t* displaySex);
    int32_t GetDisplayRaceGender(Unit unit, const NameCache* name);
    int32_t GetDisplayClassGender(Unit unit, const NameCache* name);
    int32_t GetRecordForTitle(int32_t maskId);

    inline void GetAFKText(Unit unit, char* buffer, uint32_t size) {
        unit.Behaviour().m_getAFKText(*unit, buffer, size);
    }

    inline void GetDNDText(Unit unit, char* buffer, uint32_t size) {
        unit.Behaviour().m_getDNDText(*unit, buffer, size);
    }

    inline void GetGMText(Unit unit, char* buffer, uint32_t size) {
        unit.Behaviour().m_getGMText(*unit, buffer, size);
    }

    inline void GetDevText(Unit unit, char* buffer, uint32_t size) {
        unit.Behaviour().m_getDevText(*unit, buffer, size);
    }
    const char* GetPortraitTextureName(Unit unit);
    uint32_t GetPortraitDisplayId(Unit unit);
    bool ShowFactionTooltip(Unit unit);
    const char* GetUnitTitle(Unit unit);
    uint32_t GetDisplayRace(Unit unit);
    UNIT_SEX GetDisplaySex(Unit unit);
    void ShowPlayerPVPHonorGained(Unit unit, WOWGUID victim, int32_t rank, int32_t honor);
    char* GetUnitChosenTitle(Unit unit, char* buffer, uint32_t size, BOOL showTitle, int32_t* lines);
    const char* GetUnitName(Unit unit, const char** realm, int32_t followOverride);
    const char* GetVisibleUnitName(Unit unit, const char** realm, int32_t followOverride);
    void UpdateUnitNameText(Unit unit);
    void UpdateUnitNameColor(Unit unit);
    int32_t UpdateObjectNameStringForUnit(Unit unit, int32_t flags, char* buffer, uint32_t size, BOOL resolveMirrorImage);
    extern const char* s_genderSuffix[2];
}
