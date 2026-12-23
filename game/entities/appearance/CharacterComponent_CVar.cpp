#include <cstdint>
#include "game/entities/appearance/CharacterComponent.h"
#include "engine/console/ConsoleVar.h"

CVar* CCharacterComponent::g_componentTextureLevelVar;

CVar* CCharacterComponent::g_componentThreadVar;

CVar* CCharacterComponent::g_componentCompressVar;

bool ComponentVarHandler(CVar* var, const char* oldValue, const char* value, void* arg) {
    return true;
}
