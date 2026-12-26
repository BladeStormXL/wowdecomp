#include "game/data/cache/DBCacheInstances.h"
#include <cstring>
#include "engine/base/CDataStore.h"
#include "engine/storm/storm.h"
#include "game/data/names/NameCache.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/cache/GameObjectStats_C.h"
#include "game/data/names/PetNameCache.h"
#include "game/network/warden/WardenClient.h"
#include "game/network/Types.h"
#include "game/data/cache/ArenaTeamCache.h"
#include "game/data/cache/CGPetition.h"
#include "game/data/cache/DanceCache.h"
#include "game/data/cache/ItemNameCache.h"
#include "game/data/cache/ItemStats.h"
#include "game/data/cache/ItemTextCache.h"
#include "game/data/cache/NPCText.h"
#include "game/data/cache/GuildStats.h"
#include "game/entities/objects/Object_C.h"
#include "game/data/cache/PageTextCache.h"
#include "game/data/cache/QuestCache.h"
#include "game/entities/objects/WGUID.h"
#include "game/ui/framework/GameUI.h"
#include "game/network/client-services/ClientServices.h"
#include "game/data/dbc/DBClient.h"

DBCache<CreatureStats_C, int32_t, HASHKEY_INT> g_creatureDBCache('WMOB', "creaturecache.wdb", CMSG_QUERY_CREATURE, 0, true, true, 0);

DBCache<GameObjectStats_C, int32_t, HASHKEY_INT> g_gameObjectDBCache('WGOB', "gameobjectcache.wdb", CMSG_QUERY_GAME_OBJECT, 0, true, true, 0);

DBCache<ItemNameCache_C, int32_t, HASHKEY_INT> g_itemNameDBCache('WNDB', "itemnamecache.wdb", CMSG_ITEM_NAME_QUERY, 0, true, true, 0);

DBCache<ItemStats_C, int32_t, HASHKEY_INT> g_itemDBCache('WIDB', "itemcache.wdb", CMSG_ITEM_QUERY_SINGLE, CMSG_ITEM_QUERY_MULTIPLE, false, true, 512);

DBCache<NPCText, int32_t, HASHKEY_INT> g_npcTextDBCache('WNPC', "npccache.wdb", CMSG_QUERY_NPC_TEXT, 0, true, true, 0);

DBCache<NameCache, uint64_t, CHashKeyGUID> g_nameDBCache('WNAM', "namecache.wdb", CMSG_NAME_QUERY, 0, false, false, 256);

DBCache<GuildStats_C, int32_t, HASHKEY_INT> g_guildInfoCache('WGLD', "guildcache.wdb", CMSG_QUERY_GUILD_INFO, 0, false, false, 0);

DBCache<QuestCache, int32_t, HASHKEY_INT> g_questDBCache('WQST', "questcache.wdb", CMSG_QUERY_QUEST_INFO, 0, false, true, 0);

DBCache<PageTextCache_C, int32_t, HASHKEY_INT> g_pageTextCache('WPTX', "pagetextcache.wdb", CMSG_QUERY_PAGE_TEXT, 0, true, true, 0);

DBCache<PetNameCache, int32_t, HASHKEY_INT> g_petNameCache('WPNM', "petnamecache.wdb", CMSG_QUERY_PET_NAME, 0, true, false, 0);

DBCache<CGPetition, int32_t, HASHKEY_INT> g_petitionCache('WPTN', "petitioncache.wdb", CMSG_PETITION_QUERY, 0, true, false, 0);

DBCache<ItemTextCache_C, uint64_t, CHashKeyGUID> g_itemTextDBCache('WITX', "itemtextcache.wdb", CMSG_ITEM_TEXT_QUERY, 0, false, true, 0);

DBCache<WardenCachedModule, CWardenKey, CWardenKey> g_wardenCache('WRDN', "wowcache.wdb", 0, 0, true, true, 0);

DBCache<ArenaTeamCache, int32_t, HASHKEY_INT> g_arenaTeamCache('WATM', "arenateamcache.wdb", CMSG_ARENA_TEAM_QUERY, 0, false, false, 0);

DBCache<DanceCache, int32_t, HASHKEY_INT> g_danceCache('WDAN', "dancecache.wdb", CMSG_DANCE_QUERY, 0, false, false, 0);

