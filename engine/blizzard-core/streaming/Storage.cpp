#include <cstdint>
#include "engine/blizzard-core/streaming/Storage.h"
#include "engine/blizzard-core/text/String.h"
#include "engine/blizzard-core/system/Using.h"

static Blizzard::Using::Use s_useFile("Blizzard::File");

int32_t Blizzard::Storage::s_variantIndex;

char Blizzard::Storage::s_variantName[260];

void Blizzard::Storage::BuildVariantFileName(char* dest, uint32_t size, const char* name, const char* extension) {
    if (s_variantName[0]) {
        Blizzard::String::Format(dest, size, "%s.%s", name, s_variantName);
    } else {
        Blizzard::String::Copy(dest, name, size);
    }

    if (s_variantIndex > 0) {
        Blizzard::String::Format(dest, size, "%s.%d", dest, s_variantIndex);
    }

    if (*extension) {
        Blizzard::String::Format(dest, size, "%s.%s", dest, extension);
    }
}
