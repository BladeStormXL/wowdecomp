#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/geometry/CAaBox.h"
#include "game/entities/units/Unit.h"
#include "game/network/Types.h"

class CDataStore;
class CGPlayer_C;
class CM2Model;
class CreatureSoundDataRec;
struct CharacterSubject;
struct CreatureDisplayRow;
struct CreatureModelRow;

BOOL Packet_SMSG_FORCE_DISPLAY_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_MIRRORIMAGE_DATA(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** The body of a unit: the model its shape, its race or its costume means, its size, its parts. */
namespace Units {
    int32_t InitializeExtendedDisplay(Unit unit, CGPlayer_C* player, BOOL hasDisplayInfo);
    void ApplyGuildTabard(int32_t guildId, const WOWGUID& guid, void* param, bool apply);
    void OnReceiveMirrorImageDataFromServer(Unit unit, CDataStore* msg);
    BOOL HasBakedNpcTexture(Unit unit);
    void RequestMirrorImageData(Unit unit);
    const CreatureModelRow* GetModelData(Unit unit);
    BOOL UsesNpcBakedTexture(Unit unit);
    uint32_t GetVoiceSex(Unit unit);
    float GetStandHeight(Unit unit);
    CAaBox GetStandBox(Unit unit);
    void UpdateSelectionRadius(Unit unit);
    void SetCharacterModel(Unit unit, CM2Model* model);
    float GetModelScale(Unit unit, uint32_t displayId);
    float GetScaledModelScale(Unit unit, const CreatureDisplayRow* displayInfo, const CreatureModelRow* modelData, float* modelScale);
    float GetModelScale(Unit unit, const CreatureDisplayRow* displayInfo, const CreatureModelRow* modelData);
    int32_t UpdateUnitCollisionBox(Unit unit, int32_t skipFitCheck, BOOL force);
    int32_t InitializeComponent(Unit unit);

    /// Sees whether the model the unit loaded can be drawn here, and takes its look again when the look means another
    /// model now. False when that is not known yet.
    bool SettleLook(Unit unit);

    /// The look the unit asks CreatureLooks for: the one of its shape, else the one its data names.
    int32_t GetLookId(Unit unit);

    /// The model of a look, for this unit: the choices of a player may put another body in its place.
    const CreatureModelRow* ModelOfLook(Unit unit, const CreatureDisplayRow& display);
    int32_t DisplayInfoNeedsUpdate(Unit unit);
    void UpdateCritterDisplay(Unit unit);
    void UpdateModelScale(Unit unit, const CreatureModelRow* modelRec);
    const CreatureSoundDataRec* GetSoundData(Unit unit);
    CharacterSubject SubjectOf(Unit player);
    void SettleLookLater(WOWGUID guid);
}
