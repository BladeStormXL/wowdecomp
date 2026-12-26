#include "game/entities/game-objects/GameObjectTypes.h"
#include "engine/base/CDataStore.h"
#include "engine/math/C4Quaternion.h"
#include "engine/models/M2Model.h"
#include "engine/storm/storm.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/GameObjectStats.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/GameObjectDisplayInfoRec.h"
#include "game/data/records/MapRec.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/items/Items.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/players/Player_C.h"
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "game/data/cache/CreatureStats.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/network/Types.h"
#include "game/sound/SoundInterface2.h"
#include "game/network/client-services/ClientServices.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/input/Cursor.h"
#include "game/ui/input/Types.h"
#include "game/ui/inventory/ItemTextFrame.h"
#include "game/ui/tooltips/Tooltip.h"
#include "game/world/World.h"
#include <algorithm>

// ---- What every type does, where it says nothing else

void AnyType::Nothing(GameObject object) {
}

bool AnyType::CanBeSolid(GameObject object) {
    return true;
}

bool AnyType::ShouldFadeIn(GameObject object) {
    return true;
}

bool AnyType::CanHighlight(GameObject object) {
    return object.Type().m_canUse(object);
}

bool AnyType::IsHighlightSuppressed(GameObject object) {
    return false;
}

void AnyType::OnUpdateFlags(GameObject object, uint32_t changed) {
}

void AnyType::UpdateState(GameObject object, int32_t oldState, int32_t newState) {
}

int32_t AnyType::Animate(GameObject object, float elapsed) {
    return 1;
}

float AnyType::GetBaseAlpha(GameObject object) {
    return 1.0f;
}

void AnyType::HandleAnimEvent(GameObject object, uint32_t eventId, uint32_t data, const C3Vector& position) {
}

bool AnyType::HandleAnimInterrupted(GameObject object) {
    return true;
}

void AnyType::PlayAnim(GameObject object, uint32_t anim) {
}

C3Vector AnyType::GetPosition(GameObject object) {
    const CPassenger& place = object.State().m_place;
    return place.GetPosition(place.m_position);
}

C3Vector AnyType::GetRawPosition(GameObject object) {
    return object.State().m_place.m_position;
}

C3Vector AnyType::GetNamePosition(GameObject object) {
    C3Vector position = object.Object()->GetPosition();
    position.z = object.Object()->m_height * object.Object()->m_scale * 1.25f + position.z;
    return position;
}

float AnyType::GetSpeed(GameObject object) {
    return -1.0f;
}

void AnyType::AddPassenger(GameObject object, CPassenger* passenger, int32_t reason) {
}

bool AnyType::IsPointInside(GameObject object, const C3Vector& point) {
    return false;
}

void AnyType::PostInit(GameObject object, bool reenable) {
}

void AnyType::UpdateMovement(GameObject object, uint32_t time, uint32_t elapsed) {
}

void AnyType::UpdateDisplay(GameObject object, uint32_t now) {
}

void AnyType::AddToolTipInfo(GameObject object, CGTooltip* tooltip) {
}

uint32_t AnyType::GetSequenceTime(GameObject object, uint32_t time) {
    return time;
}

bool AnyType::CanUse(GameObject object) {
    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return false;
    }

    if (object.Fields().m_typeID == TYPE_TRAP) {
        if (!GameObjects::GetLockRec(object) || GameObjects::GetReaction(object, player) > UNIT_REACTION_HOSTILE) {
            return false;
        }

        WOWGUID creatorGuid = object.Fields().m_createdBy;

        if (creatorGuid.IsPlayer()) {
            Unit creator = Unit::From(ClntObjMgrObjectPtr(creatorGuid, TYPE_PLAYER, __FILE__, __LINE__));

            if (!creator) {
                return false;
            }

            bool ffa = (creator.Fields().pvpFlags & UNIT_PVP_FLAG_FFA) && (!CGPartyInfo::InParty() || (!CGPartyInfo::IsMember(creator->m_obj->m_guid) && !IsGuidInMyRaid(creator->m_obj->m_guid)));

            if (!(creator.Fields().pvpFlags & UNIT_PVP_FLAG_PVP) && !Units::IsDuelingWith(creator, player) && !ffa) {
                return false;
            }
        }
    } else if (GameObjects::GetReaction(object, player) <= UNIT_REACTION_HOSTILE) {
        return false;
    }

    uint16_t dynamicFlags = object.Fields().m_dynamicFlags;

    if (dynamicFlags & CGGameObjectData::DYNFLAG_INTERACTION_DISABLED) {
        return false;
    }

    uint32_t flags = object.Fields().m_flags;

    if ((flags & CGGameObjectData::FLAG_INTERACTION_BLOCK_MASK) || (object.Object()->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLE_PENDING) || ((flags & CGGameObjectData::FLAG_UNKNOWN_2) && !(dynamicFlags & CGGameObjectData::DYNFLAG_UNKNOWN_0))) {
        return false;
    }

    if (GameObjects::IsCreatorOnlyUse(object) && player->m_obj->m_guid != object.Fields().m_createdBy) {
        return false;
    }

    return true;
}

