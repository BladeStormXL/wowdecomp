#include "game/entities/effects/ViolenceLevels.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/Types.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "game/app/Client.h"

static VIOLENCELEVELS s_maxViolenceLevel[9] = { VIOLENCELEVEL_HIGH, VIOLENCELEVEL_MEDIUM, VIOLENCELEVEL_HIGH, VIOLENCELEVEL_HIGH, VIOLENCELEVEL_MEDIUM, VIOLENCELEVEL_HIGH, VIOLENCELEVEL_HIGH, VIOLENCELEVEL_HIGH, VIOLENCELEVEL_HIGH };

static const char* s_bloodSpurtTextures[2] = { "BloodSpurtSmall01_Low.blp", "BloodSpurtSmall01_Medium.blp" };

static const char* s_bloodSpurtTexture = "BloodSpurtSmall01.blp";

VIOLENCELEVELS s_violenceLevel;

bool ViolenceLevelChanged(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t level = SStrToInt(value);
    s_violenceLevel = static_cast<VIOLENCELEVELS>(level);

    if (level < VIOLENCELEVEL_NONE || level > s_maxViolenceLevel[s_locale]) {
        level = s_maxViolenceLevel[s_locale];
        s_violenceLevel = static_cast<VIOLENCELEVELS>(level);
    }

    if (level == VIOLENCELEVEL_HIGH) {
        TextureSetTextureSubstitutions(nullptr, nullptr);
    } else {
        TextureSetTextureSubstitutions(s_bloodSpurtTexture, s_bloodSpurtTextures[level]);
    }

    return true;
}

void ViolenceLevelsRegisterCVars() {
    char value[12];
    SStrPrintf(value, sizeof(value), "%d", s_maxViolenceLevel[s_locale]);
    CVar::Register("violenceLevel", "Sets the violence level of the game", CVAR_ARCHIVE_SCOPE::CVAR_SCOPE_ACCOUNT, value, ViolenceLevelChanged, CATEGORY_GAME, false, nullptr, false);
}
