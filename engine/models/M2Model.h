#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>
#include <windows.h>
#include "engine/models/Types.h"
#include "engine/graphics/device/Types.h"
#include "engine/models/Attachment.h"
#include "engine/models/DetailLevels.h"
#include <cstring>
#include "engine/models/M2Light.h"
#include "engine/models/M2Shared.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/math/CRange.h"
#include "engine/services/Types.h"

class C3Vector;
class C44Matrix;
class C4Quaternion;
class CAaBox;
class CAaSphere;
struct CFacet;
struct CGxBuf;
struct CGxPool;
class CImVector;
class CM2Lighting;
class CM2Model;
struct CM2SequencePlayBack;
struct ExtraModel;
struct ExtraModelOnBody;
class CParticleEmitter2;
class CRibbonEmitter;
class CShaderEffect;
struct M2ModelOptGeo;
struct ModelBatch;
class ModelBoneSets;
struct ModelData;
struct ModelDrawnBatch;
struct ModelEmitter;
struct ModelMaterial;
class ModelMaterialSet;
struct ModelSection;
class WorldRenderer;
class CM2ModelCall;
class CM2Scene;
class CM2Shared;
class M2ModelBone;
template <class T>
class M2ModelTrack;
class M2ModelBoneSeq;
class M2SequenceFallback;
class M2ModelCamera;
class M2ModelColor;
class M2ModelLight;
class M2ModelParticle;
class M2ModelRibbon;
class M2ModelTextureTransform;

// Inferred names: key bone ID of a bone with no key bone (as a bone argument it addresses
// the root bone sequence), and the sequence variation that picks a random variation.
static const uint32_t M2_KEY_BONE_NONE = 0xFFFFFFFF;
static const uint32_t M2_RANDOM_VARIATION = 0xFFFFFFFF;

// M2 key bone IDs (ModelBones::keyBone and boneId arguments). Bones named after a $ model
// marker use that marker's M2_EVENT_ID name; $CHD has no event name here.
enum KEY_BONE_ID : uint32_t {
    KEY_BONE_ARM_L = 0,
    KEY_BONE_ARM_R = 1,
    KEY_BONE_SHOULDER_L = 2,
    KEY_BONE_SHOULDER_R = 3,
    KEY_BONE_SPINE_LOW = 4, // "Upper Body" in anim kits; Head is used when absent.
    KEY_BONE_WAIST = 5,
    KEY_BONE_HEAD = 6,
    KEY_BONE_JAW = 7,
    KEY_BONE_INDEX_FINGER_R = 8,
    KEY_BONE_MIDDLE_FINGER_R = 9,
    KEY_BONE_PINKY_FINGER_R = 10,
    KEY_BONE_RING_FINGER_R = 11,
    KEY_BONE_THUMB_R = 12,
    KEY_BONE_INDEX_FINGER_L = 13,
    KEY_BONE_MIDDLE_FINGER_L = 14,
    KEY_BONE_PINKY_FINGER_L = 15,
    KEY_BONE_RING_FINGER_L = 16,
    KEY_BONE_THUMB_L = 17,
    KEY_BONE_EVENT_BREATH = 18, // $BTH
    KEY_BONE_EVENT_MISSILE_RELEASE_RIGHT = 19, // $CSR
    KEY_BONE_EVENT_MISSILE_RELEASE_LEFT = 20, // $CSL
    KEY_BONE_BREATH = 21, // _Breath
    KEY_BONE_NAME = 22, // _Name
    KEY_BONE_NAME_MOUNT = 23, // _NameMount
    KEY_BONE_EVENT_CHD = 24, // $CHD
    KEY_BONE_EVENT_FISHING_POLE = 25, // $CCH
    KEY_BONE_ROOT = 26,
    KEY_BONE_WHEEL1 = 27,
    KEY_BONE_WHEEL2 = 28,
    KEY_BONE_WHEEL3 = 29,
    KEY_BONE_WHEEL4 = 30,
    KEY_BONE_WHEEL5 = 31,
    KEY_BONE_WHEEL6 = 32,
    KEY_BONE_WHEEL7 = 33,
    KEY_BONE_WHEEL8 = 34,
    NUM_KEY_BONES = 35,
};

// Vehicle wheel key bones KEY_BONE_WHEEL1..KEY_BONE_WHEEL8.
constexpr int32_t NUM_WHEEL_KEY_BONES = KEY_BONE_WHEEL8 - KEY_BONE_WHEEL1 + 1;

using M2EventCallback = void (*)(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param);
using M2SequenceCallback = void (*)(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);

class CModelBatch {
    public:
    CM2Model* m_model;
    uint32_t m_batchIndex;
    uint32_t m_count;
};

class CModelBatchList {
    public:
    CModelBatch* m_batches;
    uint32_t m_count;
    uint32_t m_maxCount;

    void Add(CM2Model* model, uint32_t batchIndex);
    void Optimize();
};

class SModelBatchLessThan {
    public:
    bool operator()(const CModelBatch& a, const CModelBatch& b) const;
};

