#ifndef WOW_SOURCE_UI_COMMENTATORFRAME_H
#define WOW_SOURCE_UI_COMMENTATORFRAME_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "game/entities/objects/WGUID.h"
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "game/network/Types.h"

class CDataStore;
struct lua_State;

class CGPlayer_C;

struct CommentatorInstanceKey {
    uint32_t unk_0000;
    uint32_t unk_0004;
    uint32_t unk_0008;

    CommentatorInstanceKey();
    void Write(CDataStore* msg) const;
    void Read(CDataStore* msg);
};

inline CommentatorInstanceKey::CommentatorInstanceKey() {
    this->unk_0000 = 0;
    this->unk_0004 = 13;
    this->unk_0008 = 0;
}

class CGCommentator {
    public:
    // Teams per instance and players listed per team (inferred names).
    static const int32_t NUM_TEAMS = 2;
    static const int32_t MAX_TEAM_PLAYERS = 5;

    struct PlayerInfo {
        WOWGUID m_guid;
        uint32_t unk_0008;
        uint32_t unk_000C;
        uint32_t unk_0010;
        uint32_t unk_0014;
        uint32_t m_faction;
        CommentatorInstanceKey m_key;
        uint32_t unk_0028;
        uint32_t unk_002C;
        uint32_t unk_0030;
        uint32_t unk_0034;
        uint32_t unk_0038;
        uint32_t unk_003C;
        char m_name[48];
        uint8_t unk_0070;
        uint8_t unk_0071;
        uint8_t unk_0072;
    };

    struct InstanceInfo {
        WOWGUID m_guid;
        uint32_t m_mapID;
        CommentatorInstanceKey m_key;
        uint32_t unk_0018;
        uint32_t m_numPlayers[NUM_TEAMS];
        uint32_t unused_0024;
        CGCommentator::PlayerInfo m_players[NUM_TEAMS][MAX_TEAM_PLAYERS];
    };

    struct MapInfo {
        uint32_t unk_0000;
        uint32_t unk_0004;
        uint32_t unk_0008;
        uint32_t unused_000C;
        TSGrowableArray<CGCommentator::InstanceInfo> m_instances;
    };

    struct QueueNode {
        WOWGUID unk_0000;
        WOWGUID unk_0008;
        int32_t unk_0010;
        int32_t unused_0014;
    };

    static void PostInit(CGPlayer_C* player);
    static CGCommentator s_Commentator;

    static void InitializeGame();
    static void ShutdownGame();
    static void RegisterScriptFunctions();
    static void UnregisterScriptFunctions();

    float m_facing;
    float m_pitch;
    float m_yawVelocity;
    C3Vector m_position;
    float m_forwardVelocity;
    float m_strafeVelocity;
    float m_verticalVelocity;
    uint32_t unused_0024;
    WOWGUID m_lookAtTarget;
    WOWGUID m_followTarget;
    float m_distance;
    float m_fov;
    float m_targetFov;
    float m_moveSpeed;
    int32_t m_cameraCollision;
    float m_targetHeightOffset;
    TSGrowableArray<CGCommentator::MapInfo> m_maps;
    uint32_t m_mapID;
    CommentatorInstanceKey m_key;
    uint32_t m_playerFaction;
    uint32_t m_playerIndex;
    WOWGUID m_battlemaster;
    TSGrowableArray<CGCommentator::QueueNode> m_skirmishQueue;
    int32_t m_skirmishMode;

    static int32_t OnReceivePlayerInfo(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    static int32_t OnReceiveMapInfo(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    static int32_t OnStateChanged(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    static int32_t OnSkirmishPlayersInQueue(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
    static int32_t OnSkirmishPlayersModeState(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

    uint64_t GetArenaMember(int32_t index);
    void Init();
    void OnUpdate(float elapsed);
    void SnapCameraToPlayer();
    void UpdateCameraVelocity(uint32_t controlFlags, BOOL canControl);
    void SetMoveSpeed(float speed);
    void SetPosYawPitch(const C3Vector& position, float facing, float pitch);
    void SetFov(float fov);
    CGCommentator::MapInfo* GetMapInfoByIndex(uint32_t index);
    bool GetCommentatorInfo(CGCommentator::MapInfo** map, CGCommentator::InstanceInfo** instance);
    void SetPlayersInQueue(CDataStore* msg);
};

class Commentator {
    public:
    uint32_t unused_0000;
    uint32_t unused_0004;
    uint8_t unused_0008[4];
    uint32_t unused_000C;
    uint32_t unused_0010;
    uint32_t unused_0014;
    uint8_t unused_0018[40];
    uint32_t unused_0040;
};


#endif
