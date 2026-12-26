#include "game/ui/character/ReputationInfo.h"
#include "game/entities/units/UnitFieldChanges.h"
#include "engine/base/CDataStore.h"
#include "game/network/client-services/ClientServices.h"
#include <iterator>
#include <cstdlib>
#include <malloc.h>
#include "engine/ui/script/FrameScript.h"
#include "engine/storm/storm.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/FactionRec.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/Types.h"
#include <new>
#include "game/entities/effects/Effect_C.h"
#include "game/ui/quests/QuestLog.h"
#include "game/ui/support/Tutorial.h"
#include <cstring>
#include "game/entities/units/Unit.h"
#include "game/entities/players/Player.h"
#include "game/ui/framework/GameUI.h"
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lauxlib.h"

FactionStanding CGReputationInfo::m_factionStandings[MAX_REPUTATION_FACTIONS];

FactionHeader* CGReputationInfo::m_headers[64];

uint32_t CGReputationInfo::m_numHeaders;

uint32_t CGReputationInfo::m_numFactions;

uint32_t CGReputationInfo::m_numShownFactions;

TSFixedArray<ReputationInfo*> CGReputationInfo::m_visibleFactions;

TSGrowableArray<PlayerForcedReaction> CGReputationInfo::m_forcedReactions;

TSHashTable<CGReputationInfo::FACTION, HASHKEY_NONE> CGReputationInfo::m_factions;

uint32_t CGReputationInfo::m_collapsedHeaders = 0xFFFFFFFF;

int32_t CGReputationInfo::m_selectedFaction;

const int32_t CGReputationInfo::m_reactionThresholds[NUM_UNIT_REACTIONS + 1] = { -42000, -6000, -3000, 0, 3000, 9000, 21000, 42000, 43000 };

int32_t CGReputationInfo::GetHeaderIndex(int32_t factionId) {
    for (uint32_t i = 0; i < CGReputationInfo::m_numHeaders; i++) {
        if (CGReputationInfo::m_headers[i]->m_factionId == factionId) {
            return i;
        }
    }

    return -1;
}

uint32_t CGReputationInfo::AddHeader(int32_t factionId, int32_t parent) {
    uint32_t index;

    for (index = 0; index < CGReputationInfo::m_numHeaders; index++) {
        if (CGReputationInfo::m_headers[index]->m_factionId == factionId) {
            break;
        }
    }

    if (index == CGReputationInfo::m_numHeaders) {
        STORM_ASSERT(m_numHeaders < ARRSIZE(m_headers));

        if (CGReputationInfo::m_numHeaders >= std::size(CGReputationInfo::m_headers)) {
            return index;
        }
        CGReputationInfo::m_headers[CGReputationInfo::m_numHeaders]->m_factionId = factionId;
        CGReputationInfo::m_headers[CGReputationInfo::m_numHeaders]->m_collapsed = 0;
        index = CGReputationInfo::m_numHeaders;
        CGReputationInfo::m_headers[CGReputationInfo::m_numHeaders++]->m_parent = parent;
    }

    CGReputationInfo::m_collapsedHeaders = 0xFFFFFFFF;
    return index;
}

bool CGReputationInfo::IsHeaderDescendant(int32_t headerIndex, int32_t ancestor) {
    if (ancestor == -1) {
        return false;
    }

    while (ancestor) {
        int32_t parent = CGReputationInfo::m_headers[headerIndex]->m_parent;

        if (parent == ancestor) {
            return true;
        }

        if (!parent || parent == -1) {
            return false;
        }

        headerIndex = GetHeaderIndex(parent);
    }

    return false;
}

int32_t CGReputationInfo::GetSelectedFactionIndex() {
    for (uint32_t i = 0; i < CGReputationInfo::m_numShownFactions; i++) {
        if (CGReputationInfo::m_visibleFactions.m_data[i]->m_factionId == CGReputationInfo::m_selectedFaction) {
            return i;
        }
    }

    return -1;
}

uint32_t CGReputationInfo::AddFactionHeader(int32_t factionId) {
    FactionRec* faction = g_factionDB.GetRecord(factionId);
    int32_t parent;

    if (faction) {
        parent = faction->m_parentFactionID;

        if (parent) {
            CGReputationInfo::AddFactionHeader(parent);
        }
    } else {
        parent = 0;
    }

    for (uint32_t i = 0; i < CGReputationInfo::m_numFactions; i++) {
        ReputationInfo* entry = CGReputationInfo::m_visibleFactions.m_data[i];

        if (entry->m_isHeader && entry->m_factionId == factionId) {
            return i;
        }
    }

    STORM_ASSERT((m_numFactions + 1) < m_visibleFactions.Count());
    CGReputationInfo::m_visibleFactions.m_data[CGReputationInfo::m_numFactions + 1]->m_factionId = factionId;
    FactionRec* rec = g_factionDB.GetRecord(factionId);
    CGReputationInfo::m_visibleFactions.m_data[CGReputationInfo::m_numFactions + 1]->m_repListId = rec ? rec->m_reputationIndex : -1;
    CGReputationInfo::m_visibleFactions.m_data[CGReputationInfo::m_numFactions + 1]->m_isHeader = 1;
    CGReputationInfo::m_visibleFactions.m_data[++CGReputationInfo::m_numFactions]->m_parent = factionId;
    return CGReputationInfo::AddHeader(factionId, parent);
}

static bool IsFactionPeaceForced(int32_t faction) {
    FactionRec* rec = g_factionDB.GetRecord(faction);

    if (rec && static_cast<uint32_t>(rec->m_reputationIndex) < MAX_REPUTATION_FACTIONS) {
        return (CGReputationInfo::m_factionStandings[rec->m_reputationIndex].m_flags & FACTION_FLAG_PEACE_FORCED) != 0;
    }

    return false;
}

bool CGReputationInfo::IsFactionInactive(uint32_t index) {
    int32_t factionId = index <= CGReputationInfo::m_numFactions ? CGReputationInfo::m_visibleFactions.m_data[index]->m_factionId : 0;
    FactionRec* faction = g_factionDB.GetRecord(factionId);

    if (faction && static_cast<uint32_t>(faction->m_reputationIndex) < MAX_REPUTATION_FACTIONS) {
        return (CGReputationInfo::m_factionStandings[faction->m_reputationIndex].m_flags & FACTION_FLAG_INACTIVE) != 0;
    }

    return false;
}