static void LoadDBCaches() {
    g_creatureDBCache.Load();
    g_gameObjectDBCache.Load();
    g_itemDBCache.Load();
    g_itemNameDBCache.Load();
    g_npcTextDBCache.Load();
    g_nameDBCache.Load();
    g_guildInfoCache.Load();
    g_questDBCache.Load();
    g_pageTextCache.Load();
    g_petNameCache.Load();
    g_petitionCache.Load();
    g_itemTextDBCache.Load();
    g_wardenCache.Load();
    g_arenaTeamCache.Load();
    g_danceCache.Load();
}

static int32_t ReceiveCreature(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    g_creatureDBCache.AddItems(msg, true);

    return 1;
}

static int32_t ReceiveGameObject(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    g_gameObjectDBCache.AddItems(msg, true);

    return 1;
}

static int32_t ReceiveItemName(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    g_itemNameDBCache.AddItems(msg, true);

    return 1;
}

static int32_t ReceiveMultipleItems(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    g_itemDBCache.AddItems(msg, false);

    return 1;
}

static int32_t ReceiveNPCText(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    g_npcTextDBCache.AddItems(msg, true);

    return 1;
}

static int32_t ReceiveQuest(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    QuestCache quest;
    quest.Unpack(msg);

    if (quest.m_name[0]) {
        g_questDBCache.AddItem(&quest, quest.m_id);
    } else {
        g_questDBCache.DenyItem(quest.m_id);
    }

    return 1;
}

static int32_t ReceivePageText(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    g_pageTextCache.AddItems(msg, true);

    return 1;
}

static int32_t ReceivePetName(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    PetNameCache petName;
    msg->Get(petName.m_petNumber);
    msg->GetString(petName.m_name, sizeof(petName.m_name));
    msg->Get(petName.m_timestamp);

    uint8_t hasDeclinedNames;
    msg->Get(hasDeclinedNames);

    if (hasDeclinedNames) {
        petName.m_declinedNames = new (__FILE__, __LINE__) PetNameCache::DeclinedNames;

        for (uint32_t i = 0; i < sizeof(petName.m_declinedNames->m_names) / sizeof(petName.m_declinedNames->m_names[0]); i++) {
            msg->GetString(petName.m_declinedNames->m_names[i], sizeof(petName.m_declinedNames->m_names[i]));
        }
    }

    if (petName.m_name[0]) {
        g_petNameCache.AddItem(&petName, petName.m_petNumber);
    } else {
        g_petNameCache.DenyItem(petName.m_petNumber);
    }

    return 1;
}

static int32_t ReceivePetition(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGPetition petition;
    petition.Unpack(msg);

    if (petition.m_id > 0) {
        g_petitionCache.AddItem(&petition, petition.m_id);
    } else {
        g_petitionCache.DenyItem(-petition.m_id);
    }

    return 1;
}

static int32_t ReceiveInvalidatePlayer(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);

    if (guid.IsGuild()) {
        g_guildInfoCache.Invalidate(static_cast<int32_t>(guid.m_guid));
    } else {
        g_nameDBCache.Invalidate(guid.m_guid);
        CGGameUI::InvalidatePlayer(guid);
    }

    return 1;
}

static int32_t ReceiveArenaTeam(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    ArenaTeamCache arenaTeam;
    arenaTeam.Unpack(msg);

    if (arenaTeam.m_name[0]) {
        g_arenaTeamCache.AddItem(&arenaTeam, arenaTeam.m_id);
    } else {
        g_arenaTeamCache.DenyItem(arenaTeam.m_id);
    }

    return 1;
}

static int32_t ReceiveSingleItem(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    g_itemDBCache.AddItems(msg, true);

    return 1;
}

static int32_t ReceiveInvalidateDance(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t danceID;
    msg->Get(danceID);
    g_danceCache.Invalidate(danceID);

    return 1;
}

void SetClientCacheVersion(uint32_t version) {
    g_creatureDBCache.VerifyAndUpdateVersion(version);
    g_creatureDBCache.VerifyAndUpdateVersion(version);
    g_gameObjectDBCache.VerifyAndUpdateVersion(version);
    g_itemDBCache.VerifyAndUpdateVersion(version);
    g_itemNameDBCache.VerifyAndUpdateVersion(version);
    g_npcTextDBCache.VerifyAndUpdateVersion(version);
    g_nameDBCache.VerifyAndUpdateVersion(version);
    g_guildInfoCache.VerifyAndUpdateVersion(version);
    g_questDBCache.VerifyAndUpdateVersion(version);
    g_pageTextCache.VerifyAndUpdateVersion(version);
    g_petNameCache.VerifyAndUpdateVersion(version);
    g_petitionCache.VerifyAndUpdateVersion(version);
    g_itemTextDBCache.VerifyAndUpdateVersion(version);
    g_wardenCache.VerifyAndUpdateVersion(version);
    g_arenaTeamCache.VerifyAndUpdateVersion(version);
    g_danceCache.VerifyAndUpdateVersion(version);
}

