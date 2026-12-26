#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/C4Plane.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/services/Types.h"
#include "game/data/Types.h"
#include "game/world/lighting/DayNight.h"

/**
 * A building as the client holds it: what its files say, in the client's own shape.
 *
 * A reader fills these from one version of the file format (BuildingRead.h). Nothing here is the layout of a file:
 * lists have a length, a material and a face number are as wide as the largest file needs, and what a file lacks has
 * its neutral value. The drawing and the queries read these and never ask which file the building came from.
 *
 * A root and a group each own one block of memory; their spans point into it. A reader makes them on any thread. From
 * then on they belong to the main thread, which changes only what is marked as changed while the building lives.
 */

/** A file another one names: by its number, or by its place in the text of the building's own names. */
struct FileRef {
    static constexpr uint32_t NO_NAME = 0xFFFFFFFF;

    uint32_t id = 0;
    uint32_t name = NO_NAME;
};

enum class AssetState : uint8_t {
    Empty,
    Reading,
    Parsing,
    Waiting,
    Ready,
    Refused,
};

/** Why a file was refused, for the log and the check tools. The texts live as long as the program. */
struct ReadReport {
    /// The tag of the chunk the fault is in, as the client spells tags; 0 for the file as a whole.
    uint32_t chunk = 0;
    /// Null for a file that was read.
    const char* reason = nullptr;
    /// The first chunk no reader knows, 0 for none; set for a file that was read too.
    uint32_t unknownChunk = 0;
    /// The first chunk that is known, has something in it and is kept by no reader yet; 0 for none.
    uint32_t unreadChunk = 0;
};

using Bytes = std::span<const std::byte>;

/** The memory behind the spans of a root or of a group. */
struct BuildingBlock {
    struct Free {
        void operator()(std::byte* bytes) const;
    };

    std::unique_ptr<std::byte[], Free> bytes;
    size_t size = 0;
};

struct BuildingMaterial {
    static constexpr uint32_t MAX_TEXTURES = 9;

    enum FLAGS : uint32_t {
        F_UNLIT = 0x1,
        F_UNFOGGED = 0x2,
        F_UNCULLED = 0x4,
        UNKNOWN_0x08 = 0x8,
        F_SIDN = 0x10,
        F_WINDOW = 0x20,
        F_CLAMP_S = 0x40,
        F_CLAMP_T = 0x80,
    };

    /// The places of the textures the stock shaders use.
    enum MAPID : uint32_t {
        MAPID_DIFFUSE = 0,
        MAPID_ENV = 1,
        MAPID_THIRD = 2,
    };

    /// The shaders a file may name. The client has programs for the first seven; the others are held for the ones
    /// to come and are drawn as DIFFUSE until then.
    enum class FileShader : uint32_t {
        Diffuse = 0,
        Specular = 1,
        Metal = 2,
        Environment = 3,
        Opaque = 4,
        EnvironmentMetal = 5,
        TwoLayerDiffuse = 6,
        TwoLayerEnvironmentMetal = 7,
        TwoLayerTerrain = 8,
        DiffuseEmissive = 9,
        WaterWindow = 10,
        MaskedEnvironmentMetal = 11,
        EnvironmentMetalEmissive = 12,
        TwoLayerDiffuseOpaque = 13,
        SubmarineWindow = 14,
        TwoLayerDiffuseEmissive = 15,
        DiffuseTerrain = 16,
        AdditiveMaskedEnvironmentMetal = 17,
        TwoLayerDiffuseMod2x = 18,
        TwoLayerDiffuseMod2xNoAlpha = 19,
        TwoLayerDiffuseAlpha = 20,
        LowDetail = 21,
        Parallax = 22,
        /// Its six words after the third texture are textures too.
        NineTextures = 23,
        Count = 24,
    };