UNIT_REACTION CGReputationInfo::GetFactionStandingReaction(int32_t faction) {
    FactionRec* rec = g_factionDB.GetRecord(faction);

    if (!rec || static_cast<uint32_t>(rec->m_reputationIndex) >= MAX_REPUTATION_FACTIONS) {
        return UNIT_REACTION_NEUTRAL;
    }

    int32_t standing = CGReputationInfo::m_factionStandings[rec->m_reputationIndex].m_base + CGReputationInfo::m_factionStandings[rec->m_reputationIndex].m_standing;

    if (standing >= 42000) {
        return UNIT_REACTION_EXALTED;
    }

    if (standing >= 21000) {
        return UNIT_REACTION_REVERED;
    }

    if (standing >= 9000) {
        return UNIT_REACTION_HONORED;
    }

    if (standing >= 3000) {
        return UNIT_REACTION_FRIENDLY;
    }

    if (standing >= 0) {
        return UNIT_REACTION_NEUTRAL;
    }

    if (standing >= -3000) {
        return UNIT_REACTION_UNFRIENDLY;
    }

    return standing >= -6000 ? UNIT_REACTION_HOSTILE : UNIT_REACTION_HATED;
}

bool CGReputationInfo::GetForcedReaction(int32_t faction, UNIT_REACTION* reaction) {
    for (uint32_t i = 0; i < CGReputationInfo::m_forcedReactions.m_count; i++) {
        if (faction == CGReputationInfo::m_forcedReactions.m_data[i].m_factionId) {
            *reaction = CGReputationInfo::m_forcedReactions.m_data[i].m_reaction;
            return true;
        }
    }

    return false;
}

bool CGReputationInfo::IsAtWar(int32_t faction) {
    FactionRec* rec = g_factionDB.GetRecord(faction);

    if (rec && static_cast<uint32_t>(rec->m_reputationIndex) < MAX_REPUTATION_FACTIONS) {
        return (CGReputationInfo::m_factionStandings[rec->m_reputationIndex].m_flags & FACTION_FLAG_AT_WAR) != 0;
    }

    return false;
}

int32_t CGReputationInfo::AddVisibleFaction(uint32_t repListId, int32_t announce) {
    for (uint32_t i = 0; i < CGReputationInfo::m_numFactions; i++) {
        if (static_cast<uint32_t>(CGReputationInfo::m_visibleFactions.m_data[i]->m_repListId) == repListId) {
            return 0;
        }
    }

    STORM_ASSERT(m_numFactions < m_visibleFactions.Count());

    if (repListId >= MAX_REPUTATION_FACTIONS || CGReputationInfo::m_numFactions >= CGReputationInfo::m_visibleFactions.Count()) {
        return 0;
    }

    ReputationInfo* entry = CGReputationInfo::m_visibleFactions.m_data[CGReputationInfo::m_numFactions];
    entry->m_repListId = repListId;
    entry->m_factionId = repListId >= MAX_REPUTATION_FACTIONS ? 0 : CGReputationInfo::m_factionStandings[repListId].m_factionId;
    entry->m_isHeader = (CGReputationInfo::m_factionStandings[repListId].m_flags & FACTION_FLAG_HEADER) != 0;

    FactionRec* faction = g_factionDB.GetRecord(entry->m_factionId);
    int32_t parent = faction ? faction->m_parentFactionID : 0;

    if (entry->m_isHeader) {
        CGReputationInfo::AddHeader(entry->m_factionId, parent);
        CGReputationInfo::m_visibleFactions.m_data[CGReputationInfo::m_numFactions]->m_parent = CGReputationInfo::m_visibleFactions.m_data[CGReputationInfo::m_numFactions]->m_factionId;
    } else {
        entry->m_parent = parent;
    }

    if (!CGReputationInfo::m_visibleFactions.m_data[CGReputationInfo::m_numFactions]->m_isHeader || parent >= 0) {
        CGReputationInfo::AddFactionHeader(parent);
    }

    if (faction && announce) {
        int32_t id = faction->m_ID;
        CGChat::LogReactionChanged(id, CGReputationInfo::GetFactionStandingReaction(id));
    }

    CGReputationInfo::m_numFactions++;
    return 1;
}

void CGReputationInfo::SetAtWar(int32_t faction, bool atWar) {
    uint32_t header;

    for (header = 0; header < CGReputationInfo::m_numHeaders; header++) {
        if (CGReputationInfo::m_headers[header]->m_factionId == faction) {
            break;
        }
    }

    if (header < CGReputationInfo::m_numHeaders && static_cast<int32_t>(header) > 0) {
        return;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();
    FactionRec* rec;

    if ((!atWar && GetRepListRepValue(faction) < -3000) || !(rec = g_factionDB.GetRecord(faction))) {
        return;
    }

    uint32_t index = rec->m_reputationIndex;

    if (index >= MAX_REPUTATION_FACTIONS) {
        return;
    }

    if (!atWar && player && (player->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT)) {
        CGGameUI::DisplayError(ERR_NOT_IN_COMBAT);
        return;
    }

    uint8_t flags = CGReputationInfo::m_factionStandings[index].m_flags;
    CGReputationInfo::m_factionStandings[index].m_flags = (!atWar || (flags & FACTION_FLAG_PEACE_FORCED)) ? flags & ~FACTION_FLAG_AT_WAR : flags | FACTION_FLAG_AT_WAR;
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SET_FACTION_AT_WAR));
    msg.Put(index);
    msg.Put(static_cast<uint8_t>(atWar != 0));
    msg.Finalize();
    ClientServices::Send2(&msg);

    if (player) {
        Units::UpdateReaction(player, false);
    }
}

void CGReputationInfo::SetWatchedFaction(int32_t faction) {
    FactionRec* rec = g_factionDB.GetRecord(faction);
    int32_t index = rec ? rec->m_reputationIndex : -1;
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (player && index != player->PlayerData().m_playerFieldWatchedFactionIndex) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SET_WATCHED_FACTION));
        msg.Put(static_cast<uint32_t>(index));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }
}

