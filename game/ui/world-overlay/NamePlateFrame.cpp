#include "game/ui/world-overlay/NamePlateFrame.h"
#include "engine/math/Color.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/Types.h"
#include <new>
#include <typeinfo>
#include "engine/ui/frames/CSimpleRender.h"
#include "engine/ui/widgets/CSimpleStatusBar.h"
#include "engine/ui/regions/CSimpleTexture.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/storm/storm.h"
#include "engine/math/C2Vector.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/CRect.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/SpellIconRec.h"
#include "game/data/records/SpellRec.h"
#include "game/entities/players/Player_C.h"
#include <cstdint>
#include "engine/math/CImVector.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitThreats.h"
#include "game/spells/SpellEnums.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/tooltips/Tooltip.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/unit-frames/HealthBar.h"
#include "game/ui/group/RaidInfo.h"
#include "engine/console/ConsoleVar.h"

static int32_t s_greenLevelRanges[20] = { 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8 };

static CImVector s_friendlyPlayerColor = CImVector(COLOR_BLUE_BGRA);

static CImVector s_friendlyColor = CImVector(COLOR_GREEN_BGRA);

static CImVector s_neutralColor = CImVector(COLOR_YELLOW_BGRA);

static CImVector s_hostileColor = CImVector(COLOR_RED_BGRA);

static CImVector s_levelTextColor = CImVector(COLOR_WHITE_BGRA);

static CImVector s_classColors[NUM_CLASSES + 1] = {
    CImVector(COLOR_BLACK_BGRA),
    CImVector(0x6D, 0x9B, 0xC6, 0xFF),
    CImVector(0xBA, 0x8C, 0xF4, 0xFF),
    CImVector(0x72, 0xD3, 0xAA, 0xFF),
    CImVector(0x68, 0xF4, 0xFF, 0xFF),
    CImVector(COLOR_WHITE_BGRA),
    CImVector(0x3A, 0x1E, 0xC4, 0xFF),
    CImVector(0xDD, 0x70, 0x00, 0xFF),
    CImVector(0xEF, 0xCC, 0x68, 0xFF),
    CImVector(0xC9, 0x82, 0x93, 0xFF),
    CImVector(COLOR_BLACK_BGRA),
    CImVector(0x0A, 0x7C, 0xFF, 0xFF),
};

static float s_namePlateHeight = 0.025f;

static float s_namePlateWidth = 0.1f;

CDataAllocator CGNamePlateFrame::s_namePlateHeap(sizeof(CGNamePlateFrame), 5);

void CGNamePlateFrame::operator delete(void* ptr) {
    if (ptr) {
        CGNamePlateFrame::s_namePlateHeap.PutData(ptr, nullptr, 0);
    }
}

CGNamePlateFrame* CGNamePlateFrame::GetNamePlateFocus() {
    return Units::s_namePlateFocus;
}

void CGNamePlateFrame::UpdateNameDisplay(Unit unit) {
    this->m_unitNameText->SetText(Units::GetUnitName(unit, nullptr, 1), 1);
}

void CGNamePlateFrame::TriggerDamageFeedback() {
    CImVector color;
    color.b = 0;
    color.g = 0;
    color.r = 0xFF;
    color.a = 0xFF;
    this->m_damageFeedbackTime = 5000;
    this->m_unitNameText->SetVertexColor(color);
}

static const CImVector* GetDifficultyColor(int32_t level, int32_t playerLevel) {
    static CImVector s_difficultyColors[5] = {
        CImVector(0x19, 0x19, 0xFF, 0xFF),
        CImVector(0x3F, 0x7F, 0xFF, 0xFF),
        CImVector(COLOR_YELLOW_BGRA),
        CImVector(0x3F, 0xB2, 0x3F, 0xFF),
        CImVector(COLOR_GRAY_127_BGRA),
    };

    int32_t diff = level - playerLevel;
    uint32_t bracket = playerLevel / 5;
    int32_t greenRange = bracket < 20 ? s_greenLevelRanges[bracket] : 8;

    if (diff >= 5) {
        return &s_difficultyColors[0];
    }

    if (diff >= 3) {
        return &s_difficultyColors[1];
    }

    if (diff >= -2) {
        return &s_difficultyColors[2];
    }

    if (-diff <= greenRange) {
        return &s_difficultyColors[3];
    }

    return &s_difficultyColors[4];
}

