#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "game/entities/corpses/Corpse.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/movement/Passenger.h"
#include "game/ui/login/Types.h"

class CCharacterComponent;
struct CClientObjCreate;
struct CreatureDisplayRow;
struct CreatureModelRow;
class CM2Model;

class CGCorpse_C : public CGObject_C, public CGCorpse {
    public:
    static void Initialize();
    CPassenger m_passenger;

    ~CGCorpse_C() override;
    BOOL ShouldFadeout() override;
    float GetTrueScale() const override;
    BOOL CanHighlight() const override;
    C3Vector GetPosition() const override;
    C3Vector GetRawPosition() const override;
    float GetFacing() const override;
    uint64_t GetTransportGUID() const override;
    void ModelLoaded(CM2Model* model) override;
    void Disable() override;
    void Reenable() override;
    void PostReenable() override;
    int32_t GetModelFileName(const char** name) const override;
    void RenderTargetSelection() const override;
    int32_t Animate(float elapsed) override;
    void ShouldRender(uint32_t flags, int32_t& render, int32_t& hidden) override;
    void OnRightClick() override;

    CGCorpse_C(uint32_t time, const CClientObjCreate& create);
    void ApplyGuildColor(int32_t request);
    BOOL CanBeLooted() const;
    void SetStorage(uint32_t* storage, uint32_t* saved);
    float GetDisplayScale() const;
    uint32_t GetFactionTemplate() const;
    const char* GetPortraitTexture() const;
    void PostInit(uint32_t time, const CClientObjCreate& create, bool reenable);
    C3Vector GetGroundNormal();

    private:
    // Local normal-cache/pose word;replicated CORPSE_FIELD_FLAGS is separate.
    enum RUNTIME_FLAGS : uint32_t {
        NONE = 0,
        GROUND_NORMAL_CACHED = 0x1,
        DROWNED_POSE = 0x2,
    };

    CCharacterComponent* m_component;
    C3Vector m_groundNormal;
    uint32_t m_corpseFlags;
    float m_selectionRadius;
    CM2Model* m_lootEffect;
    uint8_t unknown_028C [4];

    bool IsClaimed() const {
        return (this->m_corpse->m_corpseFieldFlags & CORPSE_FIELD_FLAGS::CORPSE_FIELD_FLAG_BONES) != 0;
    }

    void ShowLootEffect();
    /// Gives the model of the player its look, what the player wore and its pose.
    void Dress();
    /// Makes the model again: the choices of the player ask for another body.
    static void Remake(CCharacterComponent& component);
    /// The model of the player, or null.
    const CreatureModelRow* GetModelRow(const CreatureDisplayRow& display) const;
    /// What the player chose. A corpse does not say its class.
    CharacterPreferences GetPreferences() const;
    void OnFlagChanged(uint32_t oldFlags);
    void OnDynamicFlagChanged(uint32_t oldFlags);
    // Private static callback declarations (inferred).
    static int32_t CorpseDynamicFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
    static int32_t CorpseFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);
};
