#ifndef WOW_SOURCE_WORLDCLIENT_MAPDOODADDEF_H
#define WOW_SOURCE_WORLDCLIENT_MAPDOODADDEF_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/storm/stpl.h"
#include "game/world/map/MapLoad.h"
#include "game/entities/objects/WGUID.h"
#include "game/sound/SoundInterface2.h"

class CM2Lighting;
class CMapBaseObj;
class CMapObjDef;

class CMapDoodadDef : public CMapStaticEntity, public TSHashObject<CMapDoodadDef, HASHKEY_DWORD> {
    public:
    ~CMapDoodadDef() override;
    static void CreateModel(const char* fileName, CMapDoodadDef* doodadDef, BOOL waitForLoad, BOOL initializeOnDemand);
    static void ExtendBounds(CMapDoodadDef* doodadDef, CMapBaseObj* parent);
    static void Purge(CMapDoodadDef* doodadDef);

    /* 00A8 */ TSLink<CMapDoodadDef> doodadDefLink;
    /* 00B0 */ int32_t cullPassStamp;
    /* 00B4 */ uint32_t shadowTags[2]; // The last gatherings of ShadowMaps.cpp that saw it, one for each far map; one unused field in the original.
    /* 00B8 */ WOWGUID collisionGuid;
    /* 00C0 */ CAaBox collideExt;
    /* 00D8 */ C44Matrix mat;
    /* 0118 */ C44Matrix lMat; // Local-to-WMO transform, composed with the parent into m_mat.
    /* 0158 */ SI2SoundHandle soundKitObject;
    /* 016C */ uint16_t wmoSpecialDoodadSet;
    /* 016E */ uint8_t unused_016E[2];

    virtual void SelectLights(CM2Lighting* lighting);
    virtual void SelectUnderwater(CM2Lighting* lighting);
    virtual bool QueryInteriorLighting(CMapObjDef* mapObjDef, int32_t groupNum, uint32_t* faceIndex, C3Vector* pos);

    CMapDoodadDef();
    void UpdateBounds();
    void ExtendChunkBounds();
    void Update(const C44Matrix& newMat);
};

#endif