int32_t AnyType::GetCursor(GameObject object) {
    bool canUse = object.Type().m_canUseNow(object, nullptr, nullptr, nullptr);
    LockRec* lock = GameObjects::GetLockRec(object);

    if (lock) {
        LockTypeRec* lockType = g_lockTypeDB.GetRecord(lock->m_Index[0]);

        if (lockType && lockType->m_cursorName && *lockType->m_cursorName) {
            char cursor[32];

            if (lockType->m_ID == 1 || canUse) {
                SStrCopy(cursor, lockType->m_cursorName, sizeof(cursor));
            } else {
                SStrPrintf(cursor, sizeof(cursor), "Unable%s", lockType->m_cursorName);
            }

            return CursorGetModeFromName(cursor);
        }
    }

    return canUse ? INTERACT_CURSOR : INTERACT_ERROR_CURSOR;
}

bool AnyType::CheckRange(GameObject object) {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return false;
    }

    float range = object.Type().m_interactDistance;
    int32_t spellId = 0;

    if (GameObjects::IsLocked(object, &spellId, nullptr, nullptr, nullptr, nullptr) || !spellId) {
        if (object.State().m_displayState == GAMEOBJECT_DISPLAY_STATE_DESTROYED) {
            return false;
        }
    } else {
        float minRange;
        Spell_C::GetSpellRange(player, spellId, &minRange, &range, nullptr);
    }

    if (object.Fields().m_typeID == TYPE_SPELL_FOCUS) {
        C3Vector position = object.Object()->GetPosition();
        return range * range >= Units::GetDistanceToPos(player, position);
    }

    CM2Model* model = object.Object()->m_worldModel;
    CAaBox box;

    if (!object.Fields().m_typeID) {
        M2BoneSequenceInfo info;
        model->GetBoneSequenceInfo(M2_KEY_BONE_NONE, info);
        M2SequenceInfo sequence;
        sequence.Clear();
        model->GetSequenceInfo(info.m_sequenceId, info.m_variationIndex, sequence);
        box = sequence.m_bounds;
    } else {
        GameObjectDisplayInfoRec* displayInfo = object.State().m_stats ? g_gameObjectDisplayInfoDB.GetRecord(object.State().m_stats->m_displayID) : nullptr;

        if (displayInfo) {
            box.b = C3Vector(displayInfo->m_geoBoxMin[0], displayInfo->m_geoBoxMin[1], displayInfo->m_geoBoxMin[2]);
            box.t = C3Vector(displayInfo->m_geoBoxMax[0], displayInfo->m_geoBoxMax[1], displayInfo->m_geoBoxMax[2]);
        } else if (model->IsLoaded(0, 0)) {
            box = model->GetBoundingBox();
        } else {
            return false;
        }
    }

    float scale = object.Object()->m_obj->m_scale;
    box *= scale;
    box.b.x = box.b.x - range;
    box.b.y = box.b.y - range;
    box.b.z = box.b.z - range;
    box.t.x = box.t.x + range;
    box.t.y = box.t.y + range;
    box.t.z = range + box.t.z;

    C44Matrix matrix = object.Object()->GetMatrix();
    matrix.Scale(1.0f / scale);
    C44Matrix inverse = matrix.AffineInverse();
    C3Vector local = player->GetPosition() * inverse;
    return box.ContainsPointExclusive(local);
}

