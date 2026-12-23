#ifndef WOW_SOURCE_UI_NAMEPLATEFRAME_H
#define WOW_SOURCE_UI_NAMEPLATEFRAME_H

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "game/entities/objects/WGUID.h"

class CGSimpleHealthBar;
class CGUnit_C;
class CSimpleFontString;
class CSimpleStatusBar;
class CSimpleTexture;

class CGNamePlateFrame : public TSLinkedNode<CGNamePlateFrame>, public CSimpleFrame {
    public:
    static CDataAllocator s_namePlateHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_namePlateHeap.BytesPerData());
        return s_namePlateHeap.GetData(0, typeid(CGNamePlateFrame).name(), SLOG_OBJECT);
    }

    static void operator delete(void* ptr);
    static CGNamePlateFrame* GetNamePlateFocus();
    static CGNamePlateFrame* GetNewNameplateFrame(CSimpleFrame* parent);

    uint32_t unused_02A4;
    WOWGUID m_guid;
    CSimpleTexture* m_namePlateGlow;
    CSimpleTexture* m_targetingFrameSkull;
    CSimpleTexture* m_raidTargetingIcon;
    CSimpleTexture* m_castBarBorder;
    CSimpleTexture* m_castBarShield;
    CSimpleTexture* m_targetingFrameFlash;
    CSimpleTexture* m_eliteNameplateIcon;
    CSimpleTexture* m_castBarIcon;
    CSimpleFontString* m_unitNameText;
    CSimpleFontString* m_levelText;
    CGSimpleHealthBar* m_healthBar;
    CSimpleStatusBar* m_castBar;
    C3Vector m_position;
    CImVector m_healthBarColor;
    int32_t m_damageFeedbackTime;
    uint8_t m_casting;
    uint8_t m_channeling;
    float m_castHoldTime;
    float m_castFadeTime;

    ~CGNamePlateFrame() override;
    void OnLayerUpdate(float elapsedSec) override;

    CGNamePlateFrame(CSimpleFrame* parent);
    void HideCastBar();
    void Initialize(CGUnit_C* unit);
    void OnGainFocus();
    void OnLoseFocus();
    void SetCastBarValues(float minValue, float maxValue, float value, int32_t spellId, bool channel, bool notInterruptible);
    void TriggerDamageFeedback();
    void UpdateColorDisplay(CGUnit_C* unit);
    void UpdateEliteIcon(CGUnit_C* unit);
    void UpdateLevelDisplay(CGUnit_C* unit);
    void UpdateNameDisplay(const CGUnit_C* unit);
    void UpdateRaidTargetDisplay(uint32_t raidTarget);
};

#endif
