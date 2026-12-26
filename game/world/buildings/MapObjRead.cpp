#include "game/world/buildings/BuildingRead.h"
#include "game/world/buildings/BuildingDraw.h"
#include "game/world/buildings/BuildingLights.h"
#include "engine/math/NTempest.h"
#include "engine/math/geometry/C3Ray.h"
#include "game/world/queries/AaBsp.h"
#include "engine/storm/storm.h"
#include "engine/graphics/device/BuildingFormulas.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/textures/Texture.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include "game/world/map/Types.h"
#include "game/world/lighting/DayNight.h"
#include "engine/services/AsyncFile.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "game/world/map/CMap.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjGroup.h"
#include "engine/services/WorldFileNames.h"
#include "game/world/liquid/KnownLiquidType.h"
#include "engine/console/IConsole.h"

/**
 * How a building's files come in.
 *
 * The file thread reads the bytes of a file into a block that a load owns. A job thread turns them into the
 * structures of the client, from that block and a copy of what it needs of the root, touching nothing else. The main
 * thread then attaches the result to the world: textures, liquid type, occluders, the lists of the map.
 *
 * A load belongs to its building while the read runs. When the building goes first, the read is cancelled and the
 * load goes with the file object, once the threads have let go of it.
 */

TSList<CMapObj, TSGetExplicitLink<CMapObj> > CMapObj::s_asyncLoadQueue = TSExplicitList<CMapObj, offsetof(CMapObj, asyncLoadLink)>();

TSList<CMapObjGroup, TSGetExplicitLink<CMapObjGroup> > CMapObj::s_loadedGroups = TSExplicitList<CMapObjGroup, offsetof(CMapObjGroup, asyncLoadLink)>();

struct BuildingRootLoad {
    std::unique_ptr<std::byte[]> file;
    uint32_t size = 0;
    bool parsed = false;
    std::unique_ptr<BuildingRoot> root;
    ReadReport report;

    void Parse() {
        if (!this->parsed) {
            this->root = ReadBuildingRoot(Bytes(this->file.get(), this->size), this->report);
            this->file.reset();
            this->parsed = true;
        }
    }
};

struct BuildingGroupLoad {
    std::unique_ptr<std::byte[]> file;
    uint32_t size = 0;
    bool parsed = false;
    BuildingRootFacts facts;
    /// The lamps of a newer root: the group names those that shine in it.
    std::vector<BuildingNewLight> rootLights;
    /// The level of detail of the file, and, of a lower one, the lamps the whole group names: most files of a lower level name none.
    uint8_t level = 0;
    std::vector<uint16_t> wholeLights;
    std::unique_ptr<BuildingGroup> group;
    /// See CMapObjGroup::lampColors.
    std::vector<CImVector> lampColors;
    /// See CMapObjGroup::doorColors.
    std::vector<CImVector> doorColors;
    ReadReport report;

    void Parse() {
        if (!this->parsed) {
            this->group = ReadBuildingGroup(Bytes(this->file.get(), this->size), this->facts, this->report, this->level);
            this->file.reset();

            if (this->group) {
                if (this->level && this->group->newLights.empty()) {
                    this->group->newLights = this->wholeLights;
                }

                this->lampColors = BuildingLampColors(this->rootLights, *this->group);

                // Without the fade toward the doors those of the vertices stay what the file has.
                const bool fades = this->facts.filesByNumber && !(this->facts.flags & BuildingRoot::NO_VERTEX_ATTENUATION);

                if (fades && this->group->transBatchCount && !this->group->colors.empty()) {
                    const std::span<const CImVector> colors = this->group->colors;
                    const std::span<const CImVector> atDoors = colors.first(size_t{ this->group->batches[this->group->transBatchCount - 1].vertexEnd } + 1);
                    this->doorColors.assign(atDoors.begin(), atDoors.end());
                }
            }

            this->parsed = true;
        }
    }
};

struct TagText {
    char text[5];

    explicit TagText(uint32_t tag) : text{ static_cast<char>(tag >> 24), static_cast<char>(tag >> 16), static_cast<char>(tag >> 8), static_cast<char>(tag), 0 } {}
};