bool AnyType::CanUseNow(GameObject object, GAME_ERROR_TYPE* error, float* distance, const char** errorText) {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player || Units::IsDeadOrGhost(player)) {
        if (error) {
            *error = static_cast<GAME_ERROR_TYPE>(ERR_PLAYER_DEAD);
        }

        return false;
    }

    if (!CGGameUI::m_hasControl) {
        if (error) {
            *error = static_cast<GAME_ERROR_TYPE>(ERR_CLIENT_LOCKED_OUT);
        }

        return false;
    }

    if (player->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) {
        if (error) {
            int32_t mechanic;
            Spell_C_CancelsStun(player, nullptr, &mechanic);

            if (mechanic && errorText) {
                *errorText = g_spellMechanicDB.GetRecord(mechanic)->m_stateName;
                *error = static_cast<GAME_ERROR_TYPE>(ERR_USE_PREVENTED_BY_MECHANIC_S);
            } else {
                *error = static_cast<GAME_ERROR_TYPE>(ERR_GENERIC_STUNNED);
            }
        }

        return false;
    }

    if (!GameObjects::GetLockRec(object)) {
        if (Units::IsMounted(player) && !GameObjects::IsUsableMounted(object) && !Units::CanAutoDismount(player)) {
            if (error) {
                *error = static_cast<GAME_ERROR_TYPE>(ERR_NOT_WHILE_MOUNTED);
            }

            return false;
        }

        if (Units::IsShapeShifted(player)) {
            SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(player));

            if ((!form || !(form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_CAN_INTERACT)) && !Units::CanAutoUnshift(player)) {
                if (error) {
                    *error = static_cast<GAME_ERROR_TYPE>(ERR_NOT_WHILE_SHAPESHIFTED);
                }

                return false;
            }
        }
    }

    if ((player->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT) && !GameObjects::IsUsableInCombat(object)) {
        if (error) {
            *error = static_cast<GAME_ERROR_TYPE>(ERR_NOT_IN_COMBAT);
        }

        return false;
    }

    if ((player->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IMMUNE) && !GameObjects::IsUsableWhileImmune(object)) {
        if (error) {
            *error = static_cast<GAME_ERROR_TYPE>(ERR_USE_CANT_IMMUNE);
        }

        return false;
    }

    if ((object.Fields().m_flags & CGGameObjectData::FLAG_LOCKED) && GameObjects::IsLocked(object, nullptr, nullptr, nullptr, nullptr, nullptr)) {
        if (error) {
            *error = static_cast<GAME_ERROR_TYPE>(object.Type().m_useError);
        }

        return false;
    }

    if (distance) {
        *distance = object.Type().m_interactDistance;
    }

    bool result = object.Type().m_checkRange(object);

    if (!result && error) {
        *error = static_cast<GAME_ERROR_TYPE>(ERR_USE_TOO_FAR);
    }

    return result;
}

bool AnyType::Use(GameObject object) {
    STORM_ASSERT(object.Type().m_canUseNow(object, nullptr, nullptr, nullptr));

    int32_t spellId = 0;
    Item key;
    uint32_t entry;

    if (GameObjects::IsLocked(object, &spellId, nullptr, nullptr, &key, &entry)) {
        LockRec* lock = GameObjects::GetLockRec(object);
        STORM_ASSERT(lock);

        if (!GameObjects::IsValidOpenAction(object, lock->m_Action[0])) {
            if (object.Fields().m_typeID == TYPE_CHEST && !object.State().m_displayState) {
                CGGameUI::DisplayError(ERR_CHEST_IN_USE);
            }

            return false;
        }

        if (lock->m_type[0] != LOCK_KEY_ITEM) {
            if (lock->m_type[0] == LOCK_KEY_SKILL) {
                LockTypeRec* lockType = g_lockTypeDB.GetRecord(lock->m_Index[0]);
                int32_t required = lock->m_Skill[0] ? lock->m_Skill[0] : 5 * object.Fields().m_level;

                if (spellId) {
                    CGGameUI::DisplayError(ERR_USE_LOCKED_WITH_SPELL_KNOWN_SI, lockType ? lockType->m_name_lang : "UNKNOWN", required);
                } else {
                    CGGameUI::DisplayError(ERR_USE_LOCKED_WITH_SPELL_S, lockType ? lockType->m_name_lang : "UNKNOWN");
                }
            } else if (lock->m_type[0] == LOCK_KEY_SPELL) {
                SpellRec spell;

                if (g_spellDB.GetRecord(lock->m_Index[0], &spell)) {
                    CGGameUI::DisplayError(ERR_USE_LOCKED_WITH_SPELL_S, spell.m_name_lang);
                }
            } else {
                CGGameUI::DisplayError(ERR_USE_CANT_OPEN);
            }

            return false;
        }

        WOWGUID guid = object.Guid();
        ItemStats_C* stats = g_itemDBCache.GetRecord(lock->m_Index[0], guid, nullptr, nullptr, false);

        if (stats) {
            CGGameUI::DisplayError(ERR_USE_LOCKED_WITH_ITEM_S, stats->GetName(0));
        }

        return false;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (spellId) {
        WOWGUID none = WOWGUID();

        if (!Spell_C::CastSpell(spellId, key, none, false)) {
            return false;
        }

        Spell_C_HandleSpriteClick(object.Object(), nullptr);
    } else {
        if (!player) {
            return false;
        }

        if (Units::IsMounted(player) && !GameObjects::IsUsableMounted(object)) {
            Units::Dismount(player);
        }

        if (Units::IsShapeShifted(player)) {
            SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(player));

            if (!form || !(form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_CAN_INTERACT)) {
                Units::CancelShapeshift(player);
            }
        }

        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_GAME_OBJ_USE));
        msg.Put(object.Guid().m_guid);
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    if (player && Units::HasVehicleTransport(player)) {
        Units::CheckVehicleExitOnCast(player);
    }

    return true;
}