void CGNamePlateFrame::UpdateEliteIcon(Unit unit) {
    uint32_t classification = Units::GetCreatureClassification(unit);

    if (Units::IsBossMob(unit) || classification == CREATURE_CLASSIFICATION_RARE_ELITE || classification == CREATURE_CLASSIFICATION_ELITE) {
        this->m_eliteNameplateIcon->m_shown = 1;
        this->m_eliteNameplateIcon->ShowThis();
    } else {
        this->m_eliteNameplateIcon->m_shown = 0;
        this->m_eliteNameplateIcon->HideThis();
    }
}

void CGNamePlateFrame::UpdateRaidTargetDisplay(uint32_t raidTarget) {
    if (raidTarget < CGRaidInfo::NUM_RAID_ICONS) {
        float left = static_cast<int32_t>(raidTarget & 3) * 0.25f;
        float top = static_cast<int32_t>(raidTarget >> 2) * 0.25f;

        CRect texCoords;
        texCoords.minX = left;
        texCoords.maxX = left + 0.25f;
        texCoords.minY = top;
        texCoords.maxY = top + 0.25f;
        this->m_raidTargetingIcon->SetTexCoord(texCoords);
        this->m_raidTargetingIcon->m_shown = 1;
        this->m_raidTargetingIcon->ShowThis();
    } else {
        this->m_raidTargetingIcon->m_shown = 0;
        this->m_raidTargetingIcon->HideThis();
    }
}

void CGNamePlateFrame::HideCastBar() {
    if (!this->m_castBar->m_isShown) {
        return;
    }

    this->m_castBar->Hide();
    this->m_castBarBorder->m_shown = 0;
    this->m_castBarBorder->HideThis();
    this->m_castBarShield->m_shown = 0;
    this->m_castBarShield->HideThis();
    this->m_castBarIcon->m_shown = 0;
    this->m_castBarIcon->HideThis();
    this->m_castHoldTime = 0.0f;
    this->m_casting = 0;
    this->m_castFadeTime = 0.0f;
}

static int32_t GetAdjustedLevel(CGPlayer_C* player, Unit unit) {
    int32_t level = static_cast<int32_t>(unit.Fields().unitFieldLevel);

    if (level <= 0 || !player) {
        return level;
    }

    if (!player->PlayerData().inebriation && !player->PlayerData().playerFakeInebriation) {
        return level;
    }

    if (!Units::CanAttack(player, unit)) {
        return level;
    }

    level -= CMath::fuint_n(player->GetDrunknessTurnValue() * 5.0f);

    return level >= 1 ? level : 1;
}

void CGNamePlateFrame::OnGainFocus() {
    this->m_namePlateGlow->m_shown = 1;
    this->m_namePlateGlow->ShowThis();

    if (this->m_damageFeedbackTime <= 0) {
        CImVector color;
        color.Set(1.0f, 1.0f, 1.0f, 0.0f);
        this->m_unitNameText->SetVertexColor(color);
    }

    this->EnableDrawLayer(4);
}

void CGNamePlateFrame::OnLoseFocus() {
    this->m_namePlateGlow->m_shown = 0;
    this->m_namePlateGlow->HideThis();

    if (this->m_damageFeedbackTime <= 0) {
        CImVector color;
        color.Set(1.0f, 1.0f, 1.0f, 1.0f);
        this->m_unitNameText->SetVertexColor(color);
    }

    this->DisableDrawLayer(4);
}