static int32_t ReceiveName(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    NameCache name;
    SmartGUID guid;
    *msg >> guid;
    name.m_guid.m_guid = guid.m_guid;

    uint8_t result;
    msg->Get(result);

    switch (result) {
        case NameCache::QUERY_RESULT_OK: {
            msg->GetString(name.m_name, sizeof(name.m_name));
            msg->GetString(name.m_realmName, sizeof(name.m_realmName));

            uint8_t race;
            uint8_t sex;
            uint8_t classID;
            msg->Get(race);
            msg->Get(sex);
            msg->Get(classID);
            name.m_race = race;
            name.m_sex = sex;
            name.m_class = classID;

            uint8_t hasDeclinedNames;
            msg->Get(hasDeclinedNames);

            if (hasDeclinedNames) {
                name.m_declinedNames = new (__FILE__, __LINE__) NameCache::DeclinedNames;

                for (uint32_t i = 0; i < sizeof(name.m_declinedNames->m_names) / sizeof(name.m_declinedNames->m_names[0]); i++) {
                    msg->GetString(name.m_declinedNames->m_names[i], sizeof(name.m_declinedNames->m_names[i]));
                }
            }

            g_nameDBCache.AddItem(&name, name.m_guid.m_guid);

            if (name.m_guid.GetGlobalType() == WOWGUID_TYPE_UNKNOWN_1FD) {
                g_nameDBCache.SetTemporary(name.m_guid.m_guid);
            }

            break;
        }

        case NameCache::QUERY_RESULT_RETRY:
            g_nameDBCache.RetryItem(name.m_guid.m_guid);
            break;

        case NameCache::QUERY_RESULT_PLACEHOLDER:
            SStrCopy(name.m_name, "?", sizeof(name.m_name));
            memset(name.m_realmName, 0, sizeof(name.m_realmName));
            name.m_race = 0;
            name.m_sex = 0;
            name.m_class = 0;
            name.m_declinedNames = nullptr;
            g_nameDBCache.AddItem(&name, name.m_guid.m_guid);
            g_nameDBCache.SetTemporary(name.m_guid.m_guid);
            break;

        default:
            g_nameDBCache.DenyItem(name.m_guid.m_guid);
            break;
    }

    return 1;
}

static int32_t ReceiveGuildInfo(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    GuildStats_C guild;
    guild.Unpack(msg);

    if (guild.m_name[0]) {
        g_guildInfoCache.AddItem(&guild, guild.m_id);
    } else {
        g_guildInfoCache.DenyItem(guild.m_id);
    }

    return 1;
}

static int32_t ReceiveItemText(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    ItemTextCache_C itemText;

    uint8_t result;
    msg->Get(result);

    if (!result) {
        WOWGUID itemGuid;
        msg->Get(itemGuid.m_guid);
        msg->GetString(itemText.m_text, sizeof(itemText.m_text));
        g_itemTextDBCache.AddItem(&itemText, itemGuid.m_guid);
    }

    return 1;
}

static int32_t ReceiveDance(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    DanceCache dance;
    dance.Unpack(msg);

    if (dance.m_id & DanceCache::ID_DENIED_FLAG) {
        g_danceCache.DenyItem(dance.m_id & ~DanceCache::ID_DENIED_FLAG);
    } else {
        g_danceCache.AddItem(&dance, dance.m_id);
    }

    return 1;
}

void DBCache_Initialize() {
    LoadDBCaches();
}

void DBCache_Destroy() {
    g_creatureDBCache.Destroy();
    g_gameObjectDBCache.Destroy();
    g_itemDBCache.Destroy();
    g_itemNameDBCache.Destroy();
    g_npcTextDBCache.Destroy();
    g_nameDBCache.Destroy();
    g_guildInfoCache.Destroy();
    g_questDBCache.Destroy();
    g_pageTextCache.Destroy();
    g_petNameCache.Destroy();
    g_petitionCache.Destroy();
    g_itemTextDBCache.Destroy();
    g_wardenCache.Destroy();
    g_arenaTeamCache.Destroy();
    g_danceCache.Destroy();
}

