#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/widgets/CSimpleModel.h"
#include "game/entities/objects/WGUID.h"

class CGUnit_C;
class CreatureStats_C;
class CM2Model;
class CSimpleFrame;
struct lua_State;

class CGCharacterModelBase : public CSimpleModel {
    public:
    static CDataAllocator s_characterModelBaseHeap;
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static void operator delete(void* ptr);
    static CSimpleFrame* Create(CSimpleFrame* parent);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);

    WOWGUID m_unitGuid;
    uint32_t m_sequenceSet;
    uint32_t m_sequenceResetTime;
    const CreatureStats_C* m_creatureStats;
    uint32_t unused_037C;

    ~CGCharacterModelBase() override;
    int32_t GetScriptMetaTable() override;
    bool IsA(int32_t type) override;
    bool IsA(const char* typeName) override;
    const char* GetObjectTypeName() override;
    int32_t HideThis() override;
    int32_t ShowThis() override;
    BOOL IsDrawable() override;
    void UpdateModel() override;
    void OnModelLoaded(CM2Model* model) override;
    /**
     * As for any model, but that the newer model of a character has its cameras in the order of the 3.3.5 one, which is what the
     * interface counts on: the face, then the body. The newer files have them either way round.
     */
    void SetCameraByIndex(uint32_t index) override;
    virtual CM2Model* GetDuplicateUnitCharacterModel(CGUnit_C* unit);

    CGCharacterModelBase(CSimpleFrame* parent);
    void RefreshUnit(WOWGUID guid);
    void SetUpModel(CGUnit_C* unit);
    void SetUpModel(const CreatureStats_C* stats);
    void SetCreature(const CreatureStats_C* stats);
    void RotateModel(float facing);

    protected:
    void ConfigureCamera();
};
