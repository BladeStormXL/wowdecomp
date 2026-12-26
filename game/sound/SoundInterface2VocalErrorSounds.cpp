#include <cstddef>
#include "game/data/Types.h"
#include <cstdint>
#include <cstring>
#include "engine/console/ConsoleVar.h"
#include "game/data/dbc/DBClient.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Types.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/sound/SoundInterface2.h"

static int32_t s_vocalErrorSounds[NUM_VOCALUISOUNDS];

static SI2SoundHandle s_vocalErrorObject;

void SI2::InitVocalErrorSounds(int32_t race, uint32_t sex) {
    memset(s_vocalErrorSounds, 0, sizeof(s_vocalErrorSounds));

    if (sex > UNITSEX_FEMALE) {
        return;
    }

    for (int32_t i = 0; i < g_vocalUISoundsDB.GetNumRecords(); i++) {
        VocalUISoundsRec* rec = g_vocalUISoundsDB.GetRecordByIndex(i);

        if (rec && rec->m_vocalUIEnum < NUM_VOCALUISOUNDS && rec->m_raceID == race) {
            s_vocalErrorSounds[rec->m_vocalUIEnum] = rec->m_NormalSoundID[sex];
        }
    }
}

void SI2::PlayVocalErrorSound(VOCALUISOUNDS error) {
    static CVar* s_enableErrorSpeech = CVar::Lookup("Sound_EnableErrorSpeech");

    if (!s_enableErrorSpeech || !s_enableErrorSpeech->m_intValue || error >= static_cast<int32_t>(sizeof(s_vocalErrorSounds) / sizeof(s_vocalErrorSounds[0]))) {
        return;
    }

    if (SI2::IsPlaying(&s_vocalErrorObject)) {
        return;
    }

    int32_t soundKitId = s_vocalErrorSounds[error];
    SE2SoundKitProperties properties;
    properties.ResetToDefaults();
    properties.m_group = SI2_SOUND_GROUP_VOCAL_ERROR;

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player && player.Fields().classId == CLASS_DEATH_KNIGHT) {
        properties.m_useDspChain = 1;
        SI2::DK_GetPlayerFilterName(player, properties.m_dspChainName, sizeof(properties.m_dspChainName));
    }

    SI2::PlaySoundKit(soundKitId, nullptr, &s_vocalErrorObject, &properties, 0, nullptr, 1, 0);
}