struct M2ModelCallback {
    public:
    enum TYPE : uint32_t {
        SEQUENCE = 0,
        EVENT = 1,
    };

    TYPE m_type; // Selects M2SequenceCallback or M2EventCallback.
    CM2Model* m_model;
    uint32_t m_boneId;
    void* m_callback;
    uint32_t m_id;
    uint32_t m_value;
    uint32_t m_args [3]; // Sequence: index/start time in the first two words; event: world-position float bits.
    uint32_t m_time;
    uint64_t m_param;
};

class M2SequenceInfo {
    public:
    uint32_t m_flags;
    uint32_t m_duration;
    float m_moveSpeed;
    CAaBox m_bounds;
    C3Vector m_center;
    float m_radius;
    uint32_t m_animId;
    uint32_t m_fallbackMode;

    void Clear();
};

class M2BoneSequenceInfo {
    public:
    uint32_t m_sequenceId;
    uint32_t m_variationIndex;
    uint32_t m_time;
    float m_speed;
    uint32_t m_startTime;
    uint32_t m_endTime;
    uint32_t m_finished;
    uint32_t m_complete;
};

class CM2Model {
    public:
    // SetWorldTransform resolves this sentinel from the model file options.
    static const uint32_t USE_MODEL_ALIGNMENT = 0xFFFFFFFFu;
    /// A texture the game gave for a kind of texture of the model.
    struct GivenTexture {
        uint32_t kind = 0;
        std::shared_ptr<HTEXTURE__> texture;
    };
    /// A batch with less is not drawn.
    static constexpr float LEAST_ALPHA = 0.0001f;
    /// A batch with less lets what is behind it through.
    static constexpr float WHOLE_ALPHA = 0.99999f;

    enum INSTANCE_FLAGS : uint32_t {
        // Instance interpretation of raw creation flags; names describe current behavior.
        // Bit 1 also makes attached children use their own lighting and scale.
        INSTANCE_DISABLE_DEPTH_SORT_AND_CHILD_INHERITANCE = 0x1,
        // Skip the shared-load callback; initialize when an instance consumer needs it.
        INSTANCE_INITIALIZE_ON_DEMAND = 0x20,
    };

    // Geometry a model is tested against once linked into CM2Scene's hit-test list.
    enum HIT_TEST_MODE : uint32_t {
        HIT_TEST_RENDER = 0, // All hit-testable render batches.
        HIT_TEST_OPAQUE = 1, // Skips blended materials without ModelFileMaterial::F_HIT_TEST_BLENDED.
        HIT_TEST_NON_OPAQUE = 2, // Skips opaque materials.
        HIT_TEST_COLLISION = 3, // Collision bounds and collision mesh.
        HIT_TEST_UNKNOWN_4 = 4, // Set by CGWorldFrame for HIT_TEST_UNKNOWN_8000000; no reader distinguishes it from HIT_TEST_RENDER.
    };