static BOOL IsPlayerWatchingFaction(int32_t faction) {
    FactionRec* rec = g_factionDB.GetRecord(faction);
    int32_t index = rec ? rec->m_reputationIndex : -1;
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));
    return player && player->PlayerData().m_playerFieldWatchedFactionIndex == index;
}

static bool FactionHasReputationForPlayer(const FactionRec* faction) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return false;
    }

    uint8_t classId = player->Fields().classId;
    uint8_t race = player->Fields().raceID;

    for (uint32_t i = 0; i < NUM_FACTION_REPUTATION_ENTRIES; i++) {
        int32_t raceMask = faction->m_reputationRaceMask[i];
        int32_t classMask = faction->m_reputationClassMask[i];

        if (raceMask) {
            if (!((1 << (race - 1)) & raceMask)) {
                continue;
            }

            if (!classMask) {
                return faction->m_reputationFlags[i] < 0 && faction->m_reputationIndex >= 0;
            }
        } else if (!classMask) {
            continue;
        }

        if ((1 << (classId - 1)) & classMask) {
            return faction->m_reputationFlags[i] < 0 && faction->m_reputationIndex >= 0;
        }
    }

    return false;
}

int CGReputationInfo::QSortFactions(const void* a, const void* b) {
    STORM_ASSERT(a);
    STORM_ASSERT(b);

    const ReputationInfo* left = *static_cast<ReputationInfo* const*>(a);
    const ReputationInfo* right = *static_cast<ReputationInfo* const*>(b);
    uint32_t leftHeader = left->m_headerIndex;
    uint32_t rightHeader = right->m_headerIndex;

    if (leftHeader == rightHeader) {
        if (left->m_isHeader || right->m_isHeader) {
            return left->m_isHeader ? -1 : 1;
        }

        FactionRec* leftRec = g_factionDB.GetRecord(left->m_factionId);
        FactionRec* rightRec = g_factionDB.GetRecord(right->m_factionId);

        if (leftRec && rightRec) {
            return SStrSortUTF8I(leftRec->m_name_lang, rightRec->m_name_lang, STORM_MAX_STR);
        }

        return 0;
    }

    FactionHeader* headerInfo1 = leftHeader > 64 ? nullptr : CGReputationInfo::m_headers[leftHeader];
    STORM_ASSERT(headerInfo1);
    bool leftHidden = !left->m_isHeader && leftHeader < 64 && !(CGReputationInfo::m_collapsedHeaders & (1 << leftHeader));

    if (headerInfo1 && !leftHidden) {
        leftHidden = headerInfo1->m_collapsed || (left->m_isHeader && (!headerInfo1->m_factionId || headerInfo1->m_factionId == -1) && !headerInfo1->m_count);
    }

    FactionHeader* rightParent = rightHeader > 64 ? nullptr : CGReputationInfo::m_headers[rightHeader];
    bool rightHidden = !right->m_isHeader && rightHeader < 64 && !(CGReputationInfo::m_collapsedHeaders & (1 << rightHeader));

    if (rightParent && !rightHidden) {
        rightHidden = rightParent->m_collapsed || (right->m_isHeader && (!rightParent->m_factionId || rightParent->m_factionId == -1) && !rightParent->m_count);
    }

    if (leftHidden) {
        return !rightHidden;
    }

    if (rightHidden) {
        return -1;
    }

    return static_cast<int32_t>(leftHeader) >= static_cast<int32_t>(rightHeader) ? 1 : -1;
}

static bool FactionSortIsHidden(const FactionHeader* header) {
    FactionRec* faction = g_factionDB.GetRecord(header->m_factionId);

    if (!faction) {
        return header->m_count == 0;
    }

    return !FactionHasReputationForPlayer(faction) && !header->m_count;
}

int CGReputationInfo::QSortFactionHeaders(const void* a, const void* b) {
    STORM_ASSERT(a);
    STORM_ASSERT(b);

    FactionHeader* left = *static_cast<FactionHeader* const*>(a);
    FactionHeader* right = *static_cast<FactionHeader* const*>(b);
    bool leftHidden = FactionSortIsHidden(left);
    bool rightHidden = FactionSortIsHidden(right);

    if (leftHidden) {
        return !rightHidden;
    }

    if (rightHidden) {
        return -1;
    }

    int32_t leftParent = left->m_parent;

    if (leftParent && right->m_factionId && leftParent == right->m_factionId) {
        return 1;
    }

    int32_t rightParent = right->m_parent;

    if (rightParent && left->m_factionId && rightParent == left->m_factionId) {
        return -1;
    }

    if (leftParent != rightParent) {
        while (leftParent) {
            int32_t index = GetHeaderIndex(leftParent);
            left = index >= 0 && index <= 64 ? CGReputationInfo::m_headers[index] : nullptr;
            leftParent = left->m_parent;
        }

        while (rightParent) {
            int32_t index = GetHeaderIndex(rightParent);
            right = index >= 0 && index <= 64 ? CGReputationInfo::m_headers[index] : nullptr;
            rightParent = right->m_parent;
        }
    }

    FactionRec* leftRec = g_factionDB.GetRecord(left->m_factionId);
    FactionRec* rightRec = g_factionDB.GetRecord(right->m_factionId);

    if (leftRec) {
        if (rightRec) {
            return SStrSortUTF8I(leftRec->m_name_lang, rightRec->m_name_lang, STORM_MAX_STR);
        }
    } else if (!rightRec) {
        return left->m_factionId < right->m_factionId ? 1 : -1;
    }

    return leftRec == nullptr ? 1 : -1;
}