void CGNamePlateFrame::OnLayerUpdate(float elapsedSec) {
    if (this->m_guid == CGGameUI::m_lockedTarget) {
        this->SetFrameLevel(20, 1);
    } else {
        this->SetFrameLevel(10, 1);
    }

    int32_t feedbackTime = this->m_damageFeedbackTime;

    if (feedbackTime >= 0) {
        this->m_damageFeedbackTime = feedbackTime - static_cast<int32_t>(elapsedSec * 1000.0f);

        if (this->m_damageFeedbackTime <= 0) {
            if (this->m_namePlateGlow->m_visible) {
                this->m_unitNameText->SetVertexColorRGBA(1.0f, 1.0f, 0.0f, 1.0f);
            } else {
                this->m_unitNameText->SetVertexColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
            }
        }
    }

    Unit unit = Unit::Find(this->m_guid);

    if (unit && (!CGGameUI::m_lockedTarget || CGGameUI::m_lockedTarget == unit->m_obj->m_guid)) {
        this->SetFrameAlpha(0xFF);
    } else {
        this->SetFrameAlpha(0x7F);
    }

    CSimpleFrame::OnLayerUpdate(elapsedSec);

    uint8_t threatStatus = 1;

    if (unit && CGGameUI::m_threatWarningEnabled) {
        WOWGUID player = ClntObjMgrGetActivePlayer();
        Units::CalculateThreat(unit, player, &threatStatus, nullptr, nullptr, nullptr);
    }

    if (threatStatus > 1) {
        this->m_targetingFrameFlash->SetVertexColor(*reinterpret_cast<const CImVector*>(CGTooltip::GetThreatStateColor(threatStatus)));
        this->m_targetingFrameFlash->m_shown = 1;
        this->m_targetingFrameFlash->ShowThis();
    } else {
        this->m_targetingFrameFlash->m_shown = 0;
        this->m_targetingFrameFlash->HideThis();
    }

    if (!g_showVKeyCastbarCVar->m_intValue) {
        this->HideCastBar();
        return;
    }

    CImVector color;

    if (this->m_castHoldTime > 0.0f) {
        this->m_castHoldTime -= elapsedSec;

        if (this->m_castHoldTime <= 0.0f) {
            this->m_castHoldTime = 0.0f;
        }

        return;
    }

    if (this->m_castFadeTime > 0.0f) {
        this->m_castFadeTime -= elapsedSec;

        if (this->m_castFadeTime <= 0.0f) {
            this->HideCastBar();
            return;
        }

        this->m_castBarBorder->SetVertexAlpha(static_cast<uint8_t>(this->m_castBarBorder->GetVertexAlpha() * this->m_castFadeTime));
        this->m_castBarShield->SetVertexAlpha(static_cast<uint8_t>(this->m_castBarBorder->GetVertexAlpha() * this->m_castFadeTime));
        this->m_castBarIcon->SetVertexAlpha(static_cast<uint8_t>(this->m_castBarIcon->GetVertexAlpha() * this->m_castFadeTime));
        this->m_castBar->GetStatusBarColor(color);
        color.a = static_cast<uint8_t>(color.a * this->m_castFadeTime);
        this->m_castBar->SetStatusBarColor(color);
        return;
    }

    if (!this->m_casting) {
        this->HideCastBar();
        return;
    }

    CSimpleStatusBar* castBar = this->m_castBar;
    float value = castBar->GetValue();

    if (this->m_channeling) {
        value -= elapsedSec;

        if (value < castBar->GetMinValue()) {
            value = castBar->GetMinValue();
            this->m_castHoldTime = 0.0f;
            this->m_castFadeTime = 1.0f;
            color.Set(1.0f, 0.0f, 1.0f, 0.0f);
            castBar->SetStatusBarColor(color);
            this->m_casting = 0;
        }
    } else {
        value += elapsedSec;

        if (value > castBar->GetMaxValue()) {
            value = castBar->GetMaxValue();
            this->m_castHoldTime = 0.0f;
            this->m_castFadeTime = 1.0f;
            color.Set(1.0f, 0.0f, 1.0f, 0.0f);
            castBar->SetStatusBarColor(color);
            this->m_casting = 0;
        }
    }

    this->m_castBar->SetValue(value);
}

void CGNamePlateFrame::UpdateColorDisplay(Unit unit) {
    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (g_ShowClassColorInNameplateCVar->m_intValue && (unit->m_obj->m_type & TYPE_PLAYER) && Units::IsHatedTowards(unit, player)) {
        this->m_healthBarColor = s_classColors[unit.Fields().classId];
    } else if (Units::IsHatedTowards(unit, player)) {
        this->m_healthBarColor = s_hostileColor;
    } else if (unit->m_obj->m_type & TYPE_PLAYER) {
        this->m_healthBarColor = s_friendlyPlayerColor;
    } else if (player && Units::IsFriendly(unit, player)) {
        this->m_healthBarColor = s_friendlyColor;
    } else {
        this->m_healthBarColor = s_neutralColor;
    }

    this->m_healthBar->SetStatusBarColor(this->m_healthBarColor);
}