/**
 * Says what the reader of a building file found wrong or left aside: one line of the console for each kind, once for
 * the file. Called on the main thread, when what was read is attached.
 */
static void LogReport(const char* fileName, const ReadReport& report) {
    if (report.reason) {
        ConsoleWriteA("Building file refused: %s: %s%s%s", ERROR_COLOR, fileName, report.reason, report.chunk ? ", in " : "", report.chunk ? TagText(report.chunk).text : "");
    }

    if (report.unknownChunk) {
        ConsoleWriteA("Building file with a chunk no reader knows: %s: %s", WARNING_COLOR, fileName, TagText(report.unknownChunk).text);
    }

    if (report.unreadChunk) {
        ConsoleWriteA("Building file with a chunk that is not read yet: %s: %s", WARNING_COLOR, fileName, TagText(report.unreadChunk).text);
    }
}

/** Says once for the file that some of its lamps never shine. */
template<class Holder>
static void LogLampsLeftOut(const char* fileName, const Holder& holder) {
    if (HasLampsOfOtherSets(holder)) {
        ConsoleWriteA("Building file with lights of a doodad set that is not the first: they are left out: %s", WARNING_COLOR, fileName);
    }
}

/**
 * The name of a texture of a material: the text its root has for it, or the name of its number. A texture named by
 * number that the archives do not have is no texture.
 *
 * @return    an empty text for none
 */
static const char* TextureName(const BuildingRoot& root, const FileRef& file, char* buffer, size_t bufferSize) {
    if (!file.id) {
        return root.Name(file.name);
    }

    WorldFileNames::Find(file.id, "blp", buffer, bufferSize);
    return SFile::FileExists(buffer) ? buffer : "";
}

void BuildingGroupFileName(const char* rootName, uint32_t group, uint32_t level, char* out, size_t outSize) {
    const char* const extension = strrchr(rootName, '.');
    const int stem = static_cast<int>(extension ? extension - rootName : strlen(rootName));

    if (level) {
        snprintf(out, outSize, "%.*s_%03u_lod%u.wmo", stem, rootName, group, level);
    } else {
        snprintf(out, outSize, "%.*s_%03u.wmo", stem, rootName, group);
    }
}

void CMapObj::ParseCallback(void* arg) {
    static_cast<BuildingRootLoad*>(arg)->Parse();
}

void CMapObjGroup::ParseCallback(void* arg) {
    static_cast<BuildingGroupLoad*>(arg)->Parse();
}

void CMapObj::AsyncFailedCallback(CAsyncObject* object) {
    BuildingRootLoad* load = static_cast<BuildingRootLoad*>(object->userParseArg);
    AsyncFileReadDestroyObject(object);
    delete load;
}

void CMapObjGroup::AsyncFailedCallback(CAsyncObject* object) {
    BuildingGroupLoad* load = static_cast<BuildingGroupLoad*>(object->userParseArg);
    AsyncFileReadDestroyObject(object);
    delete load;
}

void CMapObj::CancelLoad() {
    if (this->asyncObject) {
        if (AsyncFile::Cancel(this->asyncObject, CMapObj::AsyncFailedCallback)) {
            delete this->load;
        }

        this->asyncObject = nullptr;
        this->load = nullptr;
    }
}

void CMapObjGroup::CancelLoad() {
    if (this->asyncObject) {
        if (AsyncFile::Cancel(this->asyncObject, CMapObjGroup::AsyncFailedCallback)) {
            delete this->load;
        }

        this->asyncObject = nullptr;
        this->load = nullptr;
    }
}

