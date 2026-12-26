#include "game/entities/units/UnitNamePlate.h"
#include <cstdint>
#include <new>
#include <windows.h>
#include "engine/console/ConsoleVar.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/ui/frames/CLayoutFrame.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/MapRec.h"
#include "game/ecs/Ecs.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/ui/chat/ChatBubbleFrame.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/input/InputControl.h"
#include "game/ui/world-overlay/NamePlateFrame.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/ui/world-overlay/SmartScreenRect.h"
#include "game/world/World.h"
#include "game/world/camera/Camera.h"
#include "game/world/time/FrameTime.h"

static const float MAX_NAMEPLATE_DIST_SQUARED = 1681.0f;

uint32_t Units::s_namePlateFlags;

CGNamePlateFrame* Units::s_namePlateFocus;

static TSList<CGNamePlateFrame> s_namePlates;

TSList<CGNamePlateFrame> Units::s_unusedNamePlates;

// What a unit keeps for its name plate is in a box that exists only while it shows one. The entity of the unit owns
// the box when there is one; a unit without entity frees it itself.
void Units::MakeNamePlate(Unit unit, CGNamePlateFrame* frame) {
    unit.State().m_namePlate = new UnitNamePlate();
    unit.State().m_namePlate->m_frame = frame;

    if (unit->m_entity) {
        bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_NAME_PLATE, unit.State().m_namePlate);
        STORM_ASSERT(attached);
        static_cast<void>(attached);
    }
}

void Units::ReleaseNamePlate(Unit unit) {
    if (!unit.State().m_namePlate) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_NAME_PLATE);
    } else {
        delete unit.State().m_namePlate;
    }

    unit.State().m_namePlate = nullptr;
}

void Units::DestroyNamePlate(Unit unit) {
    CGNamePlateFrame* frame = Units::GetNamePlateFrame(unit);

    if (!frame) {
        return;
    }

    if (Units::s_namePlateFocus == frame) {
        Units::s_namePlateFocus = nullptr;
    }

    Units::s_unusedNamePlates.LinkToTail(frame);
    // The scripts of the interface run inside: the unit still has its plate for them.
    frame->Hide();
    Units::ReleaseNamePlate(unit);
    unit->ObjectNameVisibilityChanged();
}

void Units::NamePlateSetResortAll(bool enable) {
    if (enable) {
        Units::s_namePlateFlags |= NAMEPLATE_FLAG_RESORT_ALL;
    } else {
        Units::s_namePlateFlags &= ~NAMEPLATE_FLAG_RESORT_ALL;
    }
}

void Units::NamePlateUpdateLevels(bool enable) {
    if (enable) {
        Units::s_namePlateFlags |= NAMEPLATE_FLAG_UPDATE_LEVELS;
    } else {
        Units::s_namePlateFlags &= ~NAMEPLATE_FLAG_UPDATE_LEVELS;
    }
}

void Units::NamePlateUpdateColor(bool enable) {
    if (enable) {
        Units::s_namePlateFlags |= NAMEPLATE_FLAG_UPDATE_COLOR;
    } else {
        Units::s_namePlateFlags &= ~NAMEPLATE_FLAG_UPDATE_COLOR;
    }
}

C3Vector UnitBase::GetNamePosition(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (unit->m_worldModel->IsLoaded(0, 0)) {
        if (Units::IsMounted(unit) && unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAMEMOUNTED)) {
            return unit->m_worldModel->GetAttachmentPosition(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAMEMOUNTED);
        }

        if (unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME)) {
            return unit->m_worldModel->GetAttachmentPosition(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME);
        }
    }

    C3Vector position = unit.State().m_vehiclePassenger ? unit->GetModelPosition() : unit->GetPosition();
    position.z = unit->m_height * unit->m_scale * 1.25f + position.z;
    return position;
}

void Units::StopNamePlateSpellbar(Unit unit) {
    if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
        namePlate->SetCastBarValues(0.0f, 0.0f, 0.0f, 0, false, false);
    }
}

void Units::ChatBubbleRemove(Unit unit) {
    if (unit.State().m_chatBubble) {
        CGChatBubbleFrame::Remove(unit.State().m_chatBubble);
        unit.State().m_chatBubble = nullptr;
    }
}

void Units::ChatBubbleShow(Unit unit, int32_t type, const char* text) {
    if (unit.State().m_namePlate || !text || !*text || !unit->m_worldObject) {
        return;
    }

    switch (type) {
        case CHAT_MSG_SAY:
        case CHAT_MSG_PARTY:
        case CHAT_MSG_YELL:
        case CHAT_MSG_MONSTER_SAY:
        case CHAT_MSG_MONSTER_YELL:
        case CHAT_MSG_PARTY_LEADER: {
            CVar* cvar = (type == CHAT_MSG_PARTY || type == CHAT_MSG_PARTY_LEADER) ? g_chatBubblesPartyCVar : g_chatBubblesCVar;

            if (!cvar->m_intValue) {
                return;
            }

            Player player = ClntObjMgrGetActivePlayerObj();

            if (!player) {
                return;
            }

            C3Vector delta = unit->GetPosition() - player->GetPosition();

            if (delta.y * delta.y + delta.z * delta.z + delta.x * delta.x <= 625.0f) {
                CImVector color = CGChat::GetChatColor(type);
                Units::ChatBubbleRemove(unit);
                unit.State().m_chatBubble = CGChatBubbleFrame::GetNewChatBubble(CGWorldFrame::GetActive());
                WOWGUID guid = unit->m_obj->m_guid;
                unit.State().m_chatBubble->Initialize(guid, text, color);
            }

            break;
        }

        default:
            break;
    }
}