    uint32_t m_refCount;
    uint32_t m_creationFlags;
    CM2Model** m_scenePrev;
    CM2Model* m_sceneNext;
    uint32_t m_runtimeFlags;
    uint16_t m_animListHead;
    uint16_t unused_0016;
    CM2Model** m_callbackPrev;
    CM2Model* m_callbackNext;
    void (*m_loadedCallback)(CM2Model*, void*);
    void* m_loadedArg;
    CM2Scene* m_scene;
    CM2Shared* m_shared;
    CM2Model* m_model30;
    CM2ModelCall* m_modelCallList;
    CM2ModelCall** m_modelCallTail;
    uint32_t m_frameStamp;
    CM2Model** m_animatePrev;
    CM2Model* m_animateNext;
    CM2Model* m_attachParent;
    M2ModelTrack<uint8_t>* m_attachments;
    uint32_t m_attachmentId;
    uint32_t m_attachmentIndex;
    CM2Model* m_attachList;
    CM2Model** m_attachPrev;
    CM2Model* m_attachNext;
    uint32_t m_lastAnimTime;
    CM2Model** m_drawPrev;
    CM2Model* m_drawNext;
    uint32_t* m_loops;
    uint32_t m_loopOrigin;
    M2SequenceCallback m_sequenceCallback;
    uint32_t unused_007C;
    uint64_t m_sequenceCallbackParam;
    float m_scaleSq;
    uint32_t m_lastEmitterTime;
    uint32_t m_uint90;
    M2ModelBone* m_bones;
    C44Matrix* m_boneMatrices;
    uint32_t* m_skinSections;
    M2ModelColor* m_colors;
    HTEXTURE* m_textures;
    M2ModelTrack<float>* m_textureWeights;
    M2ModelTextureTransform* m_textureTransforms;
    C44Matrix* m_textureMatrices;
    C44Matrix m_worldTransform;
    C44Matrix m_matrixF4;
    C44Matrix m_frameOfReferenceMatrix;
    const C44Matrix* m_frameOfReference; // Borrowed frame matrix, shared with attached models and read by emitters.
    float m_fadeAlpha;
    float m_baseAlpha;
    float m_diffuseTintR;
    float m_diffuseTintG;
    float m_diffuseTintB;
    float m_emissiveTintR;
    float m_emissiveTintG;
    float m_emissiveTintB;
    float m_effectiveAlpha;
    float m_alpha;
    C3Vector m_diffuseColor;
    C3Vector m_emissiveColor;
    float unk_01B8;
    void (*m_drawCallback)(CM2Model*, const CM2Lighting*, void*);
    void* m_drawArg;
    M2EventCallback m_eventCallback;
    uint64_t m_eventCallbackParam;
    M2ModelLight* m_lights;
    CM2Lighting m_lighting;
    CM2Lighting* m_currentLighting;
    void (*m_lightingCallback)(CM2Model*, CM2Lighting*, void*);
    void* m_lightingArg;
    M2ModelCamera* m_cameras;
    M2ModelRibbon* m_ribbons;
    CRibbonEmitter** m_ribbonEmitters;
    M2ModelParticle* m_particles;
    CParticleEmitter2** m_particleEmitters;
    CM2Model** m_particlePrev;
    CM2Model* m_particleNext;
    M2ModelOptGeo* m_optGeo;
    uint32_t m_hitTestMode; // HIT_TEST_MODE
    CM2Model** m_hitTestPrev;
    CM2Model* m_hitTestNext;
    void* m_hitTestOwner;
    uint32_t m_hitTestGroup; // Hit priority; the higher value wins among overlapping hits.
    uint32_t m_handle;
    float m_emitterDelta; // unused in the original. Seconds the emitters move by this frame.
    /// Where m_boneMatrices was copied for the GPU. All that writes the matrices calls BonesChanged.
    GxBonePlace m_bonePlace;
    /// In the order the models were made: what tells two models of the same file apart in the sorts of a frame.
    uint32_t m_number;
    /// The records of its textures, held; null until UpdateMaterials finds them.
    const ModelMaterialSet* m_materials;
    /// TextureReplacements when they were found: they hold until it changes.
    uint32_t m_materialReplacements;
    /// CGxDevice::m_frameCount of the last frame they may be drawn with in; -1 for none.
    int32_t m_materialsFrame;
    /// Every texture they read is one the file names: only a replacement changes them.
    bool m_materialsFixed;
    /// Of ModelGroups: the last pass it was in, and its place there.
    uint32_t m_groupPass;
    uint32_t m_groupNumber;
    /// The frame ModelFilePrograms took the model in, -1 for none.
    int32_t m_fileProgramsFrame;
    /// What it said the last time it was asked, however long ago.
    enum class FilePrograms : uint8_t { NotAsked, No, Yes };
    FilePrograms m_lastFilePrograms;
    /// How its levels of detail are chosen, and what CM2Scene::ChooseLevels chose last for the main view: CM2Shared::m_level is the one it shows.
    DetailLevels::Kind m_detailKind = DetailLevels::Kind::Entity;
    uint8_t m_wantedLevel = 0;
    /// ShowLevel: the programs of the player's files were not ready for the level it asks for so many times in a row, and are not asked again
    /// before this frame of the device.
    uint8_t m_levelTries = 0;
    int32_t m_nextLevelTry = 0;
    /// OptimizeVisibleGeometry was asked for what it shows now. m_optGeo is null when a level has nothing to join.
    bool m_joinsVisible = false;
    /// The poses its look gives to some of its bones: SetBoneSets. Null for a model without any.
    std::unique_ptr<ModelBoneSets> m_boneSets;
    /// Set while the model is an extra one of the look of its parent: SetExtraModels.
    std::unique_ptr<ExtraModelOnBody> m_onBody;
    /// The textures it was given of kinds its own file does not have: an extra model that comes later may.
    std::vector<GivenTexture> m_otherTextures;
#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature: which bounds the model shows (0.5.3 CModelBase::m_boundsModel, with m_flags bit 1 telling a
    // sphere from a box). Appended after the 3.3.5 layout.
    enum DEBUG_BOUNDS : uint32_t {
        DEBUG_BOUNDS_NONE = 0,
        DEBUG_BOUNDS_SPHERE = 1,
        DEBUG_BOUNDS_BOX = 2,
    };
    DEBUG_BOUNDS m_debugBounds;
    // Debug feature: collision displays (0.5.3 CModelBase::m_collideModel and m_aaBoxCustGeoId).
    enum DEBUG_COLLISION : uint32_t {
        DEBUG_COLLISION_MESH = 0x1, // collision triangles and face normals
        DEBUG_COLLISION_AABOX = 0x2, // collision bounds box
        DEBUG_HIT_TEST = 0x4, // the geometry object picking tests (ShowHitTestGeometry); per model only
        DEBUG_UNSELECTABLE = 0x8, // the geometry object picking skips (ShowUnselectable); per model only
    };
    uint32_t m_debugCollision;
    uint32_t m_debugUnselectableColor; // ARGB, for DEBUG_UNSELECTABLE
    // World-wide collision displays (DEBUG_COLLISION bits), synced from CWorld::enables every frame.
    static uint32_t s_debugWorldCollision;
    // Debug feature: while set, SetBoneSequence calls it for every sequence a model starts, with the requested
    // animation id and the one it plays after the fallbacks (SequenceFallbackById). The WoW layer sets it for its
    // anim debug target (animDebug, UnitDebug.cpp) and filters by model.
    typedef void (*DebugSequenceCallback)(CM2Model* model, uint32_t boneId, uint32_t requestedId, uint32_t playedId);
    static DebugSequenceCallback s_debugSequenceCallback;
#endif