void CMapObj::CreateMaterial(uint16_t materialId) {
    STORM_ASSERT(materialId < this->root->materials.size());

    BuildingMaterial& material = this->root->materials[materialId];

    if (material.textures[BuildingMaterial::MAPID_DIFFUSE]) {
        return;
    }

    char name1[260];
    char name2[260];
    const char* texture1 = TextureName(*this->root, material.textureFiles[BuildingMaterial::MAPID_DIFFUSE], name1, sizeof(name1));
    const char* texture2 = TextureName(*this->root, material.textureFiles[BuildingMaterial::MAPID_ENV], name2, sizeof(name2));

    if (!*texture1) {
        texture1 = "createcrappygreentexture.blp";

        // Its first texture is not a layer but what it reflects, and it may reflect nothing: the green one shows only where the
        // programs of the game draw it.
        if (material.fileShader == static_cast<uint32_t>(BuildingMaterial::FileShader::NineTextures)) {
            material.textureFiles[BuildingMaterial::MAPID_DIFFUSE] = FileRef();
        }
    }

    if (!CShaderEffect::s_enableShaders) {
        texture2 = "";
    }

    switch (material.shader) {
        case CMapObj::SHADER_TYPE::ENVIRONMENT:
        case CMapObj::SHADER_TYPE::ENVIRONMENT_METAL:
        case CMapObj::SHADER_TYPE::COMPOSITE:
            if (*texture2) {
                break;
            }

            material.shader = CMapObj::SHADER_TYPE::OPAQUE_EFFECT;
            texture2 = nullptr;
            break;

        case CMapObj::SHADER_TYPE::DIFFUSE:
        case CMapObj::SHADER_TYPE::SPECULAR:
        case CMapObj::SHADER_TYPE::METAL:
        case CMapObj::SHADER_TYPE::OPAQUE_EFFECT:
            texture2 = nullptr;
            break;

        default:
            STORM_ASSERT(0);
            break;
    }

    material.textures[BuildingMaterial::MAPID_DIFFUSE] = CMap::LoadTexture(texture1);

    if (texture2) {
        material.textures[BuildingMaterial::MAPID_ENV] = CMap::LoadTexture(texture2);
    } else {
        material.textures[BuildingMaterial::MAPID_ENV] = nullptr;
    }

    if (!this->root->filesByNumber) {
        return;
    }

    // The programs of the newer buildings read others too, for the shader the file names.
    for (uint32_t i = BuildingMaterial::MAPID_ENV; i < BuildingTextureCount(material.fileShader); i++) {
        if (!material.textures[i]) {
            const char* const texture = TextureName(*this->root, material.textureFiles[i], name2, sizeof(name2));
            material.textures[i] = *texture ? CMap::LoadTexture(texture) : nullptr;
        }
    }
}

CMapObjGroup* CMapObj::AttenTransVerts(CMapObjGroup* group) {
    group->runtimeFlags |= CMapObjGroup::RUNTIME_FLAGS::TRANS_VERTEX_ATTENUATION_HANDLED;

    // Without vertex colours there is nothing to attenuate.
    if (!group->transBatchCount || group->data->colors.empty()) {
        return group;
    }

    uint32_t vertexEnd = group->data->batches[group->transBatchCount - 1].vertexEnd;

    for (uint32_t i = 0; i <= vertexEnd; i++) {
        const C3Vector& vert = group->data->positions[i];
        CImVector& color = group->data->colors[i];
        float atten = 0.0f;

        if (group->portalCount) {
            uint32_t p;

            for (p = 0; p < static_cast<uint32_t>(group->portalCount); p++) {
                const BuildingPortalRef& ref = this->root->portalRefs[p + group->portalStart];
                const BuildingPortal& portal = this->root->portals[ref.portalIndex];
                C3Vector onPlane = vert;
                float side = portal.plane.n.z * vert.z + portal.plane.n.y * vert.y + portal.plane.n.x * vert.x + portal.plane.d;

                if (side > 0.001f) {
                    C3Vector end(vert.x - portal.plane.n.x, vert.y - portal.plane.n.y, vert.z - portal.plane.n.z);
                    NTempest::Intersect(C3Ray::FromStartEnd(vert, end, false), portal.plane, nullptr, &onPlane, 0.01f);
                } else if (side < -0.001f) {
                    C3Vector end(portal.plane.n.x + vert.x, portal.plane.n.y + vert.y, portal.plane.n.z + vert.z);
                    NTempest::Intersect(C3Ray::FromStartEnd(vert, end, false), portal.plane, nullptr, &onPlane, 0.01f);
                }

                const C3Vector* portalVerts = &this->root->portalVertices[portal.startVertex];
                float dist;

                if (NTempest::Intersect(onPlane, portalVerts, portal.count, portal.plane.n.MajorAxis())) {
                    dist = portal.plane.n.z * vert.z + portal.plane.n.y * vert.y + portal.plane.n.x * vert.x + portal.plane.d;

                    if (ref.side != 1) {
                        dist = dist * -1.0f;
                    }
                } else {
                    dist = NTempest::DistanceFromPolygonEdge(vert, portalVerts, portal.count);
                }

                if (this->root->groups[ref.groupIndex].flags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK) {
                    if (dist < 0.0f) {
                        dist = 0.0f;
                    }

                    float weight = 1.0f - dist * 0.15f;

                    if (weight > 0.001f) {
                        atten = weight + atten;
                    }
                } else if (dist > -1.0f && dist < 1.0f) {
                    atten = 0.0f;
                    break;
                }
            }

            if (p == static_cast<uint32_t>(group->portalCount)) {
                if (atten <= 0.001f) {
                    atten = 0.0f;
                } else if (atten > 1.0f) {
                    atten = 1.0f;
                }
            }
        }

        color.r = static_cast<uint8_t>(atten * (127.0f - color.r) + color.r);
        color.g = static_cast<uint8_t>(color.g + (127.0f - color.g) * atten);
        color.b = static_cast<uint8_t>(color.b + (127.0f - color.b) * atten);
        color.a = static_cast<uint8_t>(atten * 255.0f);
    }

    return group;
}