void CGReputationInfo::SortFactions() {
    for (uint32_t h = 0; h < CGReputationInfo::m_numHeaders; h++) {
        FactionHeader* header = CGReputationInfo::m_headers[h];
        header->m_count = 0;

        for (uint32_t i = 0; i < CGReputationInfo::m_numFactions; i++) {
            ReputationInfo* entry = CGReputationInfo::m_visibleFactions.m_data[i];
            FactionRec* faction = g_factionDB.GetRecord(entry->m_factionId);
            int32_t parent = faction && static_cast<uint32_t>(faction->m_reputationIndex) < MAX_REPUTATION_FACTIONS && (CGReputationInfo::m_factionStandings[faction->m_reputationIndex].m_flags & FACTION_FLAG_INACTIVE) ? -1 : entry->m_parent;

            if (parent == header->m_factionId && !entry->m_isHeader) {
                header->m_count++;
            }
        }
    }

    for (uint32_t i = 0; i < CGReputationInfo::m_numHeaders; i++) {
        for (uint32_t j = 1; j < CGReputationInfo::m_numHeaders; j++) {
            if (i == j) {
                continue;
            }

            FactionHeader* child = CGReputationInfo::m_headers[j];

            if (child->m_parent && CGReputationInfo::m_headers[i]->m_factionId == child->m_parent) {
                CGReputationInfo::m_headers[i]->m_count += child->m_count;
                FactionRec* faction = g_factionDB.GetRecord(CGReputationInfo::m_headers[j]->m_factionId);

                if (FactionHasReputationForPlayer(faction) && CGReputationInfo::m_headers[j]->m_parent != -1) {
                    CGReputationInfo::m_headers[i]->m_count++;
                }
            }
        }
    }

    uint32_t numHeaders = CGReputationInfo::m_numHeaders;
    int32_t* expanded = static_cast<int32_t*>(alloca(sizeof(int32_t) * numHeaders));

    for (uint32_t i = 0; i < CGReputationInfo::m_numHeaders; i++) {
        expanded[i] = CGReputationInfo::m_headers[i]->m_factionId;

        if (i >= 64 || (CGReputationInfo::m_collapsedHeaders & (1 << i))) {
            expanded[i] = -2;
        }
    }

    qsort(CGReputationInfo::m_headers, CGReputationInfo::m_numHeaders, sizeof(CGReputationInfo::m_headers[0]), QSortFactionHeaders);
    uint32_t sortedHeaders = CGReputationInfo::m_numHeaders;
    CGReputationInfo::m_collapsedHeaders = 0xFFFFFFFF;

    for (uint32_t i = 0; i < numHeaders; i++) {
        if (expanded[i] == -2) {
            continue;
        }

        for (uint32_t k = 0; k < CGReputationInfo::m_numHeaders; k++) {
            if (expanded[i] == CGReputationInfo::m_headers[k]->m_factionId) {
                CGReputationInfo::m_collapsedHeaders &= ~(1 << k);
            }
        }
    }

    CGReputationInfo::m_numShownFactions = CGReputationInfo::m_numFactions;

    for (uint32_t i = 0; i < CGReputationInfo::m_numFactions; i++) {
        uint32_t h;

        for (h = 0; h < sortedHeaders; h++) {
            int32_t parent = CGReputationInfo::IsFactionInactive(i) ? -1 : CGReputationInfo::m_visibleFactions.m_data[i]->m_parent;

            if (CGReputationInfo::m_headers[h]->m_factionId == parent) {
                break;
            }
        }

        if (h < sortedHeaders) {
            ReputationInfo* entry = CGReputationInfo::m_visibleFactions.m_data[i];
            entry->m_headerIndex = h;

            if (!entry->m_isHeader && ((h < 64 && !(CGReputationInfo::m_collapsedHeaders & (1 << h))) || CGReputationInfo::m_headers[h]->m_collapsed)) {
                CGReputationInfo::m_numShownFactions--;
            }

            if (CGReputationInfo::m_visibleFactions.m_data[i]->m_isHeader) {
                FactionHeader* header = CGReputationInfo::m_headers[h];
                FactionRec* faction = g_factionDB.GetRecord(header->m_factionId);

                if ((faction ? !FactionHasReputationForPlayer(faction) && !header->m_count : !header->m_count) || CGReputationInfo::m_headers[h]->m_collapsed) {
                    CGReputationInfo::m_numShownFactions--;
                }
            }
        }

        sortedHeaders = CGReputationInfo::m_numHeaders;
    }

    qsort(CGReputationInfo::m_visibleFactions.m_data, CGReputationInfo::m_numFactions, sizeof(CGReputationInfo::m_visibleFactions.m_data[0]), QSortFactions);
    FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_FACTION, nullptr);
}

void CGReputationInfo::SetFactionInactive(int32_t faction, bool inactive) {
    uint32_t header;

    for (header = 0; header < CGReputationInfo::m_numHeaders; header++) {
        if (CGReputationInfo::m_headers[header]->m_factionId == faction) {
            break;
        }
    }

    if (header < CGReputationInfo::m_numHeaders && static_cast<int32_t>(header) > 0) {
        return;
    }

    FactionRec* rec = g_factionDB.GetRecord(faction);

    if (!rec) {
        return;
    }

    uint32_t index = rec->m_reputationIndex;

    if (index >= MAX_REPUTATION_FACTIONS) {
        return;
    }

    if (inactive) {
        CGReputationInfo::m_factionStandings[index].m_flags |= FACTION_FLAG_INACTIVE;
    } else {
        CGReputationInfo::m_factionStandings[index].m_flags &= ~FACTION_FLAG_INACTIVE;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SET_FACTION_INACTIVE));
    msg.Put(index);
    msg.Put(static_cast<uint8_t>(inactive != 0));
    msg.Finalize();
    ClientServices::Send2(&msg);
    CGReputationInfo::SortFactions();
}

void CGReputationInfo::CollapseHeader(uint32_t index, int32_t collapse) {
    if (index >= CGReputationInfo::m_numFactions || !CGReputationInfo::m_visibleFactions.m_data[index]->m_isHeader) {
        CGReputationInfo::m_collapsedHeaders = (collapse != 0) - 1;
        CGReputationInfo::SortFactions();
        return;
    }

    ReputationInfo* entry = CGReputationInfo::m_visibleFactions.m_data[index];
    uint32_t h;

    for (h = 0; h < CGReputationInfo::m_numHeaders; h++) {
        if (CGReputationInfo::m_headers[h]->m_factionId == entry->m_parent) {
            break;
        }
    }

    if (h == CGReputationInfo::m_numHeaders) {
        return;
    }

    if (collapse) {
        CGReputationInfo::m_collapsedHeaders &= ~(1 << h);

        for (uint32_t i = 0; i < CGReputationInfo::m_numHeaders; i++) {
            if (IsHeaderDescendant(i, CGReputationInfo::m_headers[h]->m_factionId)) {
                CGReputationInfo::m_headers[i]->m_collapsed = 1;
            }
        }
    } else {
        CGReputationInfo::m_collapsedHeaders |= 1 << h;

        for (uint32_t i = 0; i < CGReputationInfo::m_numHeaders; i++) {
            if (IsHeaderDescendant(i, CGReputationInfo::m_headers[h]->m_factionId)) {
                CGReputationInfo::m_headers[i]->m_collapsed = 0;
            }
        }
    }

    CGReputationInfo::SortFactions();
}