    static TSGrowableArray<M2ModelCallback> s_callbacks;
    static TSGrowableArray<C3Vector> s_collisionPositions;
    static TSGrowableArray<uint32_t> s_collisionCodes;

    static int32_t __stdcall SequenceCallback(M2SequenceCallback callback, CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint32_t sequenceIndex, uint32_t startTime, uint64_t param);
    static void RenderModelBatchesShadowMap(const CModelBatchList& untextured, const CModelBatchList& textured);
    static void RenderModelBatchListShadowMap(int32_t untextured, const CModelBatchList& list);

    CM2Model();
    ~CM2Model();
    BOOL CanUpdateNonReadyTextures();
    void ChangeEmittersFrameOfReference(const C44Matrix* matrix);
    void ChangeFrameOfReference(const C44Matrix* matrix);
    void ComputeLoadProgress(int64_t& loaded, int64_t& total);
    int32_t BoneHasParent(uint32_t boneId);
    void BonesChanged() { this->m_bonePlace.generation = 0; }
    /**
     * Copies the bones for the GPU once they are animated, if the model draws: on the thread that animates it, which has
     * them in its cache. The draw does what is left.
     */
    void PlaceBonesEarly();
    /**
     * Copies the bones for the GPU, unless it was done since they last changed.
     *
     * @param firstBone  receives the number of the bone that the program of a skin section takes for bone 0
     * @return false when there is no memory for them
     */
    bool PlaceBones(const ModelSection& section, uint32_t& firstBone);
    /// How far the surface of the model is, about: one may stand beside a large tree and see it whole. What hangs on a model is as far as it is.
    float DistanceTo(const C3Vector& eye) const;
    /**
     * The level of detail a view shows the model at. It changes nothing: any thread may ask, for any view.
     *
     * @param shown  the level the same view shows it at, 0 for one that keeps nothing
     */
    uint32_t LevelIn(const DetailLevels::Values& values, const DetailLevels::View& view, DetailLevels::Kind kind, float distance, uint32_t shown) const;
    /// Has the main view show a level of detail once it is there. Of a model that is initialized and of a newer file, on the main thread.
    void ShowLevel(uint32_t wanted);
    /// Has it drawn from another level of its file: nothing else of it changes.
    void PointAtLevel(CM2Shared& file);
    /// Whether an emitter of its file gives nothing at the level of detail that is shown.
    bool IsMuted(const ModelEmitter& emitter) const;
    void DetachAllChildrenById(uint32_t id);
    void DetachFromParent();
    /// The place of the bone with a meaning, the first bone for M2_KEY_BONE_NONE; 0xFFFF for none.
    uint16_t FindBone(uint32_t boneId) const;
    /// How many bones the model moves: one at least.
    uint32_t GetBoneCount() const;
    C3Vector GetAttachmentPivot(uint32_t id);
    C3Vector GetEventPivot(uint32_t id);
    uint32_t GetEventSequenceTime(uint32_t sequenceId, uint32_t eventId);
    BOOL HasAttachment(uint32_t id);
    BOOL HasEvent(uint32_t id);
    void LoadSequence(uint32_t id);
    void PickRandomSequenceVariation(uint32_t* variation, uint16_t* sequenceIndex);
    M2SequenceFallback* SequenceFallbackById(M2SequenceFallback* result, uint32_t id);
    void SetBoneProceduralTransform(uint32_t boneId, const C44Matrix& matrix);
    void SetBoneSequenceSpeed(uint32_t boneId, float speed);
    void SetBoneSequenceTime(uint32_t boneId, uint32_t time);
    void SetupBoneSequence(uint16_t sequenceIndex, M2SequenceFallback fallback, uint32_t time, float speed, M2ModelBoneSeq* boneSequence);
    void DetachFromScene();
    uint16_t FindSequenceIndex(uint32_t id, int32_t variation) const;
    uint32_t FindSequenceVariationCount(uint32_t id) const;
    C3Vector GetBonePivot(uint32_t boneId);
    uint32_t GetBoneSequenceAnimId(uint32_t boneId, uint32_t* variation);
    uint32_t GetBoneSequenceId(uint32_t boneId);
    int32_t GetBoneSequenceInfo(uint32_t boneId, M2BoneSequenceInfo& info);
    float GetBoneSequenceSpeed(uint32_t boneId);
    CAaBox GetBoundingBox();
    CAaSphere GetBoundingSphere();
    C44Matrix GetAnimatedWorldTransform();
    CAaBox GetCurrentBoundingBox();
    CAaBox GetMaxBoundingBoxPlusAttachments();
    CAaSphere GetMaxBoundingSpherePlusAttachments();
    uint32_t GetSequenceVariationCount(uint32_t id);
    CAaBox GetSplitBodyBoundingBox(uint32_t boneId);
    C3Vector GetWorldPosition();
    BOOL HasBone(uint32_t boneId);
    BOOL HasSequence(uint32_t id);
    BOOL IsSequenceLoaded(uint32_t id);
    uint32_t ResolveSequenceFallback(uint32_t id);
    void SetBoneFlags(uint32_t boneId, uint32_t flags, uint32_t mask);
    /**
     * Gives some of the bones the poses of files (.bone), as the look of a character asks: the bones take them at the next
     * animation, once the files are read, and keep those they have until then. A copy of the model has them too. On the
     * main thread, whether the model is loaded or not.
     *
     * @param files    the numbers of the files in their order; none gives the bones back the poses of the model
     */
    void SetBoneSets(std::span<const uint32_t> files);
    /**
     * Gives the model others that its bones move, as the look of a character asks. They are attached to it: they fade, are lit, are
     * hit and cast a shadow with it, and are drawn wherever it is. A copy of the model has them too. On the main thread, whether the
     * model is loaded or not.
     *
     * One that is new is seen at once when its files were read before. They show the textures this model was given, before or after
     * them, for the kinds they are given none for.
     *
     * @param models    all of them, each with another file or other textures than the rest. Those that are there stay, and show the
     *                  sections asked for now; those that are not among them go
     */
    void SetExtraModels(std::span<const ExtraModel> models);
    /// Whether it is an extra model of its parent.
    bool IsExtraModel() const {
        return this->m_onBody && this->m_attachParent;
    }
    /// Whether it is an extra model whose file cannot be used: its parent is whole without it.
    bool IsRefusedExtraModel() const;
    /// Finds which bones of its parent move it, once both are initialized.
    void JoinExtraModel();
    /// Takes the matrices of the bones of its parent, that has been animated before.
    void TakeBonesOfBody(uint32_t delta);
    void UnoptimizeVisibleGeometry();
    void Animate();
    void AttachToScene(CM2Scene* scene);
    void AttachToSceneRecursive(CM2Scene* scene);
    void GatherModelBatchesShadowMap(CModelBatchList& untextured, CModelBatchList& textured);