/** Makes the building of a root that was read; an empty building of a root that was refused. */
void CMapObj::AttachRoot(std::unique_ptr<BuildingRoot> read) {
    this->root = read ? std::move(read) : std::make_unique<BuildingRoot>();
    this->bbox = this->root->bounds;
    BuildingDraw::Prepare(*this->root);

    STORM_ASSERT(this->groups.empty());
    this->groups.resize(this->root->groups.size());

    for (CMapObjGroup*& group : this->groups) {
        group = CMap::AllocMapObjGroup();
        STORM_ASSERT(group);
    }

    this->isGroupLoaded = 1;
}

void CMapObj::PostloadCallback(void* arg) {
    CMapObj* mapObj = static_cast<CMapObj*>(arg);

    STORM_ASSERT(mapObj);

    AsyncFileReadDestroyObject(mapObj->asyncObject);
    mapObj->asyncObject = nullptr;
    mapObj->asyncLoadLink.Unlink();

    std::unique_ptr<BuildingRootLoad> load(mapObj->load);
    mapObj->load = nullptr;
    load->Parse();

    LogReport(mapObj->wmoName, load->report);

    if (load->root) {
        LogLampsLeftOut(mapObj->wmoName, *load->root);
    }

    mapObj->AttachRoot(std::move(load->root));
}

bool CMapObj::Read(char* fileName) {
    SStrCopy(this->wmoName, fileName, STORM_MAX_STR);

    SFileImpl* file = nullptr;

    if (CMap::SafeOpen(fileName, &file)) {
        SStrCopy(this->wmoName, fileName, STORM_MAX_STR);
    } else {
        CMap::SafeOpen("world\\wmo\\Dungeon\\test\\missingwmo.wmo", &file);
        SStrCopy(this->wmoName, "world\\wmo\\Dungeon\\test\\missingwmo.wmo", STORM_MAX_STR);
    }

    this->load = new BuildingRootLoad();
    this->load->size = SFileGetFileSize(file, nullptr);
    this->load->file = std::make_unique_for_overwrite<std::byte[]>(this->load->size);

    CAsyncObject* asyncObject = AsyncFileReadAllocObject();
    STORM_ASSERT(asyncObject);
    this->asyncObject = asyncObject;
    this->asyncObject->file = file;
    this->asyncObject->userArg = this;
    this->asyncObject->buffer = this->load->file.get();
    this->asyncObject->size = this->load->size;
    this->asyncObject->userPostloadCallback = CMapObj::PostloadCallback;
    this->asyncObject->userParseCallback = CMapObj::ParseCallback;
    this->asyncObject->userParseArg = this->load;
    this->asyncObject->priority = 124;
    AsyncFileReadObject(this->asyncObject, 0);

    CMapObj::s_asyncLoadQueue.LinkToTail(this);

    return true;
}