    uint32_t flags = 0;
    /// Zero for a material of NineTextures: the file has a texture there.
    uint32_t flags2 = 0;
    /// The shader the file names, as it is: FileShader when it is below Count.
    uint32_t fileShader = 0;
    /// The program the material is drawn with, one of the seven the client has. Changed when its textures are made:
    /// a shader that lacks its second texture falls back to an opaque one.
    uint32_t shader = 0;
    uint32_t blendMode = 0;
    uint32_t groundType = 0;
    uint8_t textureCount = 0;
    FileRef textureFiles[MAX_TEXTURES];
    /// Made on the main thread, when a group that uses the material is attached.
    HTEXTURE textures[MAX_TEXTURES] = {};
    CImVector sidnColor;
    /// The self-illumination of this frame, computed from sidnColor and the time of day.
    CImVector frameSidnColor;
    CImVector diffColor;
    /// Not a colour for a material of NineTextures: the file has a texture there.
    CImVector color2;

    /// The first of `textures` that is one: the file of a material of NineTextures may have none in that place.
    uint32_t FirstTexture() const {
        return this->fileShader == static_cast<uint32_t>(FileShader::NineTextures) && !this->textureFiles[0].id;
    }
};

struct BuildingGroupInfo {
    uint32_t flags = 0;
    /// The second flags of the group, when the root has them: BuildingGroup::FLAGS2.
    uint32_t flags2 = 0;
    /// The last level of detail the group has a file for, as the second facts of the root say: 0 for a root without
    /// second facts, which can name files of lower levels all the same. The client goes by the files named.
    uint16_t lastLevel = 0;
    /// The 16 bits after it in the file. What they mean is not known; they are held as they are.
    uint16_t unknownAfterLastLevel = 0;
    CAaBox boundingBox;
    /// Its name in the root's names; NO_NAME for none.
    uint32_t name = FileRef::NO_NAME;
};

struct BuildingPortal {
    uint32_t startVertex = 0;
    uint32_t count = 0;
    C4Plane plane;
};

/** A portal as one of the two groups it joins sees it. */
struct BuildingPortalRef {
    uint16_t portalIndex = 0;
    uint16_t groupIndex = 0;
    /// Which side of the portal's plane the group lies on: 1 or -1.
    int16_t side = 0;
};

struct BuildingLight {
    enum class Kind : uint8_t {
        Omni = 0,
        Spot = 1,
        Direct = 2,
        Ambient = 3,
    };

    Kind type = Kind::Omni;
    bool atten = false;
    CImVector color;
    C3Vector position;
    float intensity = 0.0f;
    C4Quaternion rotation;
    float attenStart = 0.0f;
    float attenEnd = 0.0f;
};

/**
 * A light of the newer kind: a point or a spot with two colours, a flicker and a texture it projects. BuildingLights.h
 * says what is drawn of it.
 */
struct BuildingNewLight {
    enum class Kind : uint32_t {
        Point = 0,
        Spot = 1,
    };

    enum FLAGS : uint32_t {
        /// The colour goes from innerColor to outerColor between blendStart and blendEnd; else it is innerColor.
        F_TWO_COLORS = 0x1,
        F_CASTS_SHADOWS = 0x2,
    };

    enum class Flicker : uint32_t {
        Off = 0,
        Sine = 1,
        Noise = 2,
        NoiseSteps = 3,
    };

    /// As the file has it: a kind this list does not name is neither.
    Kind type = Kind::Point;
    uint32_t flags = 0;
    int32_t lightIndex = 0;
    /// The doodad set the light belongs to, as the file has it: it may name a set the root does not have.
    int32_t doodadSet = 0;
    CImVector innerColor;
    CImVector outerColor;
    C3Vector position;
    /// Angles in radians: they turn a spot, and the texture of a point.
    C3Vector rotation;
    float attenStart = 0.0f;
    float attenEnd = 0.0f;
    float intensity = 0.0f;
    float blendStart = 0.0f;
    float blendEnd = 0.0f;
    float flickerIntensity = 0.0f;
    float flickerSpeed = 0.0f;
    Flicker flickerMode = Flicker::Off;
    /// The texture the light projects; a cube for a point. No file: none.
    FileRef cookie;
    /// For a spot: how fast it fades from its middle, and the angles where the fade starts and ends, in radians and from side to side.
    float falloff = 0.0f;
    float innerAngle = 0.0f;
    float outerAngle = 0.0f;
    /// Used by a light that casts shadows.
    float scale = 0.0f;
    /// Zero in the file means one.
    float intensityMultiplier = 1.0f;
};

