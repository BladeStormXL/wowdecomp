#ifndef WOW_SOURCE_UI_CGQUESTPOIFRAME_H
#define WOW_SOURCE_UI_CGQUESTPOIFRAME_H

#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CRect.h"
#include "game/ui/quests/QuestLog.h"
#include "engine/services/Types.h"

class CRenderBatch;
class CStatus;
class XMLNode;
struct QuestPOIInfo;
struct lua_State;

class CGQuestPOIFrame : public CSimpleFrame {
    public:
    struct QuestPOIRenderData {
        CGQuestLog::QUESTPOIBLOB* m_blob;
        TSGrowableArray<C3Vector> m_fillVerts;
        TSGrowableArray<C2Vector> m_fillTexCoords;
        TSGrowableArray<uint16_t> m_fillIndices;
        TSGrowableArray<C3Vector> m_borderVerts;
        TSGrowableArray<C2Vector> m_borderTexCoords;
        TSGrowableArray<uint16_t> m_borderIndices;
        CRect m_bounds;
        int32_t m_objectives[4];
        uint32_t m_numObjectives;
        uint8_t m_valid;

        ~QuestPOIRenderData();
    };

    struct QuestPOIRenderGroup {
        QuestPOIInfo* m_info;
        uint8_t m_dirty;
        TSGrowableArray<QuestPOIRenderData> m_renderData;
    };

    static CDataAllocator s_questPOIHeap;
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static void operator delete(void* ptr);
    static CSimpleFrame* Create(CSimpleFrame* parent);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);
    static void RenderCallback(void* param);

    HTEXTURE m_fillTexture;
    HTEXTURE m_borderTexture;
    uint8_t m_fillAlpha;
    uint8_t m_borderAlpha;
    float m_borderScalar;
    uint8_t m_smoothing;
    uint8_t m_merging;
    float m_mergeThreshold;
    uint32_t m_numSplinePoints;
    int32_t m_mouseOverQuestId;
    uint32_t m_mouseOverCount;
    int32_t m_mouseOverObjectives[4];
    QuestPOIRenderGroup m_groups [4];

    ~CGQuestPOIFrame() override;
    int32_t GetScriptMetaTable() override;
    bool IsA(int32_t type) override;
    bool IsA(const char* typeName) override;
    const char* GetObjectTypeName() override;
    void OnFrameRender(CRenderBatch* batch, uint32_t layer) override;
    void LoadXML(XMLNode* node, CStatus* status) override;

    CGQuestPOIFrame(CSimpleFrame* parent);
    void Render();
    void UpdateMouseOverPOI(float x, float y);
    void MergeBlobs(uint32_t index);
    void BuildBlobOutline(CGQuestLog::QUESTPOIBLOB* blob, TSGrowableArray<CGQuestLog::QUESTPOI>* points);
    void BuildBlobRenderData(QuestPOIRenderData* data, CGQuestLog::QUESTPOIBLOB* blob);
    void RemoveQuest(int32_t questId);
    bool BuildRenderData(uint32_t index);
    void AddQuest(QuestPOIInfo* info);
    void SetBorderTexture(const char* fileName);
    void SetFillTexture(const char* fileName);
};

#endif