void CGReputationInfo::EnterWorld() {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return;
    }

    CGReputationInfo::m_factions.InternalClear(0);
    uint8_t race = player->Fields().raceID;
    uint8_t classId = player->Fields().classId;
    CGReputationInfo::m_collapsedHeaders = 0xFFFFFFFF;
    CGReputationInfo::m_numFactions = 0;
    CGReputationInfo::m_numShownFactions = 0;
    CGReputationInfo::m_numHeaders = 0;

    for (int32_t i = g_factionDB.GetNumRecords(); i;) {
        i--;
        FactionRec* faction = g_factionDB.GetRecordByIndex(i);

        if (static_cast<uint32_t>(faction->m_reputationIndex) >= MAX_REPUTATION_FACTIONS) {
            continue;
        }

        if (faction->m_parentFactionID) {
            CGReputationInfo::FACTION* node = CGReputationInfo::m_factions.Ptr(faction->m_parentFactionID, HASHKEY_NONE());

            if (!node) {
                node = CGReputationInfo::m_factions.New(faction->m_parentFactionID, HASHKEY_NONE(), 0, 0);
            }

            const FactionRec* child = faction;
            node->m_children.New(child);
        }

        CGReputationInfo::m_factionStandings[faction->m_reputationIndex].m_factionId = faction->m_ID;

        for (uint32_t k = 0; k < NUM_FACTION_REPUTATION_ENTRIES; k++) {
            int32_t raceMask = faction->m_reputationRaceMask[k];
            int32_t classMask = faction->m_reputationClassMask[k];

            if (raceMask) {
                if (!((1 << (race - 1)) & raceMask)) {
                    continue;
                }

                if (classMask && !((1 << (classId - 1)) & classMask)) {
                    continue;
                }
            } else if (!classMask || !((1 << (classId - 1)) & classMask)) {
                continue;
            }

            CGReputationInfo::m_factionStandings[faction->m_reputationIndex].m_base = faction->m_reputationBase[k];

            if (CGReputationInfo::m_factionStandings[faction->m_reputationIndex].m_flags & FACTION_FLAG_VISIBLE) {
                CGReputationInfo::AddVisibleFaction(faction->m_reputationIndex, 0);
            }
        }
    }

    CGReputationInfo::AddHeader(-1, 0);
    CGReputationInfo::m_visibleFactions.m_data[CGReputationInfo::m_numFactions]->m_repListId = -1;
    CGReputationInfo::m_visibleFactions.m_data[CGReputationInfo::m_numFactions]->m_factionId = -1;
    CGReputationInfo::m_visibleFactions.m_data[CGReputationInfo::m_numFactions]->m_isHeader = 1;
    CGReputationInfo::m_visibleFactions.m_data[CGReputationInfo::m_numFactions++]->m_parent = -1;
    CGReputationInfo::CollapseHeader(CGReputationInfo::m_numFactions - 1, 1);
    CGReputationInfo::SortFactions();
}

int32_t CGReputationInfo::OnInitializeFactions(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    int32_t numFactions;
    msg->Get(reinterpret_cast<uint32_t&>(numFactions));
    STORM_ASSERT(numFactions == MAX_REPUTATION_FACTIONS);

    // A faction takes 5 bytes of the packet. The factions past the last place are read and dropped.
    numFactions = static_cast<int32_t>(msg->clampCount(numFactions < 0 ? 0 : numFactions, 5));

    for (int32_t factionIndex = 0; factionIndex < numFactions; factionIndex++) {
        uint8_t flags;
        msg->Get(flags);
        int32_t standing;
        msg->Get(reinterpret_cast<uint32_t&>(standing));

        if (factionIndex >= MAX_REPUTATION_FACTIONS) {
            continue;
        }

        CGReputationInfo::m_factionStandings[factionIndex].m_flags = flags;

        if (standing != CGReputationInfo::m_factionStandings[factionIndex].m_standing) {
            CGReputationInfo::m_factionStandings[factionIndex].m_standing = standing;
        }
    }

    CGReputationInfo::EnterWorld();
    FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_FACTION, nullptr);
    return 1;
}

bool CGReputationInfo::IsChildFaction(int32_t faction) {
    for (uint32_t i = 0; i < CGReputationInfo::m_numShownFactions; i++) {
        ReputationInfo* entry = CGReputationInfo::m_visibleFactions.m_data[i];

        if (entry->m_factionId == faction && static_cast<int32_t>(entry->m_headerIndex) >= 0) {
            return CGReputationInfo::m_headers[entry->m_headerIndex]->m_parent != 0;
        }
    }

    return false;
}

int32_t CGReputationInfo::Packet_SMSG_SET_FACTION_ATWAR(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t repListId;
    uint8_t flags;
    msg->Get(repListId);
    msg->Get(flags);

    if (repListId >= MAX_REPUTATION_FACTIONS) {
        return 1;
    }

    uint8_t current = CGReputationInfo::m_factionStandings[repListId].m_flags;
    CGReputationInfo::m_factionStandings[repListId].m_flags = (flags & FACTION_FLAG_AT_WAR) ? (current | FACTION_FLAG_AT_WAR) : (current & ~FACTION_FLAG_AT_WAR);
    FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_FACTION, nullptr);

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        Units::UpdateReaction(player, false);
    }

    return 1;
}

int32_t CGReputationInfo::Packet_SMSG_SET_FORCED_REACTIONS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t count;
    msg->Get(count);

    // A forced reaction takes 8 bytes of the packet: a list the packet cannot hold is dropped.
    if (count > msg->clampCount(count, 8)) {
        msg->fail();
        return 1;
    }

    CGReputationInfo::m_forcedReactions.SetCount(count);

    for (uint32_t i = 0; i < count; i++) {
        msg->Get(reinterpret_cast<uint32_t&>(CGReputationInfo::m_forcedReactions.m_data[i].m_factionId));
        uint32_t reaction;
        msg->Get(reaction);

        // A reaction the client does not know is kept as the lowest one.
        if (reaction >= NUM_UNIT_REACTIONS) {
            reaction = 0;
        }

        if (msg->m_read <= msg->m_size) {
            CGReputationInfo::m_forcedReactions.m_data[i].m_reaction = static_cast<UNIT_REACTION>(reaction);
        }
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        Units::UpdateReaction(player, false);
    }

    return 1;
}