    /// How the shadow of a model changes by itself.
    enum SHADOW_CASTER : uint32_t {
        SHADOW_CASTER_NOT_LOADED = 0,
        SHADOW_CASTER_STILL = 1, // The same until the model is moved, faded or destroyed.
        SHADOW_CASTER_ANIMATED = 2,
    };

    /**
     * Initializes a loaded model as GatherModelBatchesShadowMap does, and tells whether its shadow can be kept. For a
     * still one, sets every bone matrix, that the frame may not have animated.
     */
    SHADOW_CASTER PrepareShadowCaster();
    uint32_t GetBillboardBoneCount() const;
    void CallCallbacks();
    void CallSequenceCallback(M2ModelCallback* entry);
    void CancelAllDeferredSequences();
    void CancelDeferredSequences(uint16_t boneIndex, bool primary);
    int32_t ProcessCallbacks();
    void SetBoneSequence(uint32_t boneId, uint32_t sequenceId, uint32_t variation, uint32_t time, float speed, int32_t blend, int32_t primary);
    void SetBoneSequenceDeferred(uint16_t sequenceIndex, uint16_t boneIndex, uint32_t time, float speed, M2SequenceFallback fallback, int32_t blend, int32_t primary, int32_t pickRandom);
    void UnsetBoneSequence(uint32_t boneId, int32_t blend, int32_t primary);
    void AnimateSM();
    /// No bone moves by itself or turns to the camera: all of them go where the model goes.
    bool HasStillBones() const;
    /// Puts every bone where the model is. Only for a model with still bones.
    void PlaceStillBones();
    void AttachToParent(CM2Model* parent, uint32_t id, const C3Vector* position, int32_t attachToRoot);
    C3Vector GetAttachmentPosition(uint32_t id);
    float GetAttachmentWorldScale(uint32_t id);
    C44Matrix GetAttachmentWorldTransform(uint32_t id);
    C3Vector GetEventPosition(uint32_t id);
    C44Matrix GetEventWorldTransform(uint32_t id);
    void AnimateAttachmentsMT();
    void ForceAnimate();
    uint32_t ProcessEventCallbacks(uint32_t boneIndex, uint32_t sequenceIndex, uint32_t timeOffset, uint32_t period, uint32_t startTime, uint32_t endTime, uint32_t callbackTime);
    void AnimateParticlesMT();
    BOOL HasDeferredSequence(uint16_t boneIndex, bool primary);
    uint32_t ProcessSequenceCallback(uint32_t boneIndex, uint32_t frame, uint32_t time, uint32_t lastFrame);
    void AnimateTextureTransformsMT();
    void FreeInternalResources();
    void GetCollisionFacets(const CAaBox& box, const C44Matrix& transform, TSGrowableArray<CFacet>& facets);
    CAaSphere GetCurrentBoundingSphere();
    uint32_t GetNumBatches();
    void GetSequenceInfo(uint32_t id, uint32_t variation, M2SequenceInfo& info);
    void OptimizeVisibleGeometry();
    void SetGeometryVisible(uint32_t first, uint32_t last, BOOL visible);
    /**
     * Shows the parts of a number when a newer file has none of another. A stock file is left as it is. Done once the file is read, in the
     * order of the calls, as SetGeometryVisible.
     *
     * @param missing  the number the file may lack
     * @param instead  the number of what is shown then
     */
    void ReplaceMissingGeometry(uint32_t missing, uint32_t instead);
    void SetGeosetVisibilityRange(uint32_t first, uint32_t last, BOOL visible);
    void FreeExternalResources();
    HCAMERA GetCameraById(uint32_t id);
    uint32_t GetNumCombinableDoodadBatches();
    uint32_t GetNumGeometryBatches();
    uint32_t GetNumPrimitives();
    BOOL HasCamera(uint32_t id);
    void SetEmittersEnabled(BOOL enabled);
    HCAMERA GetCameraByIndex(uint32_t cameraIndex); // Borrowed camera-service handle; the model retains ownership.
    uint32_t GetCurrentLightCount();
    uint32_t GetInstanceCountMax();
    BOOL HasLiveParticles();
    BOOL HasLiveRibbons();
    uint32_t IsLoaded(BOOL wait = 0, int32_t attachments = 0);
    /// The levels its textures and those of the models attached to it lack together (TextureLackedLevels).
    uint32_t LackedLevels() const;

