#pragma once

#include <cstdint>
#include <windows.h>
#include "game/data/records/SpellVisualKitRec.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitState.h"
#include "game/network/Types.h"

class CDataStore;
class CM2Model;
struct EmoteRow;

struct QUESTGIVEREMOTEQUEUE {
    uint32_t m_count;
    QUESTGIVEREMOTENODE* m_nodes;
};
BOOL Packet_SMSG_STANDSTATE_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

class CAnimKitManager {
    public:
    uint32_t unknown_0000;
    uint8_t unknown_0004[2944];
    uint32_t unknown_0B84;
};

/** Which animation a unit plays: standing, going, fighting, falling, dying, an emote. */
namespace Units {
    BOOL CanPlayEmote(Unit unit, const EmoteRow& emote, int32_t targeted, int32_t* standUp);

    inline UNITSTANDSTATE GetClientStandState(Unit unit) {
        return unit.Behaviour().m_getClientStandState(*unit);
    }
    BOOL ChooseRangedLoadAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    bool IsStandStateSplitBody(Unit unit);
    BOOL ChooseSpecialIdleAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    BOOL ChooseEmoteAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    int32_t FindDefaultAnimForTier(Unit unit, int32_t tier, uint32_t* anim);
    int32_t OverrideAnimForFlying(Unit unit, uint32_t* anim);
    BOOL ChooseMovementAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    bool AnimSuppressesMovement(Unit unit);
    BOOL ChooseSubmergeAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    BOOL ChooseFallAnim(Unit unit, uint32_t* anim);
    void ChooseDefaultAnim(Unit unit, uint32_t& anim, BOOL force);
    void SetEmoteQueue(Unit unit, const QUESTGIVEREMOTENODE* list, uint32_t num);
    void PlayEmotes(Unit unit, const QUESTGIVEREMOTEQUEUE& emotes);
    BOOL ChooseLootAnim(Unit unit, uint32_t selectionMask, uint32_t* animId);
    void SetAnimType(Unit unit, uint8_t animTier);
    void RequestTalkEmote(Unit unit, TALKANIMATION index);
    void UpdateClientStandState(Unit unit, UNITSTANDSTATE standState);
    BOOL CanPlayTurnAnim(Unit unit);
    BOOL CanPlayEmoteAnim(Unit unit);
    void PlayFallLandAnimation(Unit unit, uint32_t oldFlags, int32_t jumping);
    BOOL ChooseDeathAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags);
    BOOL ChooseSpellVisualKitAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags);
    BOOL ChooseCombatAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags);
    BOOL ChooseShuffleAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    BOOL ChooseStandStateAnim(Unit unit, uint32_t selectionMask, uint32_t* anim);
    BOOL HasAnim466(Unit unit);
    int32_t GetSpellVisualKitAnim(Unit unit, uint32_t* anim, SpellVisualKitRec::KIT_FLAGS* kitFlags);
    uint32_t ResolveAnimForModel(Unit unit, uint32_t animId, CM2Model* model);
    void PlayDeathAnimation(Unit unit, BOOL force);
    void UpdateBaseAnimation(Unit unit, uint32_t playbackFlags, int32_t flags);
    void PlayEmoteAnimation(Unit unit, uint32_t emote);
    void ProcessEmoteQueue(Unit unit);
    uint32_t ChooseAnimation(Unit unit, uint32_t selectionMask, uint32_t* playbackFlags, BOOL* usedDefault);
    void PlayBaseAnimation(Unit unit, uint32_t animId, int32_t playbackFlags);
    void CacheEmoteRecords();
    /** Shows what the emote played now names with it, for as long as it plays. Once its animation is started. */
    void ShowEmoteKitOnce(Unit unit, const EmoteRow& emote);
    /** Once a frame: starts and takes off what the emotes of the unit show. */
    void UpdateEmoteKit(Unit unit);
}