int32_t CGReputationInfo::Packet_SMSG_SET_FACTION_VISIBLE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t repListId;
    msg->Get(repListId);

    if (repListId >= MAX_REPUTATION_FACTIONS) {
        return 1;
    }

    uint8_t flags = CGReputationInfo::m_factionStandings[repListId].m_flags;

    if (!(flags & FACTION_FLAG_VISIBLE)) {
        CGReputationInfo::AddVisibleFaction(repListId, 1);
        CGReputationInfo::m_factionStandings[repListId].m_flags = flags | FACTION_FLAG_VISIBLE;
        CGReputationInfo::SortFactions();
    }

    return 1;
}

void CGReputationInfo::InitializeGame() {
    ClientServices::SetMessageHandler(SMSG_INITIALIZE_FACTIONS, OnInitializeFactions, nullptr);
    ClientServices::SetMessageHandler(SMSG_SET_FACTION_AT_WAR, Packet_SMSG_SET_FACTION_ATWAR, nullptr);
    ClientServices::SetMessageHandler(SMSG_SET_FACTION_VISIBLE, Packet_SMSG_SET_FACTION_VISIBLE, nullptr);
    ClientServices::SetMessageHandler(SMSG_SET_FACTION_STANDING, Packet_SMSG_SET_FACTION_STANDING, nullptr);
    ClientServices::SetMessageHandler(SMSG_SET_FORCED_REACTIONS, Packet_SMSG_SET_FORCED_REACTIONS, nullptr);
    CGReputationInfo::m_visibleFactions.SetCount(193);

    for (uint32_t i = 0; i < CGReputationInfo::m_visibleFactions.m_count; i++) {
        CGReputationInfo::m_visibleFactions.m_data[i] = static_cast<ReputationInfo*>(SMemAlloc(sizeof(ReputationInfo), __FILE__, __LINE__, 0));
    }

    for (uint32_t i = 0; i < sizeof(CGReputationInfo::m_headers) / sizeof(CGReputationInfo::m_headers[0]); i++) {
        CGReputationInfo::m_headers[i] = static_cast<FactionHeader*>(SMemAlloc(sizeof(FactionHeader), __FILE__, __LINE__, 0));
    }
}

int32_t CGReputationInfo::Packet_SMSG_SET_FACTION_STANDING(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    bool sort = false;
    bool updateQuests = false;
    bool updateReaction = false;
    bool newlyVisible = false;
    bool improved = false;
    float bonus;
    uint8_t showEffect;
    uint32_t count;
    msg->Get(bonus);
    msg->Get(showEffect);
    msg->Get(count);
    count = msg->clampCount(count, 8);

    for (uint32_t i = 0; i < count; i++) {
        int32_t factionIndex;
        int32_t standing;
        msg->Get(reinterpret_cast<uint32_t&>(factionIndex));
        msg->Get(reinterpret_cast<uint32_t&>(standing));

        // A faction the list has no place for is left out.
        if (static_cast<uint32_t>(factionIndex) >= MAX_REPUTATION_FACTIONS) {
            continue;
        }

        uint8_t flags = CGReputationInfo::m_factionStandings[factionIndex].m_flags;
        int32_t logMode = 0;

        if (flags & FACTION_FLAG_UNKNOWN_40) {
            logMode = (flags & FACTION_FLAG_HIDDEN) ? 2 : 1;
        } else if (i == 0 && !(flags & FACTION_FLAG_HIDDEN)) {
            logMode = 1;
        }

        int32_t factionId = (factionIndex >= 0 && factionIndex < MAX_REPUTATION_FACTIONS) ? CGReputationInfo::m_factionStandings[factionIndex].m_factionId : 0;
        UNIT_REACTION oldReaction = CGReputationInfo::GetFactionStandingReaction(factionId);
        STORM_ASSERT((factionIndex >= 0) && (factionIndex < MAX_REPUTATION_FACTIONS));
        int32_t oldStanding = CGReputationInfo::m_factionStandings[factionIndex].m_standing;

        if (standing != oldStanding) {
            CGReputationInfo::m_factionStandings[factionIndex].m_standing = standing;

            if (logMode) {
                CGChat::LogFactionChanged((factionIndex >= 0 && factionIndex < MAX_REPUTATION_FACTIONS) ? CGReputationInfo::m_factionStandings[factionIndex].m_factionId : 0, standing - oldStanding, logMode == 2, bonus);
            }
        }

        UNIT_REACTION newReaction = CGReputationInfo::GetFactionStandingReaction(factionId);

        if (!(flags & (FACTION_FLAG_VISIBLE | FACTION_FLAG_HIDDEN))) {
            flags |= FACTION_FLAG_VISIBLE;

            if (CGReputationInfo::AddVisibleFaction(factionIndex, 1)) {
                newlyVisible = true;
            }
        }

        if (newReaction < UNIT_REACTION_UNFRIENDLY) {
            flags |= FACTION_FLAG_AT_WAR;
        } else if (newReaction > oldReaction) {
            flags &= ~FACTION_FLAG_AT_WAR;
        }

        uint8_t& storedFlags = CGReputationInfo::m_factionStandings[factionIndex].m_flags;

        if (flags != storedFlags) {
            if ((flags ^ storedFlags) & FACTION_FLAG_AT_WAR) {
                updateReaction = true;
            }

            storedFlags = flags;
            sort = true;
        }

        if (newReaction != oldReaction) {
            if (!(flags & FACTION_FLAG_HIDDEN) && (!(flags & FACTION_FLAG_HEADER) || (flags & FACTION_FLAG_UNKNOWN_80))) {
                if (!newlyVisible) {
                    CGChat::LogReactionChanged(factionId, newReaction);
                }

                if (newReaction > oldReaction) {
                    improved = true;
                }
            }

            updateQuests = true;
            updateReaction = true;
        }
    }

    if (sort) {
        CGReputationInfo::SortFactions();
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (updateQuests) {
        CGQuestLog::Update(0);
    }

    if (updateReaction && player) {
        Units::UpdateReaction(player, false);
    }

    if (improved && showEffect && player) {
        void* memory = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
        CEffect* effect = memory ? new (memory) CEffect() : nullptr;
        WOWGUID guid = player->m_obj->m_guid;
        effect->AddSpecialEffect(SPECIALEFFECT_REPUTATION, guid, CGObject_C::EffectOnceHandler);
        effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME;
        effect->Release();
    }

    if (player && static_cast<int32_t>(player->Fields().unitFieldLevel) >= 10) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_REPUTATION);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_FACTION, nullptr);
    return 1;
}

