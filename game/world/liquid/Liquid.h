#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/memory/CDataAllocator.h"
#include "engine/graphics/device/Types.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/c4vector.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/math/CImVector.h"
#include "game/world/liquid/Types.h"
#include "engine/services/Types.h"

template <class T>
class RecordTable;
class CGxShader;
class CGxTex;
class CM2Lighting;
class LiquidMaterialRec;
class LiquidTypeRec;
struct TerrainLiquid;

namespace Liquid {
    class CInstance;
    class CMaterialSettings;
    class IInstanceParams;
    class IEnvironment;
    class IGeomFactory;

    struct VSLight {
        C4Vector m_position;
        C4Vector m_color;
        C4Vector m_attenuation;
    };

    struct VSConstants {
        C44Matrix m_projection;
        C4Vector m_fog;
        C44Matrix m_modelView;
        C44Matrix m_texTransforms[6];
        C4Vector m_sunDir;
        C4Vector m_sunAmbient;
        C4Vector m_sunDiffuse;
        C4Vector m_sunSpecular;
        VSLight m_lights[3];
    };

    struct PSConstants {
        C44Matrix m_modelViewProj;
        C4Vector m_fogColor;
        C4Vector m_cameraPos;
    };

    class IEnvironment {
        public:
        virtual ~IEnvironment();
        virtual void Release() = 0;
        virtual void SetInteriorFog(int32_t interiorFog) = 0;
        virtual void SelectLights(CM2Lighting* lighting) = 0;
    };

    class IInstanceParams {
        public:
        virtual ~IInstanceParams();
        virtual void AddRef() = 0;
        virtual void Release() = 0;
        virtual void* GetData() = 0;
        virtual int32_t GetCount() = 0;
    };

    class IGeomFactory {
        public:
        virtual ~IGeomFactory();
        virtual void Release() = 0;
        virtual void GetBuffers(EGxVertexBufferFormat format, CGxBuf** vertexBuf, CGxBuf** indexBuf, CGxBatch* batch) = 0;
        virtual void Purge() = 0;
        virtual bool SetTransform(C44Matrix* transform) = 0;
    };

    class IMaterial {
        public:
        virtual ~IMaterial();
        virtual void Release() = 0;
        virtual void Render(IEnvironment* environment, IGeomFactory* geomFactory, IInstanceParams* waveManager, const C3Vector& cameraPos, const C44Matrix* transform, const CAaSphere* bounds, CMaterialSettings* settings) = 0;
    };

    class CMaterialProcWater : public IMaterial {
        public:
        static CMaterialProcWater* Create();

        ~CMaterialProcWater() override;
        void Release() override;
        void Render(IEnvironment* environment, IGeomFactory* geomFactory, IInstanceParams* waveManager, const C3Vector& cameraPos, const C44Matrix* transform, const CAaSphere* bounds, CMaterialSettings* settings) override;

        private:
        static CGxShader* s_vertexShaders[4];
        static CGxShader* s_pixelShader;

        CMaterialProcWater();
    };

    class CMaterialProcWaterFFP : public IMaterial {
        public:
        static CMaterialProcWaterFFP* Create();

        void Release() override;
        void Render(IEnvironment* environment, IGeomFactory* geomFactory, IInstanceParams* waveManager, const C3Vector& cameraPos, const C44Matrix* transform, const CAaSphere* bounds, CMaterialSettings* settings) override;
    };

    class CMaterialWater : public IMaterial {
        public:
        static CMaterialWater* Create();

        ~CMaterialWater() override;
        void Release() override;
        void Render(IEnvironment* environment, IGeomFactory* geomFactory, IInstanceParams* waveManager, const C3Vector& cameraPos, const C44Matrix* transform, const CAaSphere* bounds, CMaterialSettings* settings) override;

        private:
        static CGxShader* s_vertexShaders[4];
        static CGxShader* s_pixelShader;

        CMaterialWater();
    };

    class CMaterialWaterNoSpec : public IMaterial {
        public:
        static CMaterialWaterNoSpec* Create();