static bool GetNamePlateScreenPos(Unit unit, CGWorldFrame* worldFrame, C3Vector* screen) {
    C3Vector position = unit->GetNamePosition();
    position.z = position.z + 0.6666667f;
    return worldFrame->GetScreenCoordinates(position, screen, nullptr);
}

static float NamePlateScreenCenterDistanceSquared(C3Vector position) {
    static C3Vector s_screenCenter(0.4f, 0.3f, 0.0f);

    C3Vector delta(position.x - s_screenCenter.x, position.y - s_screenCenter.y, position.z - s_screenCenter.z);
    C2Vector delta2(delta);

    return delta2.x * delta2.x + delta2.y * delta2.y;
}

void Units::ClearNamePlateFocus() {
    if (Units::s_namePlateFocus) {
        Units::s_namePlateFocus->OnLoseFocus();
    }

    Units::s_namePlateFocus = nullptr;
}

void Units::NamePlateUpdateRaidTarget(Unit unit) {
    if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
        namePlate->UpdateRaidTargetDisplay(GetRaidTargetIndexFromGuid(unit->m_obj->m_guid));
    }
}

void Units::RecreateNamePlate(Unit unit) {
    if (unit->m_nameDesc) {
        PlayerNameDelete(unit->m_nameDesc);
    }

    WOWGUID guid = unit->m_obj->m_guid;
    unit->m_nameDesc = PlayerNameCreate(guid);
}

CGNamePlateFrame* CGNamePlateFrame::GetNewNameplateFrame(CSimpleFrame* parent) {
    CGNamePlateFrame* frame = Units::s_unusedNamePlates.Head();

    if (!frame) {
        void* data = CGNamePlateFrame::Alloc(sizeof(CGNamePlateFrame));
        return data ? new (data) CGNamePlateFrame(parent) : nullptr;
    }

    Units::s_unusedNamePlates.UnlinkNode(frame);

    return frame;
}

static void NamePlateSort(CGNamePlateFrame* frame) {
    s_namePlates.UnlinkNode(frame);

    float distance = NamePlateScreenCenterDistanceSquared(frame->m_position);

    for (CGNamePlateFrame* node = s_namePlates.Head(); node; node = s_namePlates.Next(node)) {
        if (NamePlateScreenCenterDistanceSquared(node->m_position) <= distance) {
            s_namePlates.LinkNode(frame, TSLIST_LINK_BEFORE, node);
            return;
        }
    }

    s_namePlates.LinkToTail(frame);
}

void Units::NamePlateAddOrUpdate(Unit unit, const C3Vector& position, CGWorldFrame* worldFrame) {
    STORM_ASSERT(worldFrame);

    CGNamePlateFrame* frame = Units::GetNamePlateFrame(unit);

    if (!frame) {
        frame = CGNamePlateFrame::GetNewNameplateFrame(worldFrame);
        Units::MakeNamePlate(unit, frame);
        frame->Initialize(unit);
        frame->Show();
        frame->m_position = position;
        NamePlateSort(frame);
        worldFrame->SetNamePlateUpdate();

        Units::ChatBubbleRemove(unit);

        Units::UpdateSpellCastBars(unit, FrameTime::s_curTimeMs);
        unit->ObjectNameVisibilityChanged();
        return;
    }

    if (Units::s_namePlateFlags & NAMEPLATE_FLAG_UPDATE_LEVELS) {
        frame->UpdateLevelDisplay(unit);
    }

    if (Units::s_namePlateFlags & NAMEPLATE_FLAG_UPDATE_COLOR) {
        frame->UpdateColorDisplay(unit);
    }

    C3Vector oldPosition = frame->m_position;
    C3Vector delta(position.x - oldPosition.x, position.y - oldPosition.y, position.z - oldPosition.z);
    C2Vector delta2(delta);

    if ((Units::s_namePlateFlags & NAMEPLATE_FLAG_RESORT_ALL) || delta2.y * delta2.y + delta2.x * delta2.x != 0.0f) {
        frame->m_position = position;
        NamePlateSort(frame);
        worldFrame->SetNamePlateUpdate();
    }
}