    CM2Model* GetParent() const {
        return this->m_attachParent;
    }
    void LinkToAsyncHead(int32_t textures);
    void LinkToAsyncHeadRecursive(int32_t textures);
    void ReplaceParticleColor(uint32_t id, CImVector color0, CImVector color1, CImVector color2);
    void ReplaceTexture(uint32_t type, HTEXTURE texture);
    void SetAnimating(int32_t animating);
    void SetEventCallback(M2EventCallback callback, uint64_t param);
    void SetLightEnabled(uint32_t lightIndex, uint32_t enabled);
    void SetLoadedCallback(void (*callback)(CM2Model*, void*), void* arg);
    void SetRibbonsEnabled(uint32_t enabled);
    void SetSequenceCallback(M2SequenceCallback callback, uint64_t param);
    void SetWorldTransform(const C44Matrix& matrix);
    void SetWorldTransform(const C3Vector& position, float rotation, float scale);
    void SetWorldTransform(const C3Vector& position, float rotation, float scale, const C3Vector& up, uint32_t modelFlags);
    // INLINED (name inferred): asserted at M2Model.h:707 in 12213 and :631 in 3.0.
    void SetFadeAlpha(float alpha) {
        STORM_ASSERT(alpha >= 0.0f && alpha <= 1.0f);
        this->m_fadeAlpha = alpha;
    }
    // INLINED (name inferred): asserted at M2Model.h:634 in 3.0; 3.3.5a only passes constants, so 12213 folds the check away.
    void SetBaseAlpha(float alpha) {
        STORM_ASSERT(alpha >= 0.0f && alpha <= 1.0f);
        this->m_baseAlpha = alpha;
    }
    // INLINED (name inferred): asserted at M2Model.h:713 in 12213 and :637 in 3.0.
    void SetDiffuseTint(const C3Vector& color) {
        STORM_ASSERT(color.x >= 0.0f && color.x <= 1.0f);
        STORM_ASSERT(color.y >= 0.0f && color.y <= 1.0f);
        STORM_ASSERT(color.z >= 0.0f && color.z <= 1.0f);
        this->m_diffuseTintR = color.x;
        this->m_diffuseTintG = color.y;
        this->m_diffuseTintB = color.z;
    }
    // INLINED (name inferred): asserted at M2Model.h:716 in 12213 and :640 in 3.0.
    void SetEmissiveTint(const C3Vector& color) {
        STORM_ASSERT(color.x >= 0.0f && color.x <= 1.0f);
        STORM_ASSERT(color.y >= 0.0f && color.y <= 1.0f);
        STORM_ASSERT(color.z >= 0.0f && color.z <= 1.0f);
        this->m_emissiveTintR = color.x;
        this->m_emissiveTintG = color.y;
        this->m_emissiveTintB = color.z;
    }
    void UpdateLoaded();
    void WaitForLoad(const char* reason);
    /**
     * INLINED: blocks until the model's shared data is loaded and it is initialized.
     *
     * @return    false for a model that stays as it is: its file was refused, or nothing reads it yet. It has no bones then
     */
    bool EnsureInitialized() {
        if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
            this->WaitForLoad(nullptr);
        }

