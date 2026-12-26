#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/units/Unit.h"

class CGWorldFrame;

/** A unit from one frame to the next: what is brought up to date before it is drawn, whether it is drawn, how clear it is. */
namespace Units {
    void PostAnimate(Unit unit, CGWorldFrame* worldFrame);
    bool HasNoShadowBlob(Unit unit);
    void InitWheels(Unit unit);
    void SetMaxAlpha(Unit unit, float alpha);
    void StartProceduralFade(Unit unit, uint8_t alpha, uint32_t type, uint32_t time, uint32_t hold, uint32_t endAlpha);
    void UpdateDisplay(Unit unit, uint32_t now);
    void ApplyModelFade(Unit unit);
    BOOL IsDeadOrAttachmentDying(Unit unit);
    void RotateWheels(Unit unit);
    extern uint8_t s_attackTargetColor[4];
}