// ---- The types that say something else

static bool Yes(GameObject object) {
    return true;
}

static bool No(GameObject object) {
    return false;
}

// Whether it shows under the mouse is in its template.
static bool IsHighlightProperty(GameObject object) {
    return GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_HIGHLIGHT) != 0;
}

// It answers who talks to it.
static void PlayFirstCustomAnim(GameObject object) {
    PlayAnimOrWait(object, ANIMSTATE_CUSTOM0);
}

static bool IsUsableNow(GameObject object) {
    return object.Type().m_canUseNow(object, nullptr, nullptr, nullptr);
}

/** A door: only closed does it stop who walks. */
namespace Door {
    static bool CanBeSolid(GameObject object) {
        return object.Own<AnimatedState>().m_animState == ANIMSTATE_CLOSED;
    }

    static void UpdateAnimState(GameObject object, uint32_t newState) {
        Animated::UpdateAnimState(object, newState);
        object.State().m_solid = CanBeSolid(object);
    }
}

namespace QuestGiver {
    static int32_t GetCursor(GameObject object) {
        int32_t cursor = object.Object()->GetQuestGiverCursor(!IsUsableNow(object));
        return cursor ? cursor : AnyType::GetCursor(object);
    }

    static void StartInteraction(GameObject object) {
        if (uint32_t anim = GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_CUSTOMANIM)) {
            GameObjects::PlayCustomAnim(object, anim - 1);
        } else {
            Animated::ShowOpening(object);
        }
    }

    static void CloseInteraction(GameObject object) {
        if (GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_CUSTOMANIM)) {
            return;
        }

        int32_t state = object.Own<AnimatedState>().m_animState;

        if (state == ANIMSTATE_OPENING || state == ANIMSTATE_OPEN) {
            object.Type().m_updateAnimState(object, ANIMSTATE_CLOSING);
        }
    }
}

/** A chair, and the one of the barber: one sits at one of its places. */
namespace Chair {
    static void Born(GameObject object) {
        object.State().m_own.emplace<ChairState>();
    }

    static void FindSlots(GameObject object, uint32_t count) {
        ChairState& own = object.Own<ChairState>();
        CGObject_C* self = object.Object();
        own.m_slotCount = std::min(count, MAX_CHAIR_SLOTS);
        C44Matrix matrix;

        // On a transport the places are the ones on its deck.
        if (self->GetTransportGUID()) {
            matrix.Translate(self->GetRawPosition());
            matrix.Rotate(C4Quaternion(object.State().m_place.GetPackedRotation()));
            matrix.Scale(self->GetScale());
        } else {
            matrix = self->GetMatrix();
        }

        // Side by side, one yard from each other.
        C3Vector place(0.0f, -((static_cast<float>(own.m_slotCount) - 1.0f) * 0.5f), 0.0f);

        for (uint32_t i = 0; i < own.m_slotCount; i++, place.y += 1.0f) {
            own.m_slots[i] = place * matrix;
        }
    }