void CMapObjGroup::HandleAntiportal() {
    const BuildingGroup& group = *this->data;

    for (uint32_t i = 0; i < group.faces.Count(); i++) {
        const C3Vector* verts[3];
        verts[0] = &group.positions[group.faces.Corner(3 * i)];
        verts[1] = &group.positions[group.faces.Corner(3 * i + 1)];
        verts[2] = &group.positions[group.faces.Corner(3 * i + 2)];

        float height = (verts[1]->z + verts[2]->z + verts[0]->z) * 0.33333334f;
        uint32_t above[3];
        uint32_t count = 0;
        float bottom = height;

        for (uint32_t k = 0; k < 3; k++) {
            if (height < verts[k]->z) {
                above[count++] = k;
            } else {
                bottom = verts[k]->z;
            }
        }

        if (count >= 2) {
            CMapObjOccluder* occluder = CMapObj::AllocOccluder();
            occluder->m_start = *verts[above[0]];
            occluder->m_end = *verts[above[1]];
            occluder->m_bottom = bottom;
            this->m_occluderList.LinkToTail(occluder);
        }
    }

    this->extBatchCount = 0;
    this->intBatchCount = 0;
}

/**
 * Makes the group of a file that was read. A file that was refused gives a loaded group that holds nothing, so that
 * what waits for it goes on.
 */
void CMapObjGroup::Attach(std::unique_ptr<BuildingGroup> read) {
    CMapObj* mapObj = this->parent;
    STORM_ASSERT(mapObj);
    mapObj->m_mapObjGroupList.LinkToTail(this);

    this->data = read ? std::move(read) : std::make_unique<BuildingGroup>();
    mapObj->AddLamps(*this->data);

    // The device draws with corners of 16 bits. A group with more vertices than those can name answers the lines, and
    // is not drawn: its batches are set aside.
    if (!this->data->faces.FitsCorners16()) {
        uint32_t number = 0;

        while (number < mapObj->root->groups.size() && mapObj->groups[number] != this) {
            number++;
        }

        ConsoleWriteA("Building group not drawn, more vertices than the corners of the device can name: %s group %u", WARNING_COLOR, mapObj->wmoName, number);
        this->data->undrawnBatches = this->data->batches;
        this->data->batches = {};
        this->data->transBatchCount = 0;
        this->data->intBatchCount = 0;
        this->data->extBatchCount = 0;
    }

    const BuildingGroup& group = *this->data;
    const BuildingRoot& root = *mapObj->root;

    this->groupName = root.Name(group.name);
    this->flags = group.flags;

    if (!root.HasSkybox()) {
        this->flags &= ~BuildingGroup::F_USE_SKYBOX;
    }

    this->bbox = group.bounds;
    this->portalStart = group.portalStart;
    this->portalCount = group.portalCount;
    this->transBatchCount = group.transBatchCount;
    this->intBatchCount = group.intBatchCount;
    this->extBatchCount = group.extBatchCount;
    memcpy(this->fogs, group.fogs, sizeof(this->fogs));

    // A group that names a liquid and has no grid for it is full of that liquid: the queries answer so, and nothing
    // is drawn for it, since the liquid of a group is drawn from its grid.
    if (root.flags & BuildingRoot::LIQUID_TYPE_IDS) {
        this->liquidType = KnownLiquidType(this->GetLiquidType(group.groupLiquid));
    } else {
        int32_t liquidType = KnownLiquidType(this->GetLiquidType(group.groupLiquid == 15 ? 0 : group.groupLiquid + 1));
        this->liquidType = liquidType;
        STORM_ASSERT(!liquidType || !(group.flags & BuildingGroup::F_HAS_LIQUID));
    }

    if (!group.nodes.empty()) {
        this->aaBsp.Set(group.nodes.data(), static_cast<uint32_t>(group.nodes.size()), group.nodeFaces32.empty() ? group.nodeFaces16.data() : nullptr, group.nodeFaces32.empty() ? nullptr : group.nodeFaces32.data(), static_cast<uint32_t>(group.nodeFaces16.size() + group.nodeFaces32.size()), this->bbox);
    }

    if (group.flags & BuildingGroup::F_HAS_LIQUID) {
        this->liquidVerts.x = group.liquid.vertsX;
        this->liquidVerts.y = group.liquid.vertsY;
        this->liquidTiles.x = group.liquid.tilesX;
        this->liquidTiles.y = group.liquid.tilesY;
        this->liquidCorner = group.liquid.corner;
        this->liquidMaterialId = group.liquid.material;

        if (!this->liquidType) {
            this->liquidType = KnownLiquidType(this->GetLiquidType(this->FindLiquidType()));
        }

        this->liquidHeight = group.liquid.minLevel;
        this->liquidMaxHeight = group.liquid.maxLevel;
    }

    for (const BuildingBatch& batch : group.batches) {
        mapObj->CreateMaterial(batch.material);
    }

    this->runtimeFlags = (this->runtimeFlags & ~CMapObjGroup::RUNTIME_FLAGS::TRANS_VERTEX_ATTENUATION_HANDLED) | CMapObjGroup::RUNTIME_FLAGS::LOADED;

    if (root.flags & BuildingRoot::NO_VERTEX_ATTENUATION) {
        this->runtimeFlags |= CMapObjGroup::RUNTIME_FLAGS::TRANS_VERTEX_ATTENUATION_HANDLED;
    }

    if (!SStrCmp(this->groupName, "antiportal", STORM_MAX_STR)) {
        this->HandleAntiportal();
    }

    this->AttachBatches();
}