void Units::UnitNameplatesReposition(CGWorldFrame* worldFrame) {
    CGNamePlateFrame* frame = s_namePlates.Head();

    while (frame) {
        CGNamePlateFrame* next = s_namePlates.Next(frame);

        if (s_cvNameplateAllowOverlap && s_cvNameplateAllowOverlap->m_intValue) {
            C3Vector position = frame->m_position;
            frame->SetPoint(FRAMEPOINT_TOP, worldFrame, FRAMEPOINT_BOTTOMLEFT, position.x, position.y, 1);
            frame->SetFrameDepth(position.z - worldFrame->m_layoutDepth, true);
        } else {
            C3Vector position = frame->m_position;
            SmartScreenRectPositionFrame(SRECTGRID_NAMEPLATES, frame, worldFrame, position, 0);
        }

        frame = next;
    }

    CLayoutFrame::ResizePending();
}

void Units::NamePlateClearAll() {
    CGNamePlateFrame* frame = s_namePlates.Head();

    while (frame) {
        CGNamePlateFrame* next = s_namePlates.Next(frame);
        Unit unit = Unit::Find(frame->m_guid);

        if (unit) {
            Units::DestroyNamePlate(unit);
        }

        frame = next;
    }
}

void Units::SetNamePlateFocus(const C2Vector& position) {
    if (CGInputControl::GetActive()->m_flags & INPUT_FREE_LOOK_MASK) {
        return;
    }

    CGNamePlateFrame* focus = nullptr;

    for (CGNamePlateFrame* frame = s_namePlates.Head(); frame; frame = s_namePlates.Next(frame)) {
        if (frame->m_guid == CGGameUI::m_lockedTarget) {
            continue;
        }

        if (!frame->PtInFrameRect(position)) {
            continue;
        }

        if (!focus || focus->m_position.z > frame->m_position.z) {
            focus = frame;
        }
    }

    if (focus == Units::s_namePlateFocus) {
        return;
    }

    if (Units::s_namePlateFocus) {
        Units::s_namePlateFocus->OnLoseFocus();
    }

    Units::s_namePlateFocus = focus;

    if (focus) {
        focus->OnGainFocus();
    }
}

BOOL Units::ShouldShowNamePlate(Unit unit, CGWorldFrame* worldFrame, C3Vector* position) {
    if (unit.Fields().unitFieldHealth <= 0) {
        return FALSE;
    }

    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) {
        return FALSE;
    }

    if (!unit->m_worldObject || !World::QueryObjectVisible(unit->m_worldObject)) {
        return FALSE;
    }

    if (!CGGameUI::m_visible) {
        return FALSE;
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (!camera) {
        return FALSE;
    }

    Unit target = Unit::Find(camera->m_targetGUID);

    if (!target || target == unit) {
        return FALSE;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return FALSE;
    }

    bool friendly;

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        friendly = Units::CanCooperate(player, unit);
    } else {
        friendly = !Units::CanAttack(player, unit);
    }

    if (!friendly && (unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP)) {
        return FALSE;
    }

    if (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_NAME_PLATE)) {
        return FALSE;
    }

    if (!g_nameplateShowEnemiesCVar->m_intValue && !friendly) {
        return FALSE;
    }

    if (!g_nameplateShowFriendsCVar->m_intValue && friendly) {
        return FALSE;
    }

    if (Units::GetCreatureType(unit) == CREATURE_TYPE_CRITTER) {
        return FALSE;
    }

    if (Units::GetCreatureType(unit) == CREATURE_TYPE_NON_COMBAT_PET) {
        return FALSE;
    }

    if (unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) {
        WOWGUID guid = unit->m_obj->m_guid;

        if (!CGGameUI::IsRaidMemberOrPet(guid)) {
            return FALSE;
        }
    }

    Unit owner = Unit::Find(*Units::GetOwnerGUID(unit));

    if (owner && (owner->m_obj->m_type & TYPE_PLAYER)) {
        if (Units::HasCreator(unit) && !Units::HasSummoner(unit) && (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_NPC)) {
            return FALSE;
        }

        if (Units::GetCreatureType(unit) == CREATURE_TYPE_TOTEM) {
            if (friendly ? !g_nameplateShowFriendlyTotemsCVar->m_intValue : !g_nameplateShowEnemyTotemsCVar->m_intValue) {
                return FALSE;
            }
        } else if (Units::GetCreatorGuid(unit)) {
            if (friendly ? !g_nameplateShowFriendlyGuardiansCVar->m_intValue : !g_nameplateShowEnemyGuardiansCVar->m_intValue) {
                return FALSE;
            }
        } else if (friendly ? !g_nameplateShowFriendlyPetsCVar->m_intValue : !g_nameplateShowEnemyPetsCVar->m_intValue) {
            return FALSE;
        }
    }

    if ((unit->m_obj->m_type & TYPE_PLAYER) && !friendly && !Units::CanAttack(player, unit)) {
        return FALSE;
    }

    if (!World::QueryObjectVisible(unit->m_worldObject) || !GetNamePlateScreenPos(unit, worldFrame, position)) {
        return FALSE;
    }

    MapRec* map = g_mapDB.GetRecord(CGGameUI::m_iCurrentMapID);

    if (!map || map->m_instanceType != MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD) {
        C3Vector delta = unit->GetPosition() - target->GetPosition();

        if (delta.y * delta.y + delta.x * delta.x + delta.z * delta.z > MAX_NAMEPLATE_DIST_SQUARED) {
            return FALSE;
        }
    }

    return TRUE;
}
