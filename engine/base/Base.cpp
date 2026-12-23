#include "engine/base/Base.h"
#include "engine/base/FileCache.h"
#include "engine/base/Handle.h"
#include "engine/base/Prop.h"
#include "engine/base/RCString.h"

void BaseDestroyContext() {
    HandleDestroy();
}

void BaseDestroyGlobal() {
    BaseFileDestroy();
    PropDestroy();
    CStringManager::DestroyManager();
}

void BaseInitializeContext() {
    HandleInitialize();
}

void BaseInitializeGlobal() {
    PropInitialize();
    BaseFileInitialize();
}