        ~CMaterialWaterNoSpec() override;
        void Release() override;
        void Render(IEnvironment* environment, IGeomFactory* geomFactory, IInstanceParams* waveManager, const C3Vector& cameraPos, const C44Matrix* transform, const CAaSphere* bounds, CMaterialSettings* settings) override;

        private:
        static CGxShader* s_vertexShaders[4];
        static CGxShader* s_pixelShader;

        CMaterialWaterNoSpec();
    };

    class CMaterialWaterFFP : public IMaterial {
        public:
        static CMaterialWaterFFP* Create();

        void Release() override;
        void Render(IEnvironment* environment, IGeomFactory* geomFactory, IInstanceParams* waveManager, const C3Vector& cameraPos, const C44Matrix* transform, const CAaSphere* bounds, CMaterialSettings* settings) override;
    };

    class CMaterialMagma : public IMaterial {
        public:
        static int32_t s_refCount;
        static CGxShader* s_vertexShader;
        static CGxShader* s_pixelShader;

        static CMaterialMagma* Create();

        ~CMaterialMagma() override;
        void Release() override;
        void Render(IEnvironment* environment, IGeomFactory* geomFactory, IInstanceParams* waveManager, const C3Vector& cameraPos, const C44Matrix* transform, const CAaSphere* bounds, CMaterialSettings* settings) override;

        CMaterialMagma();
    };

    class CMaterialMagmaFFP : public IMaterial {
        public:
        static CMaterialMagmaFFP* Create();

        void Release() override;
        void Render(IEnvironment* environment, IGeomFactory* geomFactory, IInstanceParams* waveManager, const C3Vector& cameraPos, const C44Matrix* transform, const CAaSphere* bounds, CMaterialSettings* settings) override;
    };

    class IVertexData {
        public:
        uint32_t unused_0004;

        virtual ~IVertexData();
        virtual float GetHeight(uint32_t index) = 0;
        virtual uint8_t GetDepth(uint32_t index) = 0;
        virtual const uint16_t* GetTexCoord(uint32_t index) = 0;
        /// The depth the file has there, also where the kind of the vertices drawn has none.
        virtual uint8_t GetFileDepth(uint32_t index) = 0;
    };

    /** The vertices of a liquid of the ground, read as the kind of vertices its material has. */
    class CTerrainVertexData : public IVertexData {
        public:
        const TerrainLiquid* liquid;
        uint32_t format; // LIQUID_VERTEX_FORMAT

        float GetHeight(uint32_t index) override;
        uint8_t GetDepth(uint32_t index) override;
        const uint16_t* GetTexCoord(uint32_t index) override;
        uint8_t GetFileDepth(uint32_t index) override;

        CTerrainVertexData(const TerrainLiquid& liquid, uint32_t format);
    };

    class CMaterialSettings {
        public:
        enum : uint32_t {
            INT_CNT = 4,
            FLOAT_CNT = 18,
            TEXTURE_CNT = 6,
            MAX_TEXNAME_LEN = 128,
        };

        char m_textureNames[TEXTURE_CNT][MAX_TEXNAME_LEN];
        CImVector m_colors[2];
        int32_t m_ints[INT_CNT];
        float m_floats[FLOAT_CNT];
        int32_t m_transparent;
        int32_t m_texturesReady[TEXTURE_CNT];
        TSGrowableArray<HTEXTURE> m_textures[TEXTURE_CNT];
        TSGrowableArray<HTEXTURE> m_pendingTextures[TEXTURE_CNT];

        CMaterialSettings();
        ~CMaterialSettings();
        void Destroy();
        float GetFloat(uint32_t floatIdx) const;
        int32_t GetInt(uint32_t intIdx) const;
        CGxTex* GetTexture(uint32_t texIdx, uint32_t period);
        void InitTexture();
    };

    /** What may draw an instance in the place of its material. It is of one instance, and goes with it. */
    class ISheet {
        public:
        virtual void Release() = 0;
        /// Gives back what it has on the card, until it is drawn again.
        virtual void Purge() = 0;

        protected:
        ~ISheet() = default;
    };

    class CInstance {
        public:
        static CInstance* Create();

