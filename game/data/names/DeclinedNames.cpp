#include "game/data/names/DeclinedNames.h"
#include "engine/storm/storm.h"
#include "game/app/Client.h"
#include "game/data/names/DeclinedRussianNames.h"
#include "game/data/names/ValidateName.h"

int32_t NameNeedsDeclensions(int32_t locale, const char* name) {
    STORM_ASSERT(name);

    return locale == LOCALE_ru_RU && RussianNameNeedsDeclensions(name);
}

uint32_t GetNumNameDeclensionSets(int32_t locale, const char* name, int32_t sex) {
    STORM_ASSERT(name);

    if (locale == LOCALE_ru_RU) {
        return GetNumRussianNameDeclensionSets(name, sex);
    }

    return 0;
}

int32_t GetNameDeclensions(int32_t locale, char* declinedNames, const char* name, int32_t sex, uint32_t set) {
    STORM_ASSERT(declinedNames);
    STORM_ASSERT(name);

    if (locale == LOCALE_ru_RU) {
        return GetRussianNameDeclensions(declinedNames, name, sex, set);
    }

    return 0;
}

VALIDATE_NAME_RESULT ValidateCharacterNameDeclension(int32_t locale, const char* name, const char* declension) {
    if (locale != LOCALE_ru_RU) {
        return NAME_FAILURE;
    }

    VALIDATE_NAME_RESULT result = ValidateCharacterNameConst(8, declension, true, true, false, false, 5);

    if (!result) {
        return IsRussianDeclensionValid(name, declension) ? NAME_SUCCESS : NAME_DECLENSION_DOESNT_MATCH_BASE_NAME;
    }

    return result;
}