        return (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) != 0;
    }
    CParticleEmitter2* GetParticleEmitter(uint32_t particleIndex); // M2Model.inl
    /// How many there are: none before the model is initialized, and none for a file whose emitters are not drawn: ModelDraws::emitters.
    uint32_t GetParticleEmitterCount() const;
    void AddToHitList(uint32_t mode, uint32_t group, void* owner); // M2Model.inl
    void AnimateMT(const C44Matrix* view, const C3Vector& diffuse, const C3Vector& emissive, float parentEffectiveAlpha, float parentAlpha);
    void AnimateMTSimple(const C44Matrix* view, const C3Vector& diffuse, const C3Vector& emissive, float parentEffectiveAlpha, float parentAlpha);
    void AnimateParts();
    void AnimateRoot(uint32_t delta);
    void AnimateParticleEmitter(uint32_t index);
    void AnimateST();
    /** Whether the state of its attachment point keeps an attached model from being animated and drawn. */
    bool IsAttachmentHidden(const CM2Model* child) const; // M2Model.inl
    /**
     * The batches the model is drawn in: those of its file, or its own where it joins its parts. Of a model that is initialized, as all
     * that follows.
     */
    std::span<const ModelDrawnBatch> GetDrawnBatches() const;
    /// The sections ModelBatch::section names in GetDrawnBatches.
    std::span<const ModelSection> GetDrawnSections() const;
    /// The number in ModelDraws::drawn of one of GetDrawnBatches. All the parts it may join ask for the same.
    uint32_t GetDrawnPart(uint32_t batch) const;
    /// Whether the game shows the part a batch of GetDrawnBatches draws.
    bool IsBatchShown(const ModelBatch& batch) const;
    /**
     * The opacity of a batch: that of the model, of its colour and of its first texture, unless that one fades into the others. The last is
     * so in the file, for the models of the world as for those of a sky and whoever's programs draw them: no setting changes it.
     *
     * @param batch  one of GetDrawnBatches
     */
    float GetBatchAlpha(const ModelBatch& batch) const;
    /// The same for one of CM2Shared::GetSkin.
    float GetFileBatchAlpha(const ModelBatch& batch) const;
    int32_t GetRegionBounds(const ModelSection& section, CAaBox& box, C44Matrix& matrix);
    int32_t Initialize(CM2Scene* scene, CM2Shared* shared, CM2Model* source, uint32_t flags);
    int32_t InitializeLoaded();
    /** Whether its batches that allow it may be drawn together with those of other models of its file. */
    bool CanGroupBatches() const;
    /**
     * Whether a batch is drawn with those that are blended: its material is, or the one of the layer it lies on, or it fades.
     *
     * @param alpha  GetBatchAlpha
     */
    static bool IsBatchTransparent(const ModelData& data, const ModelBatch& batch, float alpha);
    /**
     * Finds the records of its textures, for GetMaterial. In each frame it is drawn in, on the main thread, once its textures are there.
     *
     * The records are left alone in a frame one of the textures it was given is written again in: that shows in all the draws of the
     * frame, the ones before too.
     */
    void UpdateMaterials(WorldRenderer& renderer);
    /**
     * What our own programs draw a batch with, on any thread, between UpdateMaterials and the next change of the model or the end of
     * the frame.
     *
     * @param batch  in GetDrawnBatches
     * @return with number 0 when the programs of the game have to draw it, as in a frame without UpdateMaterials
     */
    ModelMaterial GetMaterial(uint32_t batch, const ModelSection& section) const;
    void ReleaseMaterials();
    /// How often a model of any scene gave its records back, as when one of its own textures is replaced. For the main thread.
    static uint32_t MaterialReleases();
    BOOL IsBatchDoodadCompatible(const ModelBatch& batch);
    BOOL IsDrawable(int32_t a, int32_t b);
    void LinkToCallbackListTail();
    int32_t OnSequenceInterrupted(uint32_t boneId, uint16_t boneIndex);
    void ProcessCallbacksRecursive();
    void RenderBatchShadowMap(int32_t untextured, const ModelBatch& batch, const CModelBatchList& list, uint32_t index, const ModelSection& section, const ModelSection* prevSection);
    void RenderModelBatchesForProjectedTexture();
    int32_t Release();
    /**
     * Has the next draws read the vertices of its file, with the indices of the file or, for one that joins its parts, its own. On the main
     * thread, outside of the loops of Jobs.
     *
     * @return false when nothing of it can be drawn
     */
    bool SetBuffers();
    void SetPrimaryBoneSequence(uint16_t sequenceIndex, uint16_t boneIndex, M2SequenceFallback fallback, uint32_t time, float speed, int32_t blend);
    void SetSecondaryBoneSequence(uint16_t sequenceIndex, uint16_t boneIndex, M2SequenceFallback fallback, uint32_t time, float speed);
    void SetupLighting();
    void UnlinkFromCallbackList();
    void UpdateParticles(uint32_t index);

#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug features (M2Model_Debug.cpp): 0.5.3 Model* debug display, stripped from the 3.3.5 release build.
    static int32_t AnimateLogToggle(const char* fileName);
    static int32_t RenderSceneLogToggle(const char* fileName);
    void HideBounds();
    void ShowBoundingBox();
    void ShowBoundingSphere();
    BOOL IsShowingBoundingBox() const;
    BOOL IsShowingBoundingSphere() const;
    void DebugDraw(const C44Matrix& viewInv) const;
    static void SetDebugWorldCollision(BOOL mesh, BOOL aaBox);
    void ShowCollision(BOOL show);
    void ShowCollisionAaBox(BOOL show);
    void ShowHitTestGeometry();
    void HideHitTestGeometry();
    BOOL IsShowingHitTestGeometry() const;
    void ShowMaterialLayer(uint32_t material, uint32_t layer, BOOL show);
    void ShowUnselectable(uint8_t red, uint8_t green, uint8_t blue);
    void HideUnselectable();
    BOOL IsShowingUnselectable() const;