void CMapObjGroup::AttachLevel(std::unique_ptr<BuildingGroup> read) {
    CMapObj* const mapObj = this->parent;
    const CMapObjGroup& group = *this->whole;
    mapObj->m_mapObjGroupList.LinkToTail(this);
    this->runtimeFlags = (this->runtimeFlags & ~CMapObjGroup::RUNTIME_FLAGS::TRANS_VERTEX_ATTENUATION_HANDLED) | CMapObjGroup::RUNTIME_FLAGS::LOADED;

    if (!read || !read->faces.FitsCorners16() || read->batches.empty()) {
        return;
    }

    this->data = std::move(read);

    // The room is the same: its light too, where the file of the level says nothing of it.
    if (!this->data->hasAmbientColor) {
        this->data->hasAmbientColor = group.data->hasAmbientColor;
        this->data->ambientColor = group.data->ambientColor;
    }

    this->groupName = group.groupName;
    this->flags = this->data->flags & ~BuildingGroup::F_HAS_LIQUID;
    this->bbox = group.bbox;
    this->portalStart = group.portalStart;
    this->portalCount = group.portalCount;
    this->transBatchCount = this->data->transBatchCount;
    this->intBatchCount = this->data->intBatchCount;
    this->extBatchCount = this->data->extBatchCount;
    memcpy(this->fogs, group.fogs, sizeof(this->fogs));

    for (const BuildingBatch& batch : this->data->batches) {
        mapObj->CreateMaterial(batch.material);
    }

    if (mapObj->root->flags & BuildingRoot::NO_VERTEX_ATTENUATION) {
        this->runtimeFlags |= CMapObjGroup::RUNTIME_FLAGS::TRANS_VERTEX_ATTENUATION_HANDLED;
    }

    this->AttachBatches();
}

