#ifndef ENGINE_SOURCE_GX_CGXDEVICE_CGXSHADER_H
#define ENGINE_SOURCE_GX_CGXDEVICE_CGXSHADER_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/storm/stpl.h"

class CGxShader : public TSHashObject<CGxShader, HASHKEY_STRI> {
    public:
    uint32_t refCount;
    void* apiSpecific;
    int32_t target;
    int32_t unused_0028;
    BOOL valid;
    BOOL loaded;
    int32_t unused_0034;
    int32_t patched;
    int32_t unk_003C;
    int32_t unk_0040;
    int16_t unk_0044;
    int16_t unk_0046;
    TSGrowableArray<uint8_t> code;

    virtual void Load(SFileImpl* file);

    CGxShader();
    int32_t Valid();
    ~CGxShader();
};

#endif