    static void PostInitWithStats(GameObject object) {
        FindSlots(object, GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_CHAIRSLOTS));
    }

    static void PostInitWithStatsAtBarber(GameObject object) {
        FindSlots(object, 1);
    }

    static bool IsSlotNear(GameObject object, Unit player, float distanceSquared) {
        const ChairState& own = object.Own<ChairState>();

        for (uint32_t i = 0; i < own.m_slotCount; i++) {
            C3Vector slot = object.State().m_place.GetPosition(own.m_slots[i]);
            C3Vector position = player->GetPosition();
            float dx = position.x - slot.x;
            float dy = position.y - slot.y;
            float dz = position.z - slot.z;

            if (dx * dx + dz * dz + dy * dy < distanceSquared) {
                return true;
            }
        }

        return false;
    }

    static bool CanUse(GameObject object) {
        if (!AnyType::CanUse(object)) {
            return false;
        }

        Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));
        uint8_t standState = player.Fields().standState;

        if (standState < UNIT_FIRSTCHAIRSIT || standState > UNIT_LASTCHAIRSIT) {
            return true;
        }

        // The character sits already: on this one it is not to be used.
        return !IsSlotNear(object, player, 0.16666667f);
    }

    static bool CanUseNow(GameObject object, GAME_ERROR_TYPE* error, float* distance, const char** errorText) {
        if (!AnyType::CanUseNow(object, error, distance, errorText)) {
            return false;
        }

        CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();
        float reach = object.Type().m_interactDistance;

        if (player && IsSlotNear(object, player, reach * reach)) {
            return true;
        }

        if (error) {
            *error = static_cast<GAME_ERROR_TYPE>(ERR_USE_TOO_FAR);
        }

        return false;
    }

    static bool CanUseNowAtBarber(GameObject object, GAME_ERROR_TYPE* error, float* distance, const char** errorText) {
        if (!CanUseNow(object, error, distance, errorText)) {
            return false;
        }

        CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

        if (player->Fields().unitFieldDisplayid == player->Fields().unitFieldNativedisplayid && !Units::IsShapeShifted(player)) {
            return true;
        }

        if (error) {
            *error = static_cast<GAME_ERROR_TYPE>(ERR_NOT_WHILE_SHAPESHIFTED);
        }

        return false;
    }
}

/** Something to read. */
namespace Text {
    static int32_t GetCursor(GameObject object) {
        return IsUsableNow(object) ? INSPECT_CURSOR : INSPECT_ERROR_CURSOR;
    }

    static bool Use(GameObject object) {
        CGItemText::SetItem(object.Guid(), 0);
        return true;
    }

    static void PostInitWithStats(GameObject object) {
        if (CGItemText::m_itemGUID == object.Guid()) {
            CGItemText::SetItem(object.Guid(), 1);
        }
    }

    static void StartInteraction(GameObject object) {
        object.Type().m_updateAnimState(object, ANIMSTATE_OPENING);
    }

    static void CloseInteraction(GameObject object) {
        object.Type().m_updateAnimState(object, ANIMSTATE_CLOSING);
    }
}

/** A bobber: for who channels the spell on it. */
namespace FishingNode {
    static bool CanUse(GameObject object) {
        Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));
        return player && player.Fields().unitFieldChannelObject == object.Guid() && AnyType::CanUse(object);
    }
}

namespace Ritual {
    static bool CanUseNow(GameObject object, GAME_ERROR_TYPE* error, float* distance, const char** errorText) {
        CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

        if (!player) {
            return false;
        }

        SpellRec spell;
        int32_t spellId = GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_SPELL);

        if (g_spellDB.GetRecord(spellId, &spell) && (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_NOT_IN_COMBAT_ONLY_PEACEFUL) && Units::IsInCombat(player) && !Units::IgnoresAuraState(player, &spell)) {
            return false;
        }

        const WOWGUID& creator = object.Fields().m_createdBy;

        if (creator.IsPlayer()) {
            Unit caster = Unit::From(ClntObjMgrObjectPtr(creator, TYPE_PLAYER, __FILE__, __LINE__));

            if (!caster || (!Units::IsInMyPartyOrRaid(player, caster) && !Units::IsInMyParty(player, caster))) {
                return false;
            }
        }

        return AnyType::CanUseNow(object, error, distance, errorText);
    }
}

namespace Mailbox {
    static int32_t GetCursor(GameObject object) {
        return IsUsableNow(object) ? MAIL_CURSOR : MAIL_ERROR_CURSOR;
    }

    static bool Use(GameObject object) {
        CGPlayer_C::TalkToMailbox(object.Guid());
        return true;
    }
}

namespace GuildBank {
    static int32_t GetCursor(GameObject object) {
        return IsUsableNow(object) ? BUY_CURSOR : BUY_ERROR_CURSOR;
    }

    static bool Use(GameObject object) {
        if (ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__)) {
            CGPlayer_C::TalkToGuildBanker(object.Guid());
        }

        return true;
    }
}