        IMaterial* m_material;
        CMaterialSettings* m_settings;
        IGeomFactory* m_geomFactory;
        IInstanceParams* m_waveManager;
        IEnvironment* m_environment;
        C44Matrix m_transform;
        CAaSphere m_bounds;
        int32_t m_queued;
        int32_t m_refCount;
        /// Null where its material alone draws it.
        ISheet* m_sheet = nullptr;

        CInstance();
        void AddRef();
        void Purge();
        void Release();
    };

    class CRenderer {
        public:
        using DrawListSorter = int32_t (*)(const void* a, const void* b);

        static DrawListSorter s_drawListSorter[2];

        static int32_t CompareOpaque(const void* a, const void* b);
        static int32_t CompareTransparent(const void* a, const void* b);

        private:
        TSGrowableArray<CInstance*> m_drawList[2];

        public:
        ~CRenderer();
        void Draw(CInstance* instance);
        void Flush(const C3Vector& cameraPos, uint32_t pass);
        /// Those queued that let what is behind them through. Whoever takes one out draws it.
        TSGrowableArray<CInstance*>& Blended() { return this->m_drawList[1]; }
        void Validate();
    };

    class CSettingsBank {
        static TSGrowableArray<CMaterialSettings*> m_settings;

        public:
        static inline void Initialize();
        static void Destroy();
        static CMaterialSettings* GetSettings(uint32_t liquidType);
        static void ResetTextures();
        static bool UpdateRecord(CMaterialSettings* settings, uint32_t liquidType);
    };

    class CMaterialBank {
        static TSGrowableArray<IMaterial*> m_materials;

        public:
        static inline void Initialize();
        static void Destroy();
        static IMaterial* GetMaterial(uint32_t liquidType);
    };

    extern CDataAllocator s_settingsAllocator;
    extern CDataAllocator s_instanceAllocator;
    extern CDataAllocator s_procWaterAllocator;
    extern CDataAllocator s_procWaterFFPAllocator;
    extern CDataAllocator s_waterAllocator;
    extern CDataAllocator s_waterNoSpecAllocator;
    extern CDataAllocator s_waterFFPAllocator;
    extern CDataAllocator s_magmaAllocator;
    extern CDataAllocator s_magmaFFPAllocator;
    extern float s_worldCoordScale;
    extern int32_t s_specularEnabled;
    extern RecordTable<LiquidMaterialRec>* s_liquidMaterialDB;
    extern RecordTable<LiquidTypeRec>* s_liquidTypeDB;
    extern char s_shaderPath[256];
    extern int32_t s_shadersEnabled;
    extern int32_t s_useCameraRelativeCoords;
    extern int32_t s_settingsBankRefCount;
    extern int32_t s_materialBankRefCount;
    extern VSConstants s_vsConstants;
    extern PSConstants s_psConstants;

    void ClearMaterials();
    void CreateProceduralTextures();
    void DestroyProceduralTextures();
    const char* GetShaderSuffix();
    C44Matrix* GetTexScrollMtx(const C2Vector& speed);
    int32_t Initialize(BOOL useCameraRelativeCoords, float worldCoordScale, int32_t shadersEnabled, const char* shaderPostfix, RecordTable<LiquidTypeRec>* liquidTypeDB, RecordTable<LiquidMaterialRec>* liquidMaterialDB);
    void InvalidateProceduralTextures();
    void SetProcWaterLighting(const CM2Lighting& lighting);
    // Parameters are LiquidType.dbc m_float[11..17] (the first scaled to world coordinates).
    void SetProcWaterParams(float liquidFloat11, float liquidFloat12, float liquidFloat13, float liquidFloat14, float liquidFloat15, float liquidFloat16, float liquidFloat17);
    void SetShaderConstants();
    void SetShaderLighting(const CM2Lighting& lighting);
    void SetShaderTransforms(const C3Vector& cameraPos, const C44Matrix& transform);
    void Shutdown();
    void UpdateProceduralTextures();
    void SetShadersEnabled(BOOL enabled);
    void SetSpecularEnabled(BOOL enabled);
    int32_t UseCameraRelativeCoords();
    float WorldCoordScale();
}

inline Liquid::IVertexData::~IVertexData() = default;