void DBCache_ClearHandlers() {
    ClientServices::ClearMessageHandler(SMSG_QUERY_CREATURE_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_QUERY_GAME_OBJECT_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_ITEM_NAME_QUERY_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_ITEM_QUERY_SINGLE_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_ITEM_QUERY_MULTIPLE_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_QUERY_NPC_TEXT_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_QUERY_PLAYER_NAME_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_QUERY_GUILD_INFO_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_QUERY_QUEST_INFO_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_QUERY_PAGE_TEXT_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_QUERY_PET_NAME_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_PETITION_QUERY_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_QUERY_ITEM_TEXT_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_INVALIDATE_PLAYER);
    ClientServices::ClearMessageHandler(SMSG_ARENA_TEAM_QUERY_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_CHEAT_DUMP_ITEMS_DEBUG_ONLY_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_INVALIDATE_DANCE);
    ClientServices::ClearMessageHandler(SMSG_DANCE_QUERY_RESPONSE);
}

void DBCache_RegisterHandlers() {
    ClientServices::SetMessageHandler(SMSG_QUERY_CREATURE_RESPONSE, ReceiveCreature, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUERY_GAME_OBJECT_RESPONSE, ReceiveGameObject, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_NAME_QUERY_RESPONSE, ReceiveItemName, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_QUERY_SINGLE_RESPONSE, ReceiveSingleItem, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_QUERY_MULTIPLE_RESPONSE, ReceiveMultipleItems, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUERY_NPC_TEXT_RESPONSE, ReceiveNPCText, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUERY_PLAYER_NAME_RESPONSE, ReceiveName, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUERY_GUILD_INFO_RESPONSE, ReceiveGuildInfo, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUERY_QUEST_INFO_RESPONSE, ReceiveQuest, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUERY_PAGE_TEXT_RESPONSE, ReceivePageText, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUERY_PET_NAME_RESPONSE, ReceivePetName, nullptr);
    ClientServices::SetMessageHandler(SMSG_PETITION_QUERY_RESPONSE, ReceivePetition, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUERY_ITEM_TEXT_RESPONSE, ReceiveItemText, nullptr);
    ClientServices::SetMessageHandler(SMSG_INVALIDATE_PLAYER, ReceiveInvalidatePlayer, nullptr);
    ClientServices::SetMessageHandler(SMSG_ARENA_TEAM_QUERY_RESPONSE, ReceiveArenaTeam, nullptr);
    ClientServices::SetMessageHandler(SMSG_CHEAT_DUMP_ITEMS_DEBUG_ONLY_RESPONSE, ReceiveSingleItem, nullptr);
    ClientServices::SetMessageHandler(SMSG_INVALIDATE_DANCE, ReceiveInvalidateDance, nullptr);
    ClientServices::SetMessageHandler(SMSG_DANCE_QUERY_RESPONSE, ReceiveDance, nullptr);
}

void DBCache_ClearTemporaryCaches() {
    if (!g_creatureDBCache.IsEnabled()) {
        g_creatureDBCache.Clear();
    }

    if (!g_gameObjectDBCache.IsEnabled()) {
        g_gameObjectDBCache.Clear();
    }

    if (!g_itemDBCache.IsEnabled()) {
        g_itemDBCache.Clear();
    }

    if (!g_itemNameDBCache.IsEnabled()) {
        g_itemNameDBCache.Clear();
    }

    if (!g_npcTextDBCache.IsEnabled()) {
        g_npcTextDBCache.Clear();
    }

    if (!g_nameDBCache.IsEnabled()) {
        g_nameDBCache.Clear();
    }

    if (!g_guildInfoCache.IsEnabled()) {
        g_guildInfoCache.Clear();
    }

    if (!g_questDBCache.IsEnabled()) {
        g_questDBCache.Clear();
    }

    if (!g_pageTextCache.IsEnabled()) {
        g_pageTextCache.Clear();
    }

    if (!g_petNameCache.IsEnabled()) {
        g_petNameCache.Clear();
    }

    if (!g_petitionCache.IsEnabled()) {
        g_petitionCache.Clear();
    }

    if (!g_itemTextDBCache.IsEnabled()) {
        g_itemTextDBCache.Clear();
    }

    if (!g_wardenCache.IsEnabled()) {
        g_wardenCache.Clear();
    }

    if (!g_arenaTeamCache.IsEnabled()) {
        g_arenaTeamCache.Clear();
    }

    if (!g_danceCache.IsEnabled()) {
        g_danceCache.Clear();
    }
}