/** A volume that gives the building its ambient colour, for one doodad set. Nothing reads them yet. */
struct BuildingAmbientVolume {
    enum FLAGS : uint32_t {
        /// color3 is used with color1.
        F_TWO_COLORS = 0x1,
    };

    C3Vector position;
    float start = 0.0f;
    float end = 0.0f;
    CImVector color1;
    CImVector color2;
    CImVector color3;
    uint32_t flags = 0;
    /// As the file has it: it may name a set the root does not have.
    uint16_t doodadSet = 0;
};

struct BuildingDoodadSet {
    char name[20] = {};
    uint32_t startIndex = 0;
    uint32_t count = 0;
};

struct BuildingDoodad {
    enum FLAGS : uint32_t {
        F_ACCEPT_PROJ_TEX = 0x1,
    };

    FileRef model;
    uint32_t flags = 0;
    C3Vector pos;
    C4Quaternion rot;
    float scale = 1.0f;
    CImVector color;
    /// What the colour is multiplied by; 1 in a file that has none.
    float colorScale = 1.0f;
};

/** A box of screen blockers a file may carry; the client draws nothing with them. */
struct BuildingVisibleBlock {
    uint32_t firstVertex = 0;
    uint32_t count = 0;
};

struct BuildingRoot {
    enum FLAGS : uint32_t {
        /// Vertex colours are not attenuated toward portals.
        NO_VERTEX_ATTENUATION = 0x1,
        /// Groups are drawn with the unified renderer.
        UNIFIED_RENDER = 0x2,
        /// The liquid of a group is a row of LiquidType and not one of the four old kinds.
        LIQUID_TYPE_IDS = 0x4,
        /// The vertex colours are as the client draws them. The alpha is left as the file has it in the stock files;
        /// in the newer ones it is still written outside the batches in between: see BuildingGroup::colors.
        NO_VERTEX_ALPHA_FIX = 0x8,
        /// The groups have files of lower levels of detail.
        HAS_LEVELS = 0x10,
        /// The lowest level is the one a group starts with.
        DEFAULT_LOWEST_LEVEL = 0x20,
    };

    BuildingBlock block;

    uint32_t flags = 0;
    uint32_t areaRootId = 0;
    static constexpr uint32_t MAX_LEVELS = 255;

    /// How many levels of detail the groups may have, the first included: 1 to MAX_LEVELS.
    uint8_t levels = 1;
    /// The files of the building are named by number: its textures, its doodads, its groups and its skybox.
    bool filesByNumber = false;
    CImVector ambientColor;
    CAaBox bounds;

    /// The texts other members point into with a FileRef's name or a group's name; ends with a zero.
    std::span<const char> names;
    /// Where the names the groups give for themselves are in names, with their closing zero.
    uint32_t groupNamesBase = 0;
    uint32_t groupNamesSize = 0;
    std::span<BuildingMaterial> materials;
    std::span<const BuildingGroupInfo> groups;
    /// The files of the groups when the root names them by number: those of every group for the first level of
    /// detail, then for the next. Without numbers the files follow from the root's name.
    std::span<const FileRef> groupFiles;
    std::span<const C3Vector> portalVertices;
    std::span<const BuildingPortal> portals;
    std::span<const BuildingPortalRef> portalRefs;
    std::span<const C3Vector> visibleBlockVertices;
    std::span<const BuildingVisibleBlock> visibleBlocks;
    std::span<const BuildingLight> lights;
    std::span<const BuildingNewLight> newLights;
    /// The ambient colour of the whole building for each doodad set, then the volumes that replace it in places.
    std::span<const BuildingAmbientVolume> globalAmbients;
    std::span<const BuildingAmbientVolume> ambients;
    std::span<const BuildingDoodadSet> doodadSets;
    std::span<const BuildingDoodad> doodads;
    std::span<const SMOFog> fogs;
    std::span<const C4Plane> convexVolumePlanes;
    FileRef skybox;

    /** The text a name points to; empty for none. */
    const char* Name(uint32_t name) const {
        return name < this->names.size() ? &this->names[name] : "";
    }