#endif
};

class M2SequenceFallback {
    public:
    enum Mode : uint16_t {
        MODE_NORMAL = 0,
        MODE_REVERSE = 1,
        MODE_FREEZE = 2,
        MODE_REVERSE_FREEZE = 3,
    };

    enum KeyPacking : int32_t {
        MODE_KEY_SHIFT = 16,
    };

    uint16_t m_id;
    Mode m_mode;
};

struct CM2SequencePlayBack : public TSLinkedNode<CM2SequencePlayBack> {
    public:
    // Deferred request flags; distinct from the flags of ModelSequence and retained as a raw 16-bit word.
    enum FLAGS : uint16_t {
        NONE = 0,
        BLEND = 1,
        PRIMARY = 2,
        PICK_RANDOM_VARIATION = 4,
        CANCELED = 8,
    };

    CM2Model* m_model;
    uint16_t m_boneIndex;
    uint16_t m_flags;
    uint32_t m_time;
    float m_speed;
    M2SequenceFallback m_fallback;
};

class M2ModelBoneSeq {
    public:
    uint32_t m_currentTime;
    uint16_t m_animIndex;
    uint16_t m_sourceBoneIndex;
    uint16_t m_sequenceIndex;
    uint8_t m_finished;
    uint8_t m_pickRandomVariation;
    uint32_t m_startTime;
    uint32_t m_endTime;
    float m_speed;
    float m_invSpeed;
    uint32_t m_startOffset;
    uint32_t m_repeatCount;

    M2ModelBoneSeq();
};

template <class T>
class M2ModelTrack {
    public:
    uint32_t m_currentKey;
    uint32_t m_secondaryKey;
    T m_currentValue;

    M2ModelTrack();
};

class M2ModelBone {
    public:
    M2ModelTrack<C3Vector> translation;
    M2ModelTrack<C4Quaternion> rotation;
    M2ModelTrack<C3Vector> scale;
    M2ModelBoneSeq sequence;
    M2ModelBoneSeq secondarySequence;
    C44Matrix* proceduralTransform;
    uint32_t flags;
    uint32_t sequenceId;
    uint16_t variationIndex;
    uint16_t activeNext;
    uint16_t* animListPrev;
    uint32_t blendEndTime;
    float invBlendDuration;
    float blendWeightMax;
    float blendFactor;

    M2ModelBone();
};

class M2ModelCamera {
    public:
    M2ModelTrack<C3Vector> m_positionTrack;
    M2ModelTrack<C3Vector> m_targetTrack;
    M2ModelTrack<float> m_rollTrack;
    M2ModelTrack<float> m_fieldOfViewTrack;
    HCAMERA m_camera;
};

class M2ModelColor {
    public:
    M2ModelTrack<C3Vector> m_colorTrack;
    M2ModelTrack<float> m_alphaTrack;
};

class M2ModelParticle {
    public:
    M2ModelTrack<float> m_speedTrack;
    M2ModelTrack<float> m_variationTrack;
    M2ModelTrack<float> m_latitudeTrack;
    M2ModelTrack<float> m_longitudeTrack;
    M2ModelTrack<float> m_gravityTrack;
    M2ModelTrack<float> m_lifeTrack;
    M2ModelTrack<float> m_emissionRateTrack;
    M2ModelTrack<float> m_widthTrack;
    M2ModelTrack<float> m_lengthTrack;
    M2ModelTrack<float> m_zsourceTrack;
    M2ModelTrack<uint8_t> m_visibilityTrack;
    uint8_t m_emitting;
    uint8_t m_active;
    uint8_t m_burstFired;
    uint8_t m_serialUpdate; // unused in the original. This frame's update was left to AnimateST.

    M2ModelParticle();
};

class M2ModelRibbon {
    public:
    M2ModelTrack<C3Vector> m_colorTrack;
    M2ModelTrack<float> m_alphaTrack;
    M2ModelTrack<float> m_heightAboveTrack;
    M2ModelTrack<float> m_heightBelowTrack;
    M2ModelTrack<uint16_t> m_textureSlotTrack;
    M2ModelTrack<uint8_t> m_visibilityTrack;
};

class M2ModelTextureTransform {
    public:
    M2ModelTrack<C3Vector> m_translation;
    M2ModelTrack<C4Quaternion> m_rotation;
    M2ModelTrack<C3Vector> m_scaling;
};

template <class T>
M2ModelTrack<T>::M2ModelTrack() {
    this->m_currentKey = 0;
    this->m_secondaryKey = 0;
    memset(&this->m_currentValue, 0, sizeof(T));
}

#include "engine/models/M2Scene.h"
#include "engine/models/M2Model.inl"
