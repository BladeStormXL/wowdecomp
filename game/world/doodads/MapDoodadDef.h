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

    TSLink<CMapDoodadDef> doodadDefLink;
    int32_t cullPassStamp;
    uint32_t shadowTags[2]; // The last gatherings of ShadowMaps.cpp that saw it, one for each far map; one unused field in the original.
    WOWGUID collisionGuid;
    CAaBox collideExt;
    C44Matrix mat;
    C44Matrix lMat; // Local-to-WMO transform, composed with the parent into m_mat.
    SI2SoundHandle soundKitObject;
    uint16_t wmoSpecialDoodadSet;
    uint8_t unused_016E[2];

    virtual void SelectLights(CM2Lighting* lighting);
    virtual void SelectUnderwater(CM2Lighting* lighting);
    virtual bool QueryInteriorLighting(CMapObjDef* mapObjDef, int32_t groupNum, uint32_t* faceIndex, C3Vector* pos);

    CMapDoodadDef();
    void UpdateBounds();
    void ExtendChunkBounds();
    void Update(const C44Matrix& newMat);
};

#endif