/** A stone where a group meets: it brings the member the character has targeted. */
namespace MeetingStone {
    static void AddToolTipInfo(GameObject object, CGTooltip* tooltip) {
        STORM_ASSERT(tooltip);
        AreaTableRec* area = g_areaTableDB.GetRecord(GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_AREAID));

        if (area) {
            tooltip->AddLine(area->m_AreaName_lang, nullptr, 0);
        }
    }

    static bool IsLevelRight(GameObject object, uint32_t level) {
        return level >= GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_MINLEVEL) && level <= GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_MAXLEVEL);
    }

    static bool Use(GameObject object) {
        CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

        if (!player) {
            return false;
        }

        if (!CGPartyInfo::m_members[0] && !CGRaidInfo::m_numMembers) {
            CGGameUI::DisplayError(ERR_MEETING_STONE_NEED_PARTY);
            return false;
        }

        if (!CGGameUI::m_lockedTarget) {
            CGGameUI::DisplayError(ERR_GENERIC_NO_TARGET);
            return false;
        }

        if (!IsLevelRight(object, player->Fields().unitFieldLevel)) {
            CGGameUI::DisplayError(ERR_MEETING_STONE_INVALID_LEVEL);
            return false;
        }

        if (!CGPartyInfo::IsMember(CGGameUI::m_lockedTarget) && !IsGuidInMyRaid(CGGameUI::m_lockedTarget)) {
            CGGameUI::DisplayError(ERR_MEETING_STONE_TARGET_NOT_IN_PARTY);
            return false;
        }

        uint32_t level;
        Unit target = Unit::Find(CGGameUI::m_lockedTarget);

        if (target) {
            level = target.Fields().unitFieldLevel;
        } else {
            WOWGUID guid = CGGameUI::m_lockedTarget;
            CGPartyMemberState* stats = CGPartyInfo::GetRemoteStats(guid);

            if (!stats) {
                stats = CGRaidInfo::GetRemoteStats(guid);
            }

            if (!stats || !stats->m_level || !(stats->m_flags & CGPartyMemberState::MEMBER_FLAG_CONNECTED)) {
                CGGameUI::DisplayError(ERR_MEETING_STONE_NOT_FOUND);
                return false;
            }

            level = stats->m_level;
        }

        if (IsLevelRight(object, level)) {
            return AnyType::Use(object);
        }

        CGGameUI::DisplayError(ERR_MEETING_STONE_TARGET_INVALID_LEVEL);
        return false;
    }
}

/** What a side takes in a battle: the interface shows it from its template to its end. */
namespace CapturePoint {
    static void Show(GameObject object) {
        uint32_t radius = GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_RADIUS);
        uint32_t worldState = GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_WORLDSTATE1);
        g_capturePointUIManager.AddCapturePoint(object, worldState, radius);
    }

    static void Hide(GameObject object) {
        g_capturePointUIManager.RemoveCapturePoint(object);
    }
}

/** The sign at the door of a dungeon: it shows for the difficulty the character has chosen. */
namespace DungeonDifficulty {
    static void Born(GameObject object) {
        object.State().m_own.emplace<DifficultyState>();
    }

    static void Dying(GameObject object) {
        SI2::StopSound(&object.Own<DifficultyState>().m_sound, 0, -1.0f, 1);
    }

    static float GetBaseAlpha(GameObject object) {
        return (object.Fields().m_dynamicFlags & CGGameObjectData::DYNFLAG_UNKNOWN_1) ? 1.0f : 0.5f;
    }

    static void HandleAnimEvent(GameObject object, uint32_t eventId, uint32_t data, const C3Vector& position) {
        ProcessAnimEvent(eventId, object.Fields().m_displayID, data, position, &object.Own<DifficultyState>().m_sound);
    }

    static bool IsChosen(GameObject object) {
        int32_t mapId = GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_MAPID);
        int32_t difficulty = GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_DIFFICULTY);
        MapRec* map = mapId ? g_mapDB.GetRecord(mapId) : nullptr;

        if (!map || map->m_instanceType != MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_RAID_DUNGEON) {
            return CGGameUI::GetCurrentDungeonDifficulty() == difficulty;
        }

        if (map->m_flags & MAP_FLAG_DYNAMIC_DIFFICULTY) {
            return CGGameUI::GetEffectiveRaidDifficulty() == difficulty;
        }

        int32_t chosen = CGGameUI::GetCurrentRaidDifficulty();

        if (chosen == difficulty) {
            return true;
        }

        // A raid which has no heroic form shows the normal one.
        return chosen >= RAID_DIFFICULTY_10MAN_HEROIC && chosen - RAID_DIFFICULTY_HEROIC_OFFSET == difficulty && !GetMapDifficultyEntryByMapIdAndDifficulty(mapId, chosen, nullptr);
    }

    static void UpdateDisplay(GameObject object, uint32_t now) {
        SI2SoundHandle* sound = &object.Own<DifficultyState>().m_sound;
        bool hidden = !IsChosen(object);
        World::ObjectSetHidden(object.Object()->m_worldObject, hidden);

        if (hidden && SI2::IsPlaying(sound)) {
            SI2::StopSound(sound, 0, -1.0f, 1);
        }
    }
}

