#include "game/world/buildings/BuildingData.h"
#include "game/world/buildings/CMapObj.h"
#include <cfloat>
#include <cstdlib>
#include <vector>
#include "game/world/queries/PolyClipper.h"
#include "engine/base/Handle.h"
#include "engine/blizzard-core/mpq/SFile.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/util/GxuLight.h"
#include "engine/services/AsyncFile.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/math/cmath.h"
#include "game/data/records/WMOAreaTableRec.h"
#include "game/world/map/CMap.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/World.h"
#include "engine/graphics/device/CGxMatrixStack.h"

// VERIFY: 55e33c2a auto
// OFFSET: 0x007D9780
static int32_t CompareGroupDistance(const void* a, const void* b) {
    float distA = (*static_cast<CMapObjGroup* const*>(a))->distToCamera;
    float distB = (*static_cast<CMapObjGroup* const*>(b))->distToCamera;

    if (distB < distA) {
        return -1;
    }

    return distB > distA;
}

// VERIFY: 18154d58 auto
// OFFSET: 0x007D97C0
static int32_t CompareMapObjDistance(const void* a, const void* b) {
    float distA = (*static_cast<CMapObj* const*>(a))->distToCamera;
    float distB = (*static_cast<CMapObj* const*>(b))->distToCamera;

    if (distB < distA) {
        return -1;
    }

    return distB > distA;
}

// VERIFY: 43651b8e manual
// OFFSET: 0x007D9810
void CMapObj::ProcessAsyncLoadQueue() {
    // Grows with the reads that wait.
    static std::vector<void*> pending;
    pending.clear();
    uint32_t sortCount = 0;

    for (CMapObjGroup* group = CMapObj::s_loadedGroups.Head(); group; group = CMapObj::s_loadedGroups.Next(group)) {
        if (group->asyncObject) {
            pending.push_back(group);
            sortCount++;
        }
    }

    if (sortCount) {
        qsort(pending.data(), sortCount, sizeof(void*), CompareGroupDistance);
        AsyncFile::EnterQueueLock();

        for (uint32_t i = 0; i < sortCount; i++) {
            CMapObjGroup* group = static_cast<CMapObjGroup*>(pending[i]);

            if (group->distToCamera < 40000.0f) {
                CAsyncObject* object = group->asyncObject;
                STORM_ASSERT(object); // 12213: "asyncObject"

                if (object->isCurrent || object->isRead || object->isProcessed) {
                    continue;
                }

                AsyncFileReadLinkObject(object, 1);
            }

            group->distToCamera = FLT_MAX;
        }

        AsyncFile::LeaveQueueLock();
    }

    sortCount = 0;
    pending.clear();

    for (CMapObj* mapObj = CMapObj::s_asyncLoadQueue.Head(); mapObj; mapObj = CMapObj::s_asyncLoadQueue.Next(mapObj)) {
        if (mapObj->asyncObject) {
            pending.push_back(mapObj);
            sortCount++;
        }
    }

    if (sortCount) {
        qsort(pending.data(), sortCount, sizeof(void*), CompareMapObjDistance);
        AsyncFile::EnterQueueLock();

        for (uint32_t i = 0; i < sortCount; i++) {
            CMapObj* mapObj = static_cast<CMapObj*>(pending[i]);

            if (mapObj->distToCamera < 40000.0f) {
                CAsyncObject* object = mapObj->asyncObject;
                STORM_ASSERT(object); // 12213: "asyncObject"

                if (object->isCurrent || object->isRead || object->isProcessed) {
                    continue;
                }

                AsyncFileReadLinkObject(object, 1);
            }

            mapObj->distToCamera = FLT_MAX;
        }

        AsyncFile::LeaveQueueLock();
    }
}