    /** The file of a group for a level of detail; no file for a level the group does not have. */
    FileRef GroupFile(size_t group, size_t level) const {
        const size_t at = level * this->groups.size() + group;
        return at < this->groupFiles.size() ? this->groupFiles[at] : FileRef();
    }

    bool HasSkybox() const {
        return this->skybox.id || *this->Name(this->skybox.name);
    }
};

/** Constants of a face; the faces themselves are lists in BuildingFaces. */
struct BuildingFace {
    enum FLAGS : uint16_t {
        F_TRANSITION = 0x01,
        F_NOCAMCOLLIDE = 0x02,
        F_DETAIL = 0x04,
        F_COLLISION = 0x08,
        F_HINT = 0x10,
        F_RENDER = 0x20,
        UNKNOWN_0x40 = 0x40, // Skipped by the queries that ask for walkable faces only.
        /// Set on a face while a query has it in its list, cleared when the query ends.
        F_COLLIDE_HIT = 0x80,
        /// The bits the stock files have; the queries compare what they ignore with these only.
        F_QUERY_MASK = 0xFF,
        /// The type of the ground comes from the group's own list and not from the material.
        F_OWN_GROUND_TYPE = 0x100,
    };

    /// Not in any file: a query asks to skip the faces whose material is blended, or those whose material is not.
    enum IGNORE_FLAGS : uint16_t {
        IGNORE_BLENDED = 0x100,
        IGNORE_OPAQUE = 0x200,
    };

    /// The material of a face that is for collision only.
    static constexpr uint16_t NO_MATERIAL = 0xFFFF;
};

/** All the faces of a group, one list for each field. A face is three corners; corner k of face f is 3 * f + k. */
struct BuildingFaces {
    /// One of the two is empty: the wide one is used only by a group with more vertices than 16 bits can name.
    std::span<const uint16_t> indices16;
    std::span<const uint32_t> indices32;
    /// Changed by the queries (F_COLLIDE_HIT), on the main thread.
    std::span<uint16_t> flags;
    std::span<const uint16_t> material;

    /// The type of the ground of the faces from groundTypeStart on, for those with F_OWN_GROUND_TYPE.
    std::span<const uint32_t> groundTypes;
    uint32_t groundTypeStart = 0;

    /** Three corners for each face: the reader keeps exactly that many, whatever the file holds. */
    uint32_t Count() const {
        return this->CornerCount() / 3;
    }

    uint32_t CornerCount() const {
        return static_cast<uint32_t>(this->indices16.size() + this->indices32.size());
    }

    /** False for a group of a lower level of detail: it has corners to draw, and neither flags nor materials. */
    bool HasFaceFacts() const {
        return !this->flags.empty();
    }

    /** Whether every corner fits the 16 bits of the device's index buffers: the reader keeps the narrow list then. */
    bool FitsCorners16() const {
        return this->indices32.empty();
    }

    /** The ground type a face gives by itself; false for a face that takes the one of its material. */
    bool OwnGroundType(uint32_t face, uint32_t& groundType) const {
        if (!(this->flags[face] & BuildingFace::F_OWN_GROUND_TYPE) || face < this->groundTypeStart || face - this->groundTypeStart >= this->groundTypes.size()) {
            return false;
        }

        groundType = this->groundTypes[face - this->groundTypeStart];
        return true;
    }

    /**
     * Writes the corners as 16 bit numbers, the width of the device's index buffers. A group that does not fit
     * (FitsCorners16) is not drawn until the device has wider ones, and gives no triangle to World::TriData.
     *
     * @param out   exactly CornerCount() long
     */
    void CopyCorners16(std::span<uint16_t> out) const {
        if (this->indices32.empty()) {
            std::copy_n(this->indices16.begin(), out.size(), out.begin());
            return;
        }

        // Never drawn: the block is filled so that nothing reads what was never written.
        std::fill(out.begin(), out.end(), uint16_t(0));
    }

    /** The vertex of a corner. */
    uint32_t Corner(uint32_t corner) const {
        return this->indices32.empty() ? this->indices16[corner] : this->indices32[corner];
    }
};