int32_t GetRepListRepValue(int32_t faction) {
    FactionRec* rec = g_factionDB.GetRecord(faction);

    if (!rec || static_cast<uint32_t>(rec->m_reputationIndex) >= MAX_REPUTATION_FACTIONS) {
        return 0;
    }

    return CGReputationInfo::m_factionStandings[rec->m_reputationIndex].m_base + CGReputationInfo::m_factionStandings[rec->m_reputationIndex].m_standing;
}

int32_t CGReputationInfo::GetFactionInfoHelper(lua_State* L, int32_t faction) {
    FactionRec* rec = g_factionDB.GetRecord(faction);

    if (!rec) {
        uint32_t index = 0;

        while (index < CGReputationInfo::m_numHeaders && CGReputationInfo::m_headers[index]->m_factionId != faction) {
            index++;
        }

        if (index < CGReputationInfo::m_numHeaders && index < 64) {
            const char* text = nullptr;

            if (CGReputationInfo::m_headers[index]->m_factionId == -1) {
                text = FrameScript_GetText("FACTION_INACTIVE", -1, GENDER_NOT_APPLICABLE);
            } else if (!CGReputationInfo::m_headers[index]->m_factionId) {
                text = FrameScript_GetText("FACTION_OTHER", -1, GENDER_NOT_APPLICABLE);
            }

            if (text) {
                lua_pushstring(L, text);
                lua_pushstring(L, "");
                lua_pushnumber(L, 1.0);
                lua_pushnumber(L, 0.0);
                lua_pushnumber(L, 0.0);
                lua_pushnumber(L, 0.0);
                lua_pushnil(L);
                lua_pushnil(L);
                lua_pushnumber(L, 1.0);

                if (CGReputationInfo::m_collapsedHeaders & (1 << index)) {
                    lua_pushnil(L);
                } else {
                    lua_pushnumber(L, 1.0);
                }

                lua_pushnil(L);
                lua_pushnil(L);
                lua_pushnil(L);
                return 13;
            }
        }

        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushnumber(L, 1.0);
        lua_pushnumber(L, 0.0);
        lua_pushnumber(L, 0.0);
        lua_pushnumber(L, 0.0);
        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushnil(L);
        return 13;
    }

    lua_pushstring(L, rec->m_name_lang);
    lua_pushstring(L, rec->m_description);
    UNIT_REACTION reaction = CGReputationInfo::GetFactionStandingReaction(faction);
    lua_pushnumber(L, reaction + 1);
    int32_t max = CGReputationInfo::m_reactionThresholds[reaction + 1];
    int32_t value = GetRepListRepValue(faction);
    int32_t min = CGReputationInfo::m_reactionThresholds[reaction];
    STORM_ASSERT((value >= min) && (value <= max));
    lua_pushnumber(L, min);
    lua_pushnumber(L, max);
    lua_pushnumber(L, value);

    if (CGReputationInfo::IsAtWar(faction)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    if (value < -3000 || IsFactionPeaceForced(faction)) {
        lua_pushnil(L);
    } else {
        lua_pushnumber(L, 1.0);
    }

    uint32_t index = 0;

    while (index < CGReputationInfo::m_numHeaders && CGReputationInfo::m_headers[index]->m_factionId != faction) {
        index++;
    }

    if (index < CGReputationInfo::m_numHeaders) {
        lua_pushnumber(L, 1.0);

        if (index >= 64 || (CGReputationInfo::m_collapsedHeaders & (1 << index))) {
            lua_pushnil(L);
        } else {
            lua_pushnumber(L, 1.0);
        }

        if (FactionHasReputationForPlayer(rec)) {
            lua_pushnumber(L, 1.0);
        } else {
            lua_pushnil(L);
        }
    } else {
        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushnil(L);
    }

    if (IsPlayerWatchingFaction(faction)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    if (IsChildFaction(faction)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 13;
}

void CGReputationInfo::ShutdownGame() {
    CGReputationInfo::m_numFactions = 0;
    CGReputationInfo::m_numShownFactions = 0;
    CGReputationInfo::m_numHeaders = 0;
    CGReputationInfo::m_selectedFaction = 0;
    ClientServices::ClearMessageHandler(SMSG_INITIALIZE_FACTIONS);
    ClientServices::ClearMessageHandler(SMSG_SET_FACTION_AT_WAR);
    ClientServices::ClearMessageHandler(SMSG_SET_FACTION_VISIBLE);
    ClientServices::ClearMessageHandler(SMSG_SET_FACTION_STANDING);
    ClientServices::ClearMessageHandler(SMSG_SET_FORCED_REACTIONS);

    for (uint32_t i = 0; i < CGReputationInfo::m_visibleFactions.m_count; i++) {
        delete CGReputationInfo::m_visibleFactions.m_data[i];
        CGReputationInfo::m_visibleFactions.m_data[i] = nullptr;
    }

    for (uint32_t i = 0; i < 64; i++) {
        delete CGReputationInfo::m_headers[i];
        CGReputationInfo::m_headers[i] = nullptr;
    }

    CGReputationInfo::m_forcedReactions.m_count = 0;
    memset(CGReputationInfo::m_factionStandings, 0, sizeof(CGReputationInfo::m_factionStandings));
}

TSGrowableArray<const FactionRec*>* CGReputationInfo::GetFactionChildren(int32_t faction) {
    CGReputationInfo::FACTION* node = CGReputationInfo::m_factions.Ptr(faction, HASHKEY_NONE());
    return node ? &node->m_children : nullptr;
}

void CGReputationInfo::LeaveWorld() {
    CGReputationInfo::m_forcedReactions.m_count = 0;
    CGReputationInfo::m_factions.InternalClear(0);
}

static int32_t Script_CollapseAllFactionHeaders(lua_State* L) {
    CGReputationInfo::CollapseHeader(CGReputationInfo::GetNumFactions(), 1);
    return 0;
}

static int32_t Script_ExpandAllFactionHeaders(lua_State* L) {
    CGReputationInfo::CollapseHeader(CGReputationInfo::GetNumFactions(), 0);
    return 0;
}

static int32_t Script_GetNumFactions(lua_State* L) {
    lua_pushnumber(L, CGReputationInfo::GetNumShownFactions());
    return 1;
}

static int32_t Script_CollapseFactionHeader(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: CollapseFactionHeader(index)");
        return 0;
    }

    CGReputationInfo::CollapseHeader(static_cast<uint32_t>(lua_tonumber(L, 1)) - 1, 1);
    return 0;
}

static int32_t Script_ExpandFactionHeader(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: ExpandFactionHeader(index)");
        return 0;
    }

    CGReputationInfo::CollapseHeader(static_cast<uint32_t>(lua_tonumber(L, 1)) - 1, 0);
    return 0;
}

static int32_t Script_IsFactionInactive(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: IsFactionInactive(index)");
        return 0;
    }

    if (CGReputationInfo::IsFactionInactive(static_cast<uint32_t>(lua_tonumber(L, 1)) - 1)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SetSelectedFaction(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SetSelectedFaction(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;

    CGReputationInfo::SetSelectedFactionIndex(index);

    return 0;
}

static int32_t Script_GetSelectedFaction(lua_State* L) {
    lua_pushnumber(L, CGReputationInfo::GetSelectedFactionIndex() + 1);
    return 1;
}

static int32_t Script_GetFactionInfo(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetFactionInfo(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;
    int32_t faction = index <= CGReputationInfo::GetNumFactions() ? CGReputationInfo::GetVisibleFactionID(index) : 0;
    return CGReputationInfo::GetFactionInfoHelper(L, faction);
}

static int32_t Script_GetFactionInfoByID(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetFactionInfoByID(id)");
        return 0;
    }

    return CGReputationInfo::GetFactionInfoHelper(L, static_cast<int32_t>(lua_tonumber(L, 1)));
}

static int32_t Script_GetWatchedFactionInfo(lua_State* L) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));
    FactionRec* rec = nullptr;
    int32_t faction = 0;

    if (player) {
        uint32_t index = player->PlayerData().m_playerFieldWatchedFactionIndex;
        faction = index >= MAX_REPUTATION_FACTIONS ? 0 : CGReputationInfo::m_factionStandings[index].m_factionId;
        rec = g_factionDB.GetRecord(faction);
    }

    if (!rec) {
        lua_pushnil(L);
        lua_pushnumber(L, 0.0);
        lua_pushnumber(L, 0.0);
        lua_pushnumber(L, 0.0);
        lua_pushnumber(L, 0.0);
        return 5;
    }

    lua_pushstring(L, rec->m_name_lang);
    UNIT_REACTION reaction = CGReputationInfo::GetFactionStandingReaction(faction);
    lua_pushnumber(L, reaction + 1);
    int32_t max = CGReputationInfo::m_reactionThresholds[reaction + 1];
    int32_t value = GetRepListRepValue(faction);
    int32_t min = CGReputationInfo::m_reactionThresholds[reaction];
    STORM_ASSERT((value >= min) && (value <= max));
    lua_pushnumber(L, min);
    lua_pushnumber(L, max);
    lua_pushnumber(L, value);
    return 5;
}