void CMapObjGroup::AttachBatches() {
    const BuildingGroup& group = *this->data;
    const BuildingRoot& root = *this->parent->root;
    this->runtimeFlags |= CMapObjGroup::RUNTIME_FLAGS::ALL_BATCHES_OPAQUE;

    // One format for all the newer groups, whatever their materials: fewer pipelines.
    if (root.filesByNumber) {
        this->runtimeFlags |= CMapObjGroup::RUNTIME_FLAGS::EXTENDED_VERTEX_FORMAT;
    }

    if (group.batches.empty()) {
        return;
    }

    this->indexMin = 0xFFFFFFFF;
    this->indexMax = 0;
    this->vertexMin = 0xFFFFFFFF;
    this->vertexMax = 0;

    bool drawn = false;

    for (const BuildingBatch& batch : group.batches) {
        if (root.materials[batch.material].blendMode) {
            this->runtimeFlags &= ~CMapObjGroup::RUNTIME_FLAGS::ALL_BATCHES_OPAQUE;
            break;
        }

        // A batch without a corner draws nothing and bounds nothing.
        if (!batch.count) {
            continue;
        }

        drawn = true;

        uint32_t indexEnd = batch.count + batch.indexStart - 1;

        if (this->vertexMax < batch.vertexEnd) {
            this->vertexMax = batch.vertexEnd;
        }

        if (this->vertexMin > batch.vertexStart) {
            this->vertexMin = batch.vertexStart;
        }

        if (this->indexMin > batch.indexStart) {
            this->indexMin = batch.indexStart;
        }

        if (this->indexMax < indexEnd) {
            this->indexMax = indexEnd;
        }
    }

    // Without one corner in all its batches there are no bounds to draw at once.
    if (!drawn) {
        this->runtimeFlags &= ~CMapObjGroup::RUNTIME_FLAGS::ALL_BATCHES_OPAQUE;
    }

    for (const BuildingBatch& batch : group.batches) {
        if (root.materials[batch.material].shader == CMapObj::SHADER_TYPE::COMPOSITE) {
            this->runtimeFlags |= CMapObjGroup::RUNTIME_FLAGS::EXTENDED_VERTEX_FORMAT;
            return;
        }
    }
}

void CMapObjGroup::AsyncPostloadCallback(void* arg) {
    CMapObjGroup* mapObjGroup = static_cast<CMapObjGroup*>(arg);
    STORM_ASSERT(mapObjGroup);

    std::unique_ptr<BuildingGroupLoad> load(mapObjGroup->load);
    mapObjGroup->load = nullptr;
    load->Parse();

    if (load->report.reason || load->report.unknownChunk || load->report.unreadChunk || (load->group && HasLampsOfOtherSets(*load->group))) {
        char fileName[512];
        SFile::GetActualFileName(mapObjGroup->asyncObject->file, fileName, sizeof(fileName));
        LogReport(fileName, load->report);

        if (load->group) {
            LogLampsLeftOut(fileName, *load->group);
        }
    }

    AsyncFileReadDestroyObject(mapObjGroup->asyncObject);
    mapObjGroup->asyncObject = nullptr;
    mapObjGroup->asyncLoadLink.Unlink();

    mapObjGroup->lampColors = std::move(load->lampColors);
    mapObjGroup->doorColors = std::move(load->doorColors);

    if (mapObjGroup->whole) {
        // They were lent for the colours of its vertices.
        if (load->group && !load->wholeLights.empty() && load->group->newLights.data() == load->wholeLights.data()) {
            load->group->newLights = {};
        }

        mapObjGroup->AttachLevel(std::move(load->group));
    } else {
        mapObjGroup->Attach(std::move(load->group));
    }
}

void CMapObj::ReadGroup(uint32_t index) {
    CMapObjGroup* group = this->groups[index];
    STORM_ASSERT(group);
    STORM_ASSERT(group->load == nullptr);
    STORM_ASSERT(group->asyncObject == nullptr);

    char fileName[sizeof(this->wmoName) + 16];
    const uint32_t fileId = this->root->GroupFile(index, 0).id;
    SFileImpl* file = nullptr;

    if (fileId) {
        WorldFileNames::Find(fileId, "wmo", fileName, sizeof(fileName));
    } else {
        BuildingGroupFileName(this->wmoName, index, 0, fileName, sizeof(fileName));
    }

    if (!this->root->filesByNumber) {
        CMap::SafeOpen(fileName, &file);
    } else if (!SFileOpenFile(fileName, &file)) {
        // A group of a newer building that the archives do not have is an empty group, as a refused one is.
        ConsoleWriteA("Building file missing: %s", ERROR_COLOR, fileName);
        group->parent = this;
        group->Attach(nullptr);
        return;
    }

    group->parent = this;
    this->StartRead(*group, file, 0);
    CMapObj::s_loadedGroups.LinkToTail(group);
}