// ---- The tables

constinit const GameObjectType g_unknownObjectType = { .m_useError = ERR_USE_LOCKED, .m_canUse = &No };

static constinit const GameObjectType s_binderType = { .m_useError = ERR_USE_LOCKED, .m_interactDistance = GAME_OBJECT_BIND_DISTANCE };

static constinit const GameObjectType s_cameraType = { .m_useError = ERR_USE_LOCKED };

static constinit const GameObjectType s_chairType = {
    .m_useError = ERR_USE_LOCKED,
    .m_interactDistance = GAME_OBJECT_CHAIR_DISTANCE,
    .m_born = &Chair::Born,
    .m_postInitWithStats = &Chair::PostInitWithStats,
    .m_canUse = &Chair::CanUse,
    .m_canUseNow = &Chair::CanUseNow,
};

static constinit const GameObjectType s_barberChairType = {
    .m_useError = ERR_USE_LOCKED,
    .m_interactDistance = GAME_OBJECT_CHAIR_DISTANCE,
    .m_born = &Chair::Born,
    .m_postInitWithStats = &Chair::PostInitWithStatsAtBarber,
    .m_canUse = &Chair::CanUse,
    .m_canUseNow = &Chair::CanUseNowAtBarber,
};

static constinit const GameObjectType s_dungeonDifficultyType = {
    .m_useError = ERR_USE_LOCKED,
    .m_born = &DungeonDifficulty::Born,
    .m_dying = &DungeonDifficulty::Dying,
    .m_canUse = &No,
    .m_getBaseAlpha = &DungeonDifficulty::GetBaseAlpha,
    .m_updateDisplay = &DungeonDifficulty::UpdateDisplay,
    .m_handleAnimEvent = &DungeonDifficulty::HandleAnimEvent,
};

// The animated models with nothing of their own: chests, traps, levers, flags...
static constinit const GameObjectType s_animatedType = Animated::Table(ERR_USE_LOCKED, GAME_OBJECT_LOOT_DISTANCE);
static constinit const GameObjectType s_flagType = Animated::Table(ERR_USE_LOCKED, GAME_OBJECT_SHOP_DISTANCE);
static constinit const GameObjectType s_areaDamageType = Animated::Table(ERR_USE_LOCKED, 0.0f);
static constinit const GameObjectType s_buttonType = Animated::Table(ERR_BUTTON_LOCKED, GAME_OBJECT_LOOT_DISTANCE);

static constinit const GameObjectType s_doorType = [] {
    GameObjectType type = Animated::Table(ERR_DOOR_LOCKED, GAME_OBJECT_LOOT_DISTANCE);
    type.m_canBeSolid = &Door::CanBeSolid;
    type.m_updateAnimState = &Door::UpdateAnimState;
    return type;
}();

static constinit const GameObjectType s_questGiverType = [] {
    GameObjectType type = Animated::Table(ERR_USE_LOCKED, GAME_OBJECT_SHOP_DISTANCE);
    type.m_getCursor = &QuestGiver::GetCursor;
    type.m_startInteraction = &QuestGiver::StartInteraction;
    type.m_closeInteraction = &QuestGiver::CloseInteraction;
    return type;
}();

static constinit const GameObjectType s_textType = [] {
    GameObjectType type = Animated::Table(ERR_USE_LOCKED, GAME_OBJECT_SHOP_DISTANCE);
    type.m_postInitWithStats = &Text::PostInitWithStats;
    type.m_use = &Text::Use;
    type.m_getCursor = &Text::GetCursor;
    type.m_startInteraction = &Text::StartInteraction;
    type.m_closeInteraction = &Text::CloseInteraction;
    return type;
}();