static int32_t Script_FactionToggleAtWar(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: FactionToggleAtWar(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;

    if (index <= CGReputationInfo::GetNumFactions() && CGReputationInfo::GetVisibleFactionID(index)) {
        int32_t faction = CGReputationInfo::GetVisibleFactionID(index);
        CGReputationInfo::SetAtWar(faction, !CGReputationInfo::IsAtWar(faction));
    }

    return 0;
}

static int32_t Script_SetWatchedFactionIndex(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SetWatchedFactionIndex(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;

    if (index <= CGReputationInfo::GetNumFactions()) {
        CGReputationInfo::SetWatchedFaction(CGReputationInfo::GetVisibleFactionID(index));
    } else {
        CGReputationInfo::SetWatchedFaction(0);
    }

    return 0;
}

static int32_t Script_SetFactionInactive(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SetFactionInactive(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;

    if (index <= CGReputationInfo::GetNumFactions()) {
        int32_t faction = CGReputationInfo::GetVisibleFactionID(index);

        if (faction) {
            CGReputationInfo::SetFactionInactive(faction, true);
        }
    }

    return 0;
}

static int32_t Script_SetFactionActive(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SetFactionActive(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;

    if (index <= CGReputationInfo::GetNumFactions()) {
        int32_t faction = CGReputationInfo::GetVisibleFactionID(index);

        if (faction) {
            CGReputationInfo::SetFactionInactive(faction, false);
        }
    }

    return 0;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "GetNumFactions", &Script_GetNumFactions },
    { "GetFactionInfo", &Script_GetFactionInfo },
    { "GetFactionInfoByID", &Script_GetFactionInfoByID },
    { "GetWatchedFactionInfo", &Script_GetWatchedFactionInfo },
    { "SetWatchedFactionIndex", &Script_SetWatchedFactionIndex },
    { "FactionToggleAtWar", &Script_FactionToggleAtWar },
    { "CollapseFactionHeader", &Script_CollapseFactionHeader },
    { "CollapseAllFactionHeaders", &Script_CollapseAllFactionHeaders },
    { "SetFactionInactive", &Script_SetFactionInactive },
    { "SetFactionActive", &Script_SetFactionActive },
    { "IsFactionInactive", &Script_IsFactionInactive },
    { "ExpandFactionHeader", &Script_ExpandFactionHeader },
    { "ExpandAllFactionHeaders", &Script_ExpandAllFactionHeaders },
    { "SetSelectedFaction", &Script_SetSelectedFaction },
    { "GetSelectedFaction", &Script_GetSelectedFaction },
};

void ReputationInfoRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void ReputationInfoUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