void CGNamePlateFrame::UpdateLevelDisplay(Unit unit) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return;
    }

    int32_t level = GetAdjustedLevel(player, unit);

    if (Units::IsBossMob(unit) || ((Units::UnitReaction(unit, player) > UNIT_REACTION_HOSTILE || !CGPlayer_C::UnitIsTrivial(unit)) && Units::IsHatedTowards(unit, player) && static_cast<int32_t>(player->Fields().unitFieldLevel) <= level - 10)) {
        this->m_levelText->m_shown = 0;
        this->m_levelText->HideThis();
        this->m_targetingFrameSkull->m_shown = 1;
        this->m_targetingFrameSkull->ShowThis();
    } else {
        this->m_levelText->m_shown = 1;
        this->m_levelText->ShowThis();
        this->m_targetingFrameSkull->m_shown = 0;
        this->m_targetingFrameSkull->HideThis();
    }

    if (!this->m_levelText->m_shown) {
        return;
    }

    this->m_levelText->SetVertexColor(*GetDifficultyColor(level, player->Fields().unitFieldLevel));

    char text[32];
    SStrPrintf(text, sizeof(text), "%d", level);
    this->m_levelText->SetText(text, 1);
}

void CGNamePlateFrame::SetCastBarValues(float minValue, float maxValue, float value, int32_t spellId, bool channel, bool notInterruptible) {
    if (maxValue < value) {
        return;
    }

    this->m_castBar->SetMinMaxValues(minValue, maxValue);
    this->m_castBar->SetValue(value);
    this->m_channeling = channel;

    SpellRec spellRec;

    if (!spellId || !g_spellDB.GetRecord(spellId, &spellRec) || (spellRec.m_attributes & SPELL_ATTR0::SPELL_ATTR0_IS_TRADESKILL)) {
        this->HideCastBar();
        return;
    }

    CImVector color;

    if (channel ? minValue != value : maxValue != value) {
        color.Set(1.0f, 1.0f, 0.7f, 0.0f);
        this->m_castBar->SetStatusBarColor(color);
        this->m_castHoldTime = 0.0f;
        this->m_casting = 1;
        this->m_castFadeTime = 0.0f;
    } else {
        this->m_castHoldTime = 0.0f;
        this->m_castFadeTime = 1.0f;
        color.Set(1.0f, 1.0f, 0.0f, 0.0f);
        this->m_castBar->SetStatusBarColor(color);
        this->m_casting = 0;
    }

    color.Set(1.0f, 1.0f, 1.0f, 1.0f);
    this->m_castBarIcon->SetVertexColor(color);

    float iconOffsetY;

    if (notInterruptible) {
        this->m_castBarBorder->m_shown = 0;
        this->m_castBarBorder->HideThis();
        this->m_castBarShield->m_shown = 1;
        this->m_castBarShield->ShowThis();
        this->m_castBarShield->SetVertexColor(color);
        this->m_castBar->SetPoint(FRAMEPOINT_BOTTOMRIGHT, this->m_castBarBorder, FRAMEPOINT_BOTTOMRIGHT, -0.003125f, -0.003125f, 1);
        iconOffsetY = 0.0f;
    } else {
        this->m_castBarBorder->m_shown = 1;
        this->m_castBarBorder->ShowThis();
        this->m_castBarBorder->SetVertexColor(color);
        this->m_castBarShield->m_shown = 0;
        this->m_castBarShield->HideThis();
        this->m_castBar->SetPoint(FRAMEPOINT_BOTTOMRIGHT, this->m_castBarBorder, FRAMEPOINT_BOTTOMRIGHT, -0.003125f, 0.003125f, 1);
        iconOffsetY = 0.0071f;
    }

    this->m_castBarIcon->SetPoint(FRAMEPOINT_CENTER, this->m_castBarBorder, FRAMEPOINT_BOTTOMLEFT, 0.0092f, iconOffsetY, 1);
    this->m_castBar->Show();
    this->m_castBarIcon->m_shown = 1;
    this->m_castBarIcon->ShowThis();

    SpellIconRec* iconRec = g_spellIconDB.GetRecord(spellRec.m_spellIconID);

    if (iconRec) {
        this->m_castBarIcon->SetTexture(iconRec->m_textureFilename, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
    }
}

void CGNamePlateFrame::Initialize(Unit unit) {
    this->m_guid = unit->m_obj->m_guid;
    this->m_unitNameText->SetVertexColor(CImVector(COLOR_WHITE_BGRA));
    this->SetWidth(s_namePlateWidth);
    this->SetHeight(s_namePlateHeight);

    float barOffsetX = s_namePlateWidth * 0.031f;
    float barOffsetY = s_namePlateHeight * 0.125f;
    this->m_healthBar->SetPoint(FRAMEPOINT_BOTTOMLEFT, this, FRAMEPOINT_BOTTOMLEFT, barOffsetX, barOffsetY, 1);
    this->m_healthBar->SetWidth(s_namePlateWidth * 0.804f);
    this->m_healthBar->SetHeight(s_namePlateHeight * 0.281f);
    this->m_healthBar->SetUnit(unit);

    this->m_castBarBorder->SetWidth(this->GetWidth());
    this->m_castBarBorder->SetHeight(this->GetHeight());
    this->m_castBarBorder->SetPoint(FRAMEPOINT_CENTER, this, FRAMEPOINT_CENTER, 0.0f, -(this->m_castBarBorder->GetHeight() * 0.5f), 1);

    this->m_castBarShield->SetWidth(this->GetWidth());
    this->m_castBarShield->SetHeight(this->GetHeight());
    this->m_castBarShield->SetPoint(FRAMEPOINT_CENTER, this->m_castBarBorder, FRAMEPOINT_CENTER, 0.0f, -(this->m_castBarShield->GetHeight() * 0.5f), 1);

    this->m_castBar->SetPoint(FRAMEPOINT_BOTTOMRIGHT, this->m_castBarBorder, FRAMEPOINT_BOTTOMRIGHT, -barOffsetX, barOffsetY, 1);
    this->m_castBar->SetWidth(s_namePlateWidth * 0.804f);
    this->m_castBar->SetHeight(s_namePlateHeight * 0.281f);
    this->m_castBar->SetMinMaxValues(0.0f, 0.0f);
    this->m_castBar->SetValue(0.0f);

    CImVector castColor;
    castColor.Set(1.0f, 0.7f, 0.0f, 1.0f);
    this->m_castBar->SetStatusBarColor(castColor);

    float levelOffsetX = s_namePlateWidth * -0.092f;
    float levelOffsetY = s_namePlateHeight * 0.284f;
    this->m_levelText->SetPoint(FRAMEPOINT_CENTER, this, FRAMEPOINT_BOTTOMRIGHT, levelOffsetX, levelOffsetY, 1);
    this->m_castBarIcon->SetPoint(FRAMEPOINT_CENTER, this->m_castBarBorder, FRAMEPOINT_BOTTOMLEFT, -levelOffsetX, levelOffsetY, 1);
    this->m_namePlateGlow->SetAllPoints(this, 1);

    this->m_damageFeedbackTime = 0;
    this->m_unitNameText->SetText(Units::GetUnitName(unit, nullptr, 1), 1);
    this->UpdateColorDisplay(unit);
    this->UpdateLevelDisplay(unit);
    this->UpdateEliteIcon(unit);
    this->UpdateRaidTargetDisplay(GetRaidTargetIndexFromGuid(unit->m_obj->m_guid));
}

CGNamePlateFrame::CGNamePlateFrame(CSimpleFrame* parent) : CSimpleFrame(parent), m_damageFeedbackTime(0) {
    this->SetProtected();
    this->SetFrameFlag(CSimpleFrame::FrameFlags::FRAME_HIDE_SCRIPT_DEPTH, 1);
    this->m_guid.m_guid = 0;
    this->m_namePlateGlow = nullptr;
    this->m_targetingFrameSkull = nullptr;
    this->m_raidTargetingIcon = nullptr;
    this->m_castBarBorder = nullptr;
    this->m_castBarShield = nullptr;
    this->m_castBarIcon = nullptr;
    this->m_unitNameText = nullptr;
    this->m_levelText = nullptr;
    this->m_healthBar = nullptr;
    this->m_castBar = nullptr;
    this->m_position.x = 0.0f;
    this->m_position.y = 0.0f;
    this->m_position.z = 0.0f;
    this->m_healthBarColor.Set(0.0f, 0.0f, 0.0f, 0.0f);
    this->m_castHoldTime = 0.0f;
    this->m_castFadeTime = 0.0f;

    CRect texCoords = { 0.0f, 0.0f, 0.0f, 0.0f };
    this->m_damageFeedbackTime = 0;
    this->m_casting = 0;
    this->m_channeling = 0;

    void* flashData = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    this->m_targetingFrameFlash = flashData ? new (flashData) CSimpleTexture(this, 0, 1) : nullptr;
    this->m_targetingFrameFlash->SetBlendMode(GxBlend_Alpha);
    this->m_targetingFrameFlash->SetTexture("Interface\\TargetingFrame\\UI-TargetingFrame-Flash", 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
    this->m_targetingFrameFlash->SetWidth(0.11f);
    this->m_targetingFrameFlash->SetHeight(0.029f);
    this->m_targetingFrameFlash->SetPoint(FRAMEPOINT_TOP, this, FRAMEPOINT_TOP, -0.001f, -0.0065f, 1);
    texCoords.minX = 0.0f;
    texCoords.minY = 0.53f;
    texCoords.maxX = 0.555f;
    texCoords.maxY = 0.6f;
    this->m_targetingFrameFlash->SetTexCoord(texCoords);

    void* borderData = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    CSimpleTexture* healthBorder = borderData ? new (borderData) CSimpleTexture(this, 2, 1) : nullptr;
    healthBorder->SetAllPoints(this, 1);
    healthBorder->SetTexture("Interface\\Tooltips\\Nameplate-Border", 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
    healthBorder->SetBlendMode(GxBlend_Alpha);

    void* healthData = CGSimpleHealthBar::Alloc(sizeof(CGSimpleHealthBar));
    this->m_healthBar = healthData ? new (healthData) CGSimpleHealthBar(this) : nullptr;
    this->m_healthBar->SetBarTexture("Interface\\TargetingFrame\\UI-TargetingFrame-BarFill", 2);
    this->m_healthBar->SetFrameFlag(CSimpleFrame::FrameFlags::FRAME_HIDE_SCRIPT_DEPTH, 1);
    this->m_healthBar->SetFrameLevel(this->m_level - 1, 1);

    void* castBorderData = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    this->m_castBarBorder = castBorderData ? new (castBorderData) CSimpleTexture(this, 2, 1) : nullptr;
    this->m_castBarBorder->SetTexture("Interface\\Tooltips\\Nameplate-Border", 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
    texCoords.minX = 1.0f;
    texCoords.minY = 0.0f;
    texCoords.maxX = 0.0f;
    texCoords.maxY = 1.0f;
    this->m_castBarBorder->SetTexCoord(texCoords);
    this->m_castBarBorder->SetBlendMode(GxBlend_Alpha);

    void* shieldData = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    this->m_castBarShield = shieldData ? new (shieldData) CSimpleTexture(this, 2, 1) : nullptr;
    this->m_castBarShield->SetTexture("Interface\\Tooltips\\Nameplate-CastBar-Shield", 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
    this->m_castBarShield->SetBlendMode(GxBlend_Alpha);

    void* castBarData = CSimpleStatusBar::Alloc(sizeof(CSimpleStatusBar));
    this->m_castBar = castBarData ? new (castBarData) CSimpleStatusBar(this) : nullptr;
    this->m_castBar->SetBarTexture("Interface\\TargetingFrame\\UI-TargetingFrame-BarFill", 2);
    this->m_castBar->SetFrameFlag(CSimpleFrame::FrameFlags::FRAME_HIDE_SCRIPT_DEPTH, 1);
    this->m_castBar->SetFrameLevel(this->m_level - 1, 1);

    void* iconData = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    this->m_castBarIcon = iconData ? new (iconData) CSimpleTexture(this, 3, 1) : nullptr;
    this->m_castBarIcon->SetWidth(0.01f);
    this->m_castBarIcon->SetHeight(0.01f);

    void* glowData = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    this->m_namePlateGlow = glowData ? new (glowData) CSimpleTexture(this, 4, 1) : nullptr;
    this->m_namePlateGlow->SetBlendMode(GxBlend_Add);
    this->m_namePlateGlow->SetTexture("Interface\\Tooltips\\Nameplate-Glow", 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
    this->m_namePlateGlow->SetAllPoints(this, 1);
    this->m_namePlateGlow->m_shown = 0;
    this->m_namePlateGlow->HideThis();

    void* nameData = CSimpleFontString::Allocate(sizeof(CSimpleFontString));
    this->m_unitNameText = nameData ? new (nameData) CSimpleFontString(this, 2, true) : nullptr;
    this->m_unitNameText->SetFont(FrameScript_GetText("NAMEPLATE_FONT", -1, GENDER_NOT_APPLICABLE), 0.01f, 0, false);
    this->m_unitNameText->AddShadow(CImVector(COLOR_BLACK_BGRA), C2Vector(0.001f, -0.001f));
    this->m_unitNameText->SetFrame(this, 3, 1);
    this->m_unitNameText->SetPoint(FRAMEPOINT_BOTTOM, this, FRAMEPOINT_CENTER, 0.0f, 0.0f, 1);

    void* levelData = CSimpleFontString::Allocate(sizeof(CSimpleFontString));
    this->m_levelText = levelData ? new (levelData) CSimpleFontString(this, 2, true) : nullptr;
    this->m_levelText->SetFont(FrameScript_GetText("NAMEPLATE_FONT", -1, GENDER_NOT_APPLICABLE), 0.009f, 0, false);
    this->m_levelText->SetVertexColor(s_levelTextColor);
    this->m_levelText->AddShadow(CImVector(COLOR_BLACK_BGRA), C2Vector(0.001f, -0.001f));
    this->m_levelText->SetFrame(this, 3, 1);

    void* skullData = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    this->m_targetingFrameSkull = skullData ? new (skullData) CSimpleTexture(this, 3, 1) : nullptr;
    this->m_targetingFrameSkull->SetBlendMode(GxBlend_Alpha);
    this->m_targetingFrameSkull->SetTexture("Interface\\TargetingFrame\\UI-TargetingFrame-Skull", 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
    this->m_targetingFrameSkull->SetWidth(0.01f);
    this->m_targetingFrameSkull->SetHeight(0.01f);
    this->m_targetingFrameSkull->SetPoint(FRAMEPOINT_CENTER, this->m_levelText, FRAMEPOINT_CENTER, 0.0f, 0.0f, 1);

    void* raidData = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    this->m_raidTargetingIcon = raidData ? new (raidData) CSimpleTexture(this, 2, 1) : nullptr;
    this->m_raidTargetingIcon->SetBlendMode(GxBlend_Alpha);
    this->m_raidTargetingIcon->SetTexture("Interface\\TargetingFrame\\UI-RaidTargetingIcons", 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
    this->m_raidTargetingIcon->SetWidth(0.02f);
    this->m_raidTargetingIcon->SetHeight(0.02f);
    this->m_raidTargetingIcon->SetPoint(FRAMEPOINT_RIGHT, healthBorder, FRAMEPOINT_LEFT, 0.0f, 0.0f, 1);

    void* eliteData = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    this->m_eliteNameplateIcon = eliteData ? new (eliteData) CSimpleTexture(this, 1, 1) : nullptr;
    this->m_eliteNameplateIcon->SetTexture("Interface\\Tooltips\\EliteNameplateIcon", 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
    this->m_eliteNameplateIcon->SetWidth(0.0294f);
    this->m_eliteNameplateIcon->SetHeight(0.0215f);
    this->m_eliteNameplateIcon->SetPoint(FRAMEPOINT_CENTER, this->m_levelText, FRAMEPOINT_CENTER, 0.003f, -0.001f, 1);
    texCoords.minX = 0.0f;
    texCoords.minY = 0.0f;
    texCoords.maxX = 0.578125f;
    texCoords.maxY = 0.84375f;
    this->m_eliteNameplateIcon->SetTexCoord(texCoords);

    this->DisableEvent(SIMPLE_EVENT_MOUSE);
}

CGNamePlateFrame::~CGNamePlateFrame() = default;
