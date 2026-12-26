#include "game/entities/players/PlayerTravel.h"
#include <cstdint>
#include <new>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/IConsole.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/storm/storm.h"
#include "game/app/Client.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/TaxiNodesRec.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitReactions.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/map/TaxiMapFrame.h"
#include "game/ui/quests/GossipInfo.h"
#include "game/world/AreaList.h"

static const UIErrors s_taxiReplyErrors[13] = {
    ERR_MAX_VALUE,
    ERR_TAXIUNSPECIFIEDSERVERERROR,
    ERR_TAXINOSUCHPATH,
    ERR_TAXINOTENOUGHMONEY,
    ERR_TAXITOOFARAWAY,
    ERR_TAXINOVENDORNEARBY,
    ERR_TAXINOTVISITED,
    ERR_TAXIPLAYERBUSY,
    ERR_TAXIPLAYERALREADYMOUNTED,
    ERR_TAXIPLAYERSHAPESHIFTED,
    ERR_TAXIPLAYERMOVING,
    ERR_TAXISAMENODE,
    ERR_TAXINOTSTANDING,
};

static int32_t s_areaTriggerEnd;

static int32_t s_areaTriggerStart;

static AreaTriggerRec* s_currentAreaTrigger;

uint32_t Players::s_areaTriggerTimer;

static int32_t s_areaTriggerMapID;

static uint32_t s_bindAreaId;

static uint32_t s_bindMapId;

int32_t Players::s_bindPointSet;

static C3Vector s_bindPosition;

static int32_t s_zoneUpdateCounter;

void Players::UpdateTaxiStatus(Player player, Unit unit) {
    STORM_ASSERT_FATAL(!Units::IsHatedTowards(unit, player) && (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER));

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_TAXI_NODE_STATUS_QUERY));
    msg.Put(unit->m_obj->m_guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::SaveBindPoint(CDataStore* msg) {
    msg->Get(s_bindPosition.x);
    msg->Get(s_bindPosition.y);
    msg->Get(s_bindPosition.z);
    msg->Get(s_bindMapId);
    msg->Get(s_bindAreaId);
    Players::s_bindPointSet = 1;
}

uint32_t Players::GetBindAreaID() {
    return s_bindAreaId;
}

void Players::EnableTaxiNode(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ENABLE_TAXI_NODE));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::QueryTaxiNodes(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_TAXI_QUERY_AVAILABLE_NODES));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::StartTaxi(Player player, WOWGUID guid, uint32_t source, uint32_t destination) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ACTIVATE_TAXI));
    msg.Put(guid.m_guid);
    msg.Put(source);
    msg.Put(destination);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::StartTaxiExpress(Player player, WOWGUID guid, const uint32_t* nodes, int32_t count) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ACTIVATE_TAXI_EXPRESS));
    msg.Put(guid.m_guid);
    msg.Put(static_cast<uint32_t>(count));

    for (int32_t i = 0; i < count; i++) {
        msg.Put(nodes[i]);
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::OnTaxiNodeStatus(CDataStore* msg) {
    WOWGUID guid = WOWGUID();
    msg->Get(guid.m_guid);

    uint8_t status = 0;
    msg->Get(status);

    Unit unit = Unit::Find(guid);

    if (unit && (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER)) {
        unit->m_interactIconType = status ? CGObject_C::INTERACT_ICON_NONE : CGObject_C::INTERACT_ICON_GREEN;
        unit->UpdateInteractIcon();
    }
}

BOOL Players::HasZoneExplored(Player player, int32_t zone) {
    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    if (static_cast<uint32_t>(zone / 8) >= sizeof(player.PlayerData().m_playerExploredZones1)) {
        return 1;
    }

    return player.PlayerData().m_playerExploredZones1[zone / 8] & (1 << (zone % 8));
}

int32_t Players::GetNewContinentID() {
    return ClntObjMgrGetMapID();
}

int32_t Player_C_ZoneUpdateHandler(const void* data, void* param) {
    if (++s_zoneUpdateCounter >= 10) {
        s_zoneUpdateCounter -= 10;
        Unit unit = Unit::Find(Units::s_activeMover);

        if (unit || (unit = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__))) != nullptr) {
            AreaListRegisterLocation(ClntObjMgrGetMapID(), unit->m_worldObject);
        }
    }

    return 1;
}

static bool AreaTriggerContains(const AreaTriggerRec* rec, const C3Vector& position) {
    if (rec->m_ContinentID != s_areaTriggerMapID) {
        return false;
    }

    if (rec->m_radius == 0.0f) {
        CAaBox box;
        box.t.x = rec->m_boxLength * 0.5f;
        box.b.x = -box.t.x;
        box.t.y = rec->m_boxWidth * 0.5f;
        box.b.y = -box.t.y;
        box.t.z = rec->m_boxHeight * 0.5f;
        box.b.z = -box.t.z;

        C44Matrix matrix;
        matrix.Translate(*reinterpret_cast<const C3Vector*>(rec->m_pos));
        matrix.RotateAroundZ(rec->m_boxYaw);
        C3Vector local = position * matrix.AffineInverse();

        return box.ContainsPointExclusive(local);
    }

    float dx = rec->m_pos[0] - position.x;
    float dy = rec->m_pos[1] - position.y;
    float dz = rec->m_pos[2] - position.z;

    return dy * dy + dz * dz + dx * dx <= rec->m_radius * rec->m_radius;
}

