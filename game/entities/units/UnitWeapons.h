#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitState.h"

class CM2Model;
class ItemDisplayInfoRec;

/** What a unit holds: its weapons drawn and put away, their models, their trails, its ammunition. */
namespace Units {
    // UpdateAmmoModel request marker: infer AMMO/THROWN from the ranged item.
    constexpr uint32_t AUTO_AMMO_INVENTORY_TYPE = 30;
    void ApplyComponentItemsFromEffects(Unit unit);
    void AddHandItem(Unit unit, int32_t hand);
    void ClearWeaponTrail(Unit unit, int32_t hand);
    void SetWeaponTrail(Unit unit, CM2Model* model, uint32_t hand);
    BOOL IsTwoHanded(const CGUnitVirtualItem* item);
    WEAPONMODE ResolveSheathState(WEAPONMODE weaponMode, const CGUnitVirtualItem* mainHand, const CGUnitVirtualItem* offHand);

    inline uint32_t GetVirtualItemDisplayID(Unit unit, VIRTUAL_MONSTER_SLOT slot) {
        return unit.Behaviour().m_getVirtualItemDisplayID(*unit, slot);
    }

    inline const CGUnitVirtualItem* GetVirtualItem(Unit unit, VIRTUAL_MONSTER_SLOT slot, bool ignoreDisarm) {
        return unit.Behaviour().m_getVirtualItem(*unit, slot, ignoreDisarm);
    }

    inline int32_t GetVirtualItemDisplayRec(Unit unit, VIRTUAL_MONSTER_SLOT slot, ItemDisplayInfoRec& rec) {
        return unit.Behaviour().m_getVirtualItemDisplayRec(*unit, slot, rec);
    }
    uint32_t GetCombatReadyAnim(Unit unit);
    BOOL IsDisarmed(Unit unit, int32_t hand);
    BOOL CanEquipItemsInThisForm(Unit unit);
    void UpdateAmmoModel(Unit unit, uint32_t displayId, uint32_t invType);
    void RefreshComponentItem(Unit unit, int32_t itemSlot);
    void SetSheatheState(Unit unit, WEAPONMODE weaponMode, BOOL instant, BOOL noSend);
    void UpdateWeaponTrails(Unit unit, const uint32_t* color, uint32_t duration);
    void UpdateHandItemAnimEffects(Unit unit, bool force);
    void ShowHandItemSpellEffects(Unit unit, BOOL show, BOOL force);
    void SetHandItemSpellEffectsVisible(Unit unit, BOOL visible);
    bool IsPlayingWeaponAnim(Unit unit);
    void SetSheatheStateInstant(Unit unit);
    void SetSheatheStateAnimate(Unit unit);
    int32_t SheatheHandItem(Unit unit, uint32_t hand, int32_t sheathe);
    BOOL ShowRangedWeapon(Unit unit, bool sheathed, bool* rightHand);
    int32_t UnsheatheRightWeapon(Unit unit);
    int32_t UnsheatheLeftWeapon(Unit unit);
    void ExchangeSheathedWeapon(Unit unit, const C3Vector* position, uint32_t hand, uint32_t flag);
    void BowModelLoaded(CM2Model* model, void* arg);
    CM2Model* CreateItemModel(Unit unit, uint32_t displayId, uint32_t inventoryType, float* scale);
    CM2Model* CreateItemModel(Unit unit, uint32_t hand, float* scale);
    void ClearWeaponTrailHandles(Unit unit);
    extern INVENTORY_SLOTS s_virtualItemInvSlots[2];
}