struct BuildingBatch {
    enum FLAGS : uint8_t {
        /// One bit for each view of the frame the batch was drawn in already.
        F_RENDERED = 0xF0,
    };

    CAaBox box;
    uint32_t indexStart = 0;
    uint32_t count = 0;
    uint32_t vertexStart = 0;
    uint32_t vertexEnd = 0;
    uint16_t material = 0;
    /// Changed while drawing.
    uint8_t flags = 0;
};

/** A light of a group itself, of the kind that came between the first lights and the newer ones. See BuildingLights.h. */
struct BuildingPointLight {
    CImVector color;
    C3Vector position;
    /// Full light up to here, none from attenEnd on.
    float attenStart = 0.0f;
    float attenEnd = 0.0f;
    float intensity = 0.0f;
};

/** The point lights of a group that go with one set of lights. */
struct BuildingPointLightSet {
    uint32_t first = 0;
    uint32_t count = 0;
};

struct BuildingLiquidVertex {
    /// What the eight bytes before the height mean depends on the liquid: flow for water, coordinates for magma.
    union {
        struct {
            uint8_t flow1;
            uint8_t flow2;
            uint8_t flow1Pct;
            uint8_t filler;
        } water;
        struct {
            int16_t s;
            int16_t t;
        } magma;
    };
    float height;
};

struct BuildingLiquidTile {
    enum FLAGS : uint8_t {
        LIQUID_TYPE_MASK = 0x0F,
        LIQUID_TYPE_NONE = 0x0F,
        FISHABLE_MASK = 0x40,
        SHARED_MASK = 0x80,
    };

    uint8_t flags;
};

/**
 * The liquid of a group: a grid of tiles with a vertex at each crossing.
 *
 * Unlike the liquid of a terrain chunk it has no limit of 8 by 8 tiles, lies anywhere in the group, and each tile may
 * carry one of the old liquid kinds.
 */
struct BuildingLiquid {
    /// The material of a liquid that names none the root has: such a liquid is held and queried, and is not drawn.
    static constexpr uint16_t NO_MATERIAL = 0xFFFF;

    uint32_t vertsX = 0;
    uint32_t vertsY = 0;
    uint32_t tilesX = 0;
    uint32_t tilesY = 0;
    C3Vector corner;
    uint16_t material = NO_MATERIAL;
    float minLevel = 0.0f;
    float maxLevel = 0.0f;
    std::span<const BuildingLiquidVertex> vertices;
    std::span<const BuildingLiquidTile> tiles;
    /// Where each vertex is in the group's space, made by the reader.
    std::span<const C3Vector> positions;

    bool Exists() const {
        return !this->vertices.empty();
    }
};

struct BuildingGroup {
    enum FLAGS : uint32_t {
        F_HAS_BSP_TREE = 0x1,
        F_HAS_VERTEX_COLORS = 0x4,
        F_EXTERIOR = 0x8,
        F_EXTERIOR_LIT = 0x40,
        F_UNREACHABLE = 0x80,
        F_SHOW_EXTERIOR_SKY = 0x100,
        F_HAS_LIGHT_REFS = 0x200,
        /// In a stock file: it has four chunks of bounding planes, which the client skips. In a newer one: the group
        /// has lower levels of detail.
        F_UNKNOWN_0x400 = 0x400,
        F_HAS_DOODAD_REFS = 0x800,
        F_HAS_LIQUID = 0x1000,
        F_UNKNOWN_0x2000 = 0x2000, // Such a group is skipped when the liquid at a point is asked.
        F_ALWAYS_DRAW = 0x10000,
        F_HAS_MORI_MORB = 0x20000, // The file then has triangle strips, which the client never draws.
        F_USE_SKYBOX = 0x40000,
        F_USE_ALTERNATE_LIQUID_TYPE = 0x80000,
        F_UNKNOWN_0x400000 = 0x400000,
        F_HAS_EXTRA_COLOR_VERTICES = 0x1000000,
        F_HAS_SECOND_TEXTURE_COORDS = 0x2000000,
        /// Said to make the group a screen blocker. Held and tested by nothing: the client makes a blocker of a
        /// group by its name only.
        F_ANTIPORTAL = 0x4000000,
        F_HAS_THIRD_TEXTURE_COORDS = 0x40000000,