void AreaTriggersInitialize(uint32_t mapId) {
    int32_t start = -1;
    int32_t i = 0;
    s_currentAreaTrigger = nullptr;
    s_areaTriggerMapID = mapId;
    s_areaTriggerStart = -1;

    for (; i < g_areaTriggerDB.GetNumRecords(); i++) {
        AreaTriggerRec* rec = g_areaTriggerDB.GetRecordByIndex(i);

        if (!rec) {
            s_areaTriggerStart = start;
            SErrDisplayAppFatalMessage("", "", 0);
        }

        if (rec->m_ContinentID == static_cast<int32_t>(mapId)) {
            if (start == -1) {
                start = i;
            }
        } else if (rec->m_ContinentID > static_cast<int32_t>(mapId)) {
            break;
        }
    }

    s_areaTriggerStart = start;
    s_areaTriggerEnd = i;
    Players::s_areaTriggerTimer = ClientSetTimer(100, AreaTriggerCheck, nullptr);
}

int32_t AreaTriggerCheck(const void* data, void* param) {
    Players::s_areaTriggerTimer = ClientSetTimer(100, AreaTriggerCheck, nullptr);
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player || player.Fields().unitFieldHealth <= 0) {
        return 1;
    }

    if (ClntObjMgrGetMapID() != s_areaTriggerMapID) {
        if (Players::s_areaTriggerTimer) {
            ClientKillTimer(Players::s_areaTriggerTimer, AreaTriggerCheck, "AreaTriggerCheck");
            Players::s_areaTriggerTimer = 0;
        }

        AreaTriggersInitialize(ClntObjMgrGetMapID());
    }

    if (s_areaTriggerStart == -1) {
        return 1;
    }

    C3Vector position = player->GetPosition();

    if (s_currentAreaTrigger) {
        if (AreaTriggerContains(s_currentAreaTrigger, position)) {
            return 1;
        }

        s_currentAreaTrigger = nullptr;
    }

    Unit mover = Unit::Find(Units::s_activeMover);

    if (!mover) {
        return 1;
    }

    for (int32_t i = s_areaTriggerStart; i < s_areaTriggerEnd; i++) {
        AreaTriggerRec* rec = g_areaTriggerDB.GetRecordByIndex(i);

        if (!rec) {
            SErrDisplayAppFatalMessage("", "", 0);
        }

        if (AreaTriggerContains(rec, position)) {
            Units::SendMovementUpdate(mover, MSG_MOVE_HEARTBEAT);

            CDataStore msg;
            msg.Put(static_cast<uint32_t>(CMSG_AREA_TRIGGER));
            msg.Put(static_cast<uint32_t>(rec->m_ID));
            msg.Finalize();
            ClientServices::Send2(&msg);
            s_currentAreaTrigger = rec;

            return 1;
        }
    }

    return 1;
}

void Players::HandleActivateTaxiReply(uint32_t code) {
    if (code >= 13) {
        return;
    }

    if (code) {
        CGGameUI::DisplayError(s_taxiReplyErrors[code]);
    } else {
        CGTaxiMap::CloseMap();
    }
}

void Players::ShowTaxiNodes(CDataStore* msg) {
    WOWGUID unit;
    uint32_t currentNode = 0;
    uint32_t show = 0;
    msg->Get(show);

    if (show) {
        msg->Get(unit.m_guid);
        msg->Get(currentNode);
    }

    uint64_t* nodeMask = new (__FILE__, __LINE__) uint64_t[CGTaxiMap::m_nodeMaskSize];
    uint32_t knownNodes = 0;

    for (uint32_t i = 0; i < CGTaxiMap::m_nodeMaskSize; i++) {
        uint64_t mask = 0;
        msg->Get(mask);
        nodeMask[i] = mask;

        for (uint32_t bit = 0; bit < 64; bit++) {
            if (mask & (1ull << bit)) {
                knownNodes++;
            }
        }
    }

    if (show) {
        // The map is drawn around the node the character is at: it must be one the client knows.
        if (knownNodes >= 2 && g_taxiNodesDB.GetRecord(currentNode)) {
            CGTaxiMap::SetupMap(unit, currentNode, nodeMask);
        } else {
            CGGameUI::DisplayError(ERR_TAXINOPATHS);
            CGGossipInfo::SetGossip(WOWGUID());
        }
    } else {
        int32_t nodeID = 1;

        for (uint32_t i = 0; i < CGTaxiMap::m_nodeMaskSize; i++) {
            for (uint32_t bit = 0; bit < 64; bit++) {
                TaxiNodesRec* node;

                if ((nodeMask[i] & (1ull << bit)) && (node = g_taxiNodesDB.GetRecord(nodeID))) {
                    ConsolePrintf("[%02d]: %s", nodeID, node->m_Name_lang);
                }

                nodeID++;
            }
        }
    }

    delete[] nodeMask;
}
