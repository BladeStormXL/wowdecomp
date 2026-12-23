#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/units/Types.h"

class CreatureSoundDataRec;

struct DEATTHUDSOUNDINFO {
    int32_t landSound;
    int32_t waterSound;

    DEATTHUDSOUNDINFO();
};

void UnitSoundInitialize();
void UnitSoundShutdown();
int32_t GetSoundID(const CreatureSoundDataRec* soundData, UNITSOUNDTYPE soundType);
int32_t CheckUnitSoundTimer(UNITSOUNDTYPE soundType);