template <>
DBCache<NameCache, uint64_t, CHashKeyGUID>::REVERSEENTRY* DBCache<NameCache, uint64_t, CHashKeyGUID>::FindReverseEntry(const char* name) {
    return this->m_reverse.Ptr(name);
}

template <>
NameCache* DBCache<NameCache, uint64_t, CHashKeyGUID>::GetRecordByName(const char* name) {
    STORM_ASSERT(this->m_created);
    REVERSEENTRY* entry = this->FindReverseEntry(name);
    return entry ? entry->m_record : nullptr;
}

template <>
DBCache<PetNameCache, int32_t, HASHKEY_INT>::REVERSEENTRY* DBCache<PetNameCache, int32_t, HASHKEY_INT>::FindReverseEntry(const char* name) {
    return this->m_reverse.Ptr(name);
}

template <>
PetNameCache* DBCache<PetNameCache, int32_t, HASHKEY_INT>::GetRecordByName(const char* name) {
    STORM_ASSERT(this->m_created);
    REVERSEENTRY* entry = this->FindReverseEntry(name);
    return entry ? entry->m_record : nullptr;
}

template <>
void DBCache<NameCache, uint64_t, CHashKeyGUID>::RemoveReverseEntry(const char* name) {
    REVERSEENTRY* entry = this->FindReverseEntry(name);

    if (!entry) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    this->m_reverse.Delete(entry);
}

template <>
void DBCache<NameCache, uint64_t, CHashKeyGUID>::ItemAdded(NameCache* item) {
    if (this->FindReverseEntry(item->m_name)) {
        return;
    }

    REVERSEENTRY* entry = this->m_reverse.New(item->m_name, 0, 0);
    entry->m_record = item;
}

template <>
void DBCache<NameCache, uint64_t, CHashKeyGUID>::Invalidate(uint64_t key) {
    DBCACHEHASH* hash = this->m_entries.Ptr(DBCacheHashKey(key), key);

    if (!hash) {
        return;
    }

    if (!hash->m_loaded) {
        this->DenyItem(key);
    } else if (hash->m_cbInUse) {
        hash->m_invalidatePending = true;
    } else {
        this->RemoveReverseEntry(hash->m_record.m_name);
        this->m_entries.Delete(hash);
    }
}

template <>
void DBCache<NameCache, uint64_t, CHashKeyGUID>::AddItem(NameCache* item, uint64_t key) {
    DBCACHEHASH* hash = this->m_entries.Ptr(DBCacheHashKey(key), key);

    if (!hash) {
        hash = this->m_entries.New(DBCacheHashKey(key), key, 0, 0);
    }

    hash->m_cbInUse = true;
    hash->m_record.Copy(*item);
    hash->m_loaded = true;
    hash->m_id = key;
    this->ItemAdded(&hash->m_record);

    for (DBCACHECALLBACK* node = hash->m_callbacks.Head(); node;) {
        DBCACHECALLBACK* next = hash->m_callbacks.Next(node);
        node->m_callback(static_cast<int32_t>(key), node->m_guid, node->m_param, true);
        node = next;
    }

    hash->m_callbacks.Clear();
    bool invalidate = hash->m_invalidatePending;
    hash->m_cbInUse = false;

    if (invalidate) {
        this->Invalidate(key);
    }
}

void DBCache_Idle() {
    g_creatureDBCache.Idle();
    g_gameObjectDBCache.Idle();
    g_itemDBCache.Idle();
    g_itemNameDBCache.Idle();
    g_npcTextDBCache.Idle();
    g_nameDBCache.Idle();
    g_guildInfoCache.Idle();
    g_questDBCache.Idle();
    g_pageTextCache.Idle();
    g_petNameCache.Idle();
    g_petitionCache.Idle();
    g_itemTextDBCache.Idle();
    g_wardenCache.Idle();
    g_arenaTeamCache.Idle();
}

void DBCache_ClearPending() {
    g_creatureDBCache.ClearPending();
    g_gameObjectDBCache.ClearPending();
    g_itemDBCache.ClearPending();
    g_itemNameDBCache.ClearPending();
    g_npcTextDBCache.ClearPending();
    g_nameDBCache.ClearPending();
    g_guildInfoCache.ClearPending();
    g_questDBCache.ClearPending();
    g_pageTextCache.ClearPending();
    g_petNameCache.ClearPending();
    g_petitionCache.ClearPending();
    g_itemTextDBCache.ClearPending();
    g_arenaTeamCache.ClearPending();
    g_danceCache.ClearPending();
}