// To be looked at and not used.
static constexpr GameObjectType s_shownType = [] {
    GameObjectType type = Animated::Table(ERR_USE_LOCKED, GAME_OBJECT_LOOT_DISTANCE);
    type.m_canUse = &No;
    type.m_canHighlight = &Yes;
    return type;
}();

static constexpr GameObjectType s_genericType = [] {
    GameObjectType type = s_shownType;
    type.m_canHighlight = &IsHighlightProperty;
    return type;
}();

static constinit const GameObjectType s_capturePointType = [] {
    GameObjectType type = s_genericType;
    type.m_postInitWithStats = &CapturePoint::Show;
    type.m_reenable = &CapturePoint::Show;
    type.m_disable = &CapturePoint::Hide;
    return type;
}();

static constinit const GameObjectType s_fishingNodeType = [] {
    GameObjectType type = Animated::Table(ERR_USE_LOCKED, GAME_OBJECT_FISHING_DISTANCE);
    type.m_canUse = &FishingNode::CanUse;
    return type;
}();

static constinit const GameObjectType s_ritualType = [] {
    GameObjectType type = Animated::Table(ERR_USE_LOCKED, GAME_OBJECT_LOOT_DISTANCE);
    type.m_canUseNow = &Ritual::CanUseNow;
    return type;
}();

static constinit const GameObjectType s_mailboxType = [] {
    GameObjectType type = Animated::Table(ERR_USE_LOCKED, GAME_OBJECT_LOOT_DISTANCE);
    type.m_use = &Mailbox::Use;
    type.m_getCursor = &Mailbox::GetCursor;
    type.m_startInteraction = &PlayFirstCustomAnim;
    return type;
}();

static constinit const GameObjectType s_guildBankType = [] {
    GameObjectType type = Animated::Table(ERR_USE_LOCKED, GAME_OBJECT_LOOT_DISTANCE);
    type.m_use = &GuildBank::Use;
    type.m_getCursor = &GuildBank::GetCursor;
    type.m_startInteraction = &PlayFirstCustomAnim;
    return type;
}();

static constinit const GameObjectType s_meetingStoneType = [] {
    GameObjectType type = Animated::Table(ERR_USE_LOCKED, GAME_OBJECT_LOOT_DISTANCE);
    type.m_use = &MeetingStone::Use;
    type.m_addToolTipInfo = &MeetingStone::AddToolTipInfo;
    return type;
}();

const GameObjectType& GetGameObjectType(int32_t type) {
    switch (type) {
        case TYPE_DOOR:
            return s_doorType;
        case TYPE_BUTTON:
            return s_buttonType;
        case TYPE_QUESTGIVER:
            return s_questGiverType;
        case TYPE_CHEST:
        case TYPE_TRAP:
        case TYPE_GOOBER:
        case TYPE_SPELLCASTER:
            return s_animatedType;
        case TYPE_BINDER:
            return s_binderType;
        case TYPE_GENERIC:
            return s_genericType;
        case TYPE_CHAIR:
            return s_chairType;
        case TYPE_SPELL_FOCUS:
        case TYPE_DUEL_ARBITER:
        case TYPE_FISHINGHOLE:
        case TYPE_AURAGENERATOR:
            return s_shownType;
        case TYPE_TEXT:
            return s_textType;
        case TYPE_TRANSPORT:
            return g_liftType;
        case TYPE_AREADAMAGE:
            return s_areaDamageType;
        case TYPE_CAMERA:
            return s_cameraType;
        case TYPE_MAP_OBJECT:
            return g_mapObjectType;
        case TYPE_MO_TRANSPORT:
            return g_shipType;
        case TYPE_FISHINGNODE:
            return s_fishingNodeType;
        case TYPE_RITUAL:
            return s_ritualType;
        case TYPE_MAILBOX:
            return s_mailboxType;
        case TYPE_MEETINGSTONE:
            return s_meetingStoneType;
        case TYPE_FLAGSTAND:
        case TYPE_FLAGDROP:
        case TYPE_MINIGAME:
            return s_flagType;
        case TYPE_CAPTUREPOINT:
            return s_capturePointType;
        case TYPE_DUNGEON_DIFFICULTY:
            return s_dungeonDifficultyType;
        case TYPE_BARBER_CHAIR:
            return s_barberChairType;
        case TYPE_DESTRUCTIBLE_BUILDING:
            return g_buildingType;
        case TYPE_GUILD_BANK:
            return s_guildBankType;
        case TYPE_TRAPDOOR:
            return g_trapDoorType;
        default:
            return g_unknownObjectType;
    }
}