        F_EXTERIOR_CLASSIFICATION_MASK = F_EXTERIOR | F_EXTERIOR_LIT,
    };

    enum FLAGS2 : uint32_t {
        F2_CAN_CUT_TERRAIN = 0x1,
        /// A room cut in pieces: the parent has the portals, the children are drawn when it is. Nothing follows the
        /// family yet.
        F2_SPLIT_PARENT = 0x40,
        F2_SPLIT_CHILD = 0x80,
    };

    /// The number of a group that is none.
    static constexpr uint16_t NO_GROUP = 0xFFFF;

    static constexpr uint32_t MAX_TEXTURE_COORDS = 4;

    BuildingBlock block;

    /// As the file has them, but for the bits that announce a list: those say what the group holds.
    uint32_t flags = 0;
    uint32_t flags2 = 0;
    /// 0 for the group itself, 1 and more for its files of lower detail.
    uint8_t level = 0;
    /// Of a split parent: its first child. Of a split child: its parent, and the next child. NO_GROUP for none.
    uint16_t splitParentOrFirstChild = NO_GROUP;
    uint16_t splitNextChild = NO_GROUP;
    /// The ambient colour of the group in place of the root's, when the file has one. White with full alpha is what
    /// the files hold for none.
    bool hasAmbientColor = false;
    CImVector ambientColor;
    uint32_t areaGroupId = 0;
    /// In the root's names.
    uint32_t name = FileRef::NO_NAME;
    CAaBox bounds;
    uint32_t portalStart = 0;
    uint32_t portalCount = 0;
    /// The batches come in this order: seen through, lit as inside, lit as outside.
    uint32_t transBatchCount = 0;
    uint32_t intBatchCount = 0;
    uint32_t extBatchCount = 0;
    uint8_t fogs[4] = {};
    /// As the file has it; what liquid it means is decided when the group is attached.
    uint32_t groupLiquid = 0;

    std::span<const C3Vector> positions;
    std::span<const C3Vector> normals;
    /// As many lists as the file has, each as long as positions.
    std::span<const C2Vector> texCoords[MAX_TEXTURE_COORDS];
    /// Empty, or as long as positions. Changed once on the main thread: the attenuation toward portals.
    /// In a newer file the alpha is how much of the light is the one of outside: 255 for a group outside, 0 for one
    /// inside, and as the file has it for the batches in between, the first ones, until the attenuation writes it.
    std::span<CImVector> colors;
    std::span<const CImVector> colors2;
    /// Weights more than colours, for the shaders Parallax and NineTextures; empty, or as long as positions.
    std::span<const CImVector> layerColors;
    BuildingFaces faces;
    std::span<const CAaBspNode> nodes;
    /// The faces of the leaves; one of the two is empty, as for the corners.
    std::span<const uint16_t> nodeFaces16;
    std::span<const uint32_t> nodeFaces32;
    std::span<BuildingBatch> batches;
    /// The batches of a group that cannot be drawn yet, moved here from batches when the group is attached: one
    /// with more vertices than the 16-bit corners of the device can name.
    std::span<BuildingBatch> undrawnBatches;
    /// What casts the shadow of the group, and what is drawn first to fill the depth: nothing reads them yet. Their
    /// boxes are empty.
    std::span<const BuildingBatch> shadowBatches;
    std::span<const BuildingBatch> prepassBatches;
    std::span<const uint16_t> lights;
    /// Into the root's newLights.
    std::span<const uint16_t> newLights;
    std::span<const BuildingPointLight> pointLights;
    std::span<const BuildingPointLightSet> pointLightSets;
    /// The fogs of the root that are volumes in this group.
    std::span<const uint16_t> fogVolumes;
    std::span<const uint16_t> doodads;
    BuildingLiquid liquid;

    /** A face of a leaf: node.faceStart + i for the i-th one. */
    uint32_t NodeFace(uint32_t at) const {
        return this->nodeFaces32.empty() ? this->nodeFaces16[at] : this->nodeFaces32[at];
    }
};