void CMapObj::StartRead(CMapObjGroup& group, SFileImpl* file, uint8_t level) {
    group.load = new BuildingGroupLoad();
    group.load->size = SFileGetFileSize(file, nullptr);
    group.load->file = std::make_unique_for_overwrite<std::byte[]>(group.load->size);
    group.load->facts = BuildingRootFacts(*this->root);
    group.load->rootLights.assign(this->root->newLights.begin(), this->root->newLights.end());
    group.load->level = level;

    if (group.whole) {
        group.load->wholeLights.assign(group.whole->data->newLights.begin(), group.whole->data->newLights.end());
    }

    // From here on another thread may read the file: the load is whole.
    CAsyncObject* asyncObject = AsyncFileReadAllocObject();
    STORM_ASSERT(asyncObject);
    asyncObject->file = file;
    asyncObject->buffer = group.load->file.get();
    asyncObject->size = group.load->size;
    asyncObject->userArg = &group;
    asyncObject->userPostloadCallback = CMapObjGroup::AsyncPostloadCallback;
    asyncObject->userParseCallback = CMapObjGroup::ParseCallback;
    asyncObject->userParseArg = group.load;
    group.asyncObject = asyncObject;
    AsyncFileReadObject(asyncObject, 0);
}

/// Whether all the textures its batches are drawn with are there: a level has textures of its own, and is not shown without them.
static bool HasTextures(const BuildingRoot& root, const CMapObjGroup& group) {
    return std::ranges::all_of(group.data->batches, [&root](const BuildingBatch& batch) {
        const BuildingMaterial& material = root.materials[batch.material];
        return std::all_of(std::begin(material.textures) + material.FirstTexture(), std::end(material.textures), [](HTEXTURE texture) {
            return !texture || TextureGetGxTex(texture, 0, nullptr);
        });
    });
}

uint32_t CMapObj::AskGroupLevel(uint32_t index, uint32_t wanted, uint32_t shown) {
    CMapObjGroup* const group = this->groups[index];
    STORM_ASSERT(group && group->IsLoaded());

    // An empty group has nothing to show less of.
    if (!group->VertexCount()) {
        return 0;
    }

    for (uint32_t number = std::min<uint32_t>(wanted, this->root->levels - 1); number; number--) {
        const uint32_t fileId = this->root->GroupFile(index, number).id;

        if (!fileId) {
            continue;
        }

        group->levels.resize(std::max<size_t>(group->levels.size(), number));
        std::unique_ptr<CMapObjGroup>& level = group->levels[number - 1];

        if (!level) {
            char fileName[260];
            SFileImpl* file = nullptr;
            WorldFileNames::Find(fileId, "wmo", fileName, sizeof(fileName));
            level = std::make_unique<CMapObjGroup>();
            level->whole = group;
            level->parent = this;

            if (SFileOpenFile(fileName, &file)) {
                this->StartRead(*level, file, static_cast<uint8_t>(number));
            } else {
                level->AttachLevel(nullptr);
            }
        }

        if (!level->asyncObject && !level->VertexCount()) {
            continue;
        }

        if (!level->asyncObject && !level->hasTextures) {
            level->hasTextures = HasTextures(*this->root, *level);
        }

        // The level it is shown at may be gone too: a group that was freed and read again has none.
        return level->hasTextures ? number : this->GetGroupLevel(group, shown) != group ? shown : 0;
    }

    return 0;
}

CMapObjGroup* CMapObj::GetGroupLevel(CMapObjGroup* group, uint32_t level) const {
    if (!level || level > group->levels.size()) {
        return group;
    }

    CMapObjGroup* const lower = group->levels[level - 1].get();
    return lower && lower->hasTextures ? lower : group;
}
