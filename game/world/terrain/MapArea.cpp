#include "game/world/terrain/CMapArea.h"
#include "game/world/terrain/TerrainRead.h"
#include "game/world/map/MapDefs.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/IConsole.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/JobThreads.h"
#include "engine/storm/storm.h"
#include "engine/math/geometry/CiRect.h"
#include "engine/math/CImVector.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/device/CGxDevice.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/terrain/GroundDraw.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/terrain/TerrainChunkNumbers.h"
#include "game/world/terrain/TerrainSquares.h"
#include "game/world/map/Types.h"
#include "game/world/World.h"
#include <cmath>
#include "engine/math/cmath.h"
#include "game/world/liquid/CChunkLiquid.h"

/**
 * How a tile comes in.
 *
 * The file thread reads the bytes of its file into a block that a load owns. A job thread turns them into the
 * structures of the client, from that block and a copy of what it needs of the map, touching nothing else; while the
 * chunks are listened to it also makes the squares of those the view covers. The main thread then attaches the result
 * to the area: its textures, and later its chunks as the camera comes near.
 *
 * A load belongs to its area while the read runs. When the area goes first, the read is cancelled and the load goes
 * with the file object, once the threads have let go of it.
 */
struct TerrainTileLoad {
    /// The other files of a tile in several files: its textures, what is set on it, and what is seen of it from far.
    enum PART : uint32_t {
        PART_TEXTURES,
        PART_OBJECTS,
        PART_FAR_OBJECTS,
        PART_COUNT,
    };

    struct Part {
        /// Empty for a part the map names no file for.
        std::string name;
        std::unique_ptr<std::byte[]> bytes;
        uint32_t size = 0;
        /// The part has a name, and its file could not be opened or read.
        bool unread = false;

        /** Reads the whole file. A file that is not there, or cannot be read, leaves the part empty. */
        void Read() {
            SFileImpl* file = nullptr;

            if (this->name.empty()) {
                return;
            }

            if (!SFileOpenFile(this->name.c_str(), &file)) {
                this->unread = true;
                return;
            }

            const uint32_t fileSize = SFileGetFileSize(file, nullptr);
            this->bytes = std::make_unique_for_overwrite<std::byte[]>(fileSize ? fileSize : 1);
            this->size = SFileReadFile(file, this->bytes.get(), fileSize, nullptr, nullptr, 0) ? fileSize : 0;
            this->unread = fileSize && !this->size;
            SFileCloseFile(file);
        }
    };

    std::unique_ptr<std::byte[]> file;
    uint32_t size = 0;
    bool parsed = false;
    /// The map names the files of its tiles by number: a part with a name is then a file the map says is there.
    bool partsByNumber = false;
    Part parts[PART_COUNT];
    TerrainMapFacts facts;
    std::shared_ptr<TerrainTile> tile;
    ReadReport report;
    /// The chunks to make the squares of once the tile is read: none while nobody listens to the chunks.
    TerrainSquares::ChunkSet squaresWanted;
    /// Null when no chunk was wanted.
    std::shared_ptr<TerrainSquares::Ahead> squares;
    /// The main thread waits for the tile: it makes the squares that are not there yet with the loops of the frame.
    std::atomic<bool> hurry = false;

    /**
     * Makes the tile from its files, once the ground is read. The other files are read here, on the thread of the
     * job, so that one job has them all and the tile is attached once.
     */
    void Parse() {
        if (this->parsed) {
            return;
        }

        this->ParseFiles();

        if (this->tile && this->squaresWanted.any() && !this->hurry) {
            this->squares = std::make_shared<TerrainSquares::Ahead>(this->tile, this->facts.bigWeights);
            this->squares->Make(this->squaresWanted, &this->hurry);
        }

        this->parsed = true;
    }

    private:
    void ParseFiles() {

        const Bytes root(this->file.get(), this->size);

        // What the file holds decides, not the map nor the name: a tile in one file, or the ground of a tile in several.
        if (!IsModernTerrainRoot(root)) {
            this->tile = ReadTerrainTile(root, this->facts, this->report);
        } else {
            for (Part& part : this->parts) {
                part.Read();
            }

            if (!this->parts[PART_TEXTURES].size) {
                this->report = ReadReport();
                this->report.reason = "the textures of the tile could not be read";
            } else {
                TerrainTileFiles files;
                files.root = root;
                files.textures = Bytes(this->parts[PART_TEXTURES].bytes.get(), this->parts[PART_TEXTURES].size);
                files.objects = Bytes(this->parts[PART_OBJECTS].bytes.get(), this->parts[PART_OBJECTS].size);
                files.farObjects = Bytes(this->parts[PART_FAR_OBJECTS].bytes.get(), this->parts[PART_FAR_OBJECTS].size);
                this->tile = ReadModernTerrainTile(files, this->facts, this->report);
            }

            for (Part& part : this->parts) {
                part.bytes.reset();
            }
        }

        this->file.reset();
    }
};

struct TagText {
    char text[5];

    explicit TagText(uint32_t tag) : text{ static_cast<char>(tag >> 24), static_cast<char>(tag >> 16), static_cast<char>(tag >> 8), static_cast<char>(tag), 0 } {}
};

/**
 * Says what the reader of a tile found wrong or left aside: one line of the console for each kind, once for the
 * file. Called on the main thread, when what was read is attached.
 */
static void LogReport(const char* fileName, const ReadReport& report) {
    if (report.reason) {
        ConsoleWriteA("Tile refused: %s: %s%s%s", ERROR_COLOR, fileName, report.reason, report.chunk ? ", in " : "", report.chunk ? TagText(report.chunk).text : "");
    }

    if (report.unknownChunk) {
        ConsoleWriteA("Tile with a chunk no reader knows: %s: %s", WARNING_COLOR, fileName, TagText(report.unknownChunk).text);
    }
}

void CMapArea::Destroy() {
}

void CMapArea::Initialize() {
}

void CMapArea::FreeAsyncObject(CAsyncObject* object) {
    TerrainTileLoad* load = static_cast<TerrainTileLoad*>(object->userParseArg);
    AsyncFileReadDestroyObject(object);
    delete load;
}

bool CWorldScene::InsideFrustumRect(CiRect* rect) {
    return rect->minX <= CWorldScene::s_frustumChunkRect.maxX && rect->minY <= CWorldScene::s_frustumChunkRect.maxY && rect->maxX >= CWorldScene::s_frustumChunkRect.minX && rect->maxY >= CWorldScene::s_frustumChunkRect.minY;
}

void CMapArea::BatchChunks(const C2iVector& pos) {
    int32_t index = MAP_CHUNKS_PER_AREA_AXIS * pos.y + pos.x;

    CMapChunk* chunks[MAP_CHUNKS_PER_BATCH];
    chunks[0] = this->chunkTable[index];
    chunks[1] = this->chunkTable[index + MAP_CHUNKS_PER_AREA_AXIS];
    chunks[2] = this->chunkTable[index + 1];
    chunks[3] = this->chunkTable[index + MAP_CHUNKS_PER_AREA_AXIS + 1];

    for (int32_t i = 0; i < MAP_CHUNKS_PER_BATCH; i++) {
        if (!chunks[i]) {
            return;
        }
    }

    CMapChunk* topLeft = chunks[0];
    CMapChunk* bottomLeft = chunks[1];
    CMapChunk* topRight = chunks[2];
    CMapChunk* bottomRight = chunks[3];

    // Of two chunks the device may draw, one may be given back alone: they have to be drawn apart.
    const auto canMerge = [](CMapChunk* a, CMapChunk* b) { return CMapChunk::CanMergeChunkLayers(a, b) && (!GroundDraw::g_on || (a->layers.empty() && b->layers.empty())); };
    int32_t mergeLeft = canMerge(bottomLeft, topLeft);
    int32_t mergeRight = canMerge(bottomRight, topRight);
    int32_t mergeTop = canMerge(topRight, topLeft);
    int32_t mergeBottom = canMerge(bottomRight, bottomLeft);

    int32_t vertical = mergeRight + mergeLeft;
    int32_t horizontal = mergeBottom + mergeTop;

    if (vertical || horizontal) {
        int32_t firstPartner = 2;
        int32_t secondStart = 1;
        int32_t firstMerge = mergeTop;
        int32_t secondMerge = mergeBottom;
        uint8_t orientation = CMapRenderChunk::BATCH_FLAGS::BATCH_PAIR_HORIZONTAL;

        if (vertical > horizontal) {
            firstMerge = mergeLeft;
            firstPartner = 1;
            secondStart = 2;
            secondMerge = mergeRight;
            orientation = CMapRenderChunk::BATCH_FLAGS::BATCH_PAIR_VERTICAL;
        }

        if (firstMerge) {
            CMapRenderChunk* renderChunk = CMap::AllocRenderChunk();
            CMapChunk* partner = chunks[firstPartner];
            topLeft->m_renderChunk = renderChunk;
            renderChunk->AddBatch(topLeft, partner, &topLeft->topLeftCoords, orientation);
            partner->m_renderChunk = topLeft->m_renderChunk;
        }

        if (secondMerge) {
            CMapRenderChunk* renderChunk = CMap::AllocRenderChunk();
            CMapChunk* first = chunks[secondStart];
            first->m_renderChunk = renderChunk;
            renderChunk->AddBatch(first, bottomRight, &first->topLeftCoords, orientation);
            bottomRight->m_renderChunk = first->m_renderChunk;
        }
    }

    for (int32_t i = 0; i < 4; i++) {
        CMapChunk* chunk = chunks[i];

        if (!chunk->m_renderChunk) {
            chunk->AllocRenderChunkAndBatch();
        }
    }
}

void CMapArea::LoadTerrainTexture(CMapAreaTexture& mapAreaTexture, int32_t textureId) {
    STORM_ASSERT(mapAreaTexture.m_texture == NULL);

    bool shaders = g_theGxDevicePtr->Caps().m_texTarget[1] && g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Vertex] && g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Pixel];

    const uint32_t flags = this->tile->textures[textureId].flags;

    if (this->tile->textures[textureId].name == TerrainTexture::NO_NAME) {
        // A texture named by number is the file to draw, as it is. One no table names, or numbered 0, is drawn black.
        if (mapAreaTexture.m_texName[0]) {
            mapAreaTexture.m_texture = CMap::LoadTexture(mapAreaTexture.m_texName);
        } else {
            CImVector color;
            color.b = 0x00;
            color.g = 0x00;
            color.r = 0x00;
            color.a = 0xFF;
            mapAreaTexture.m_texture = TextureCreateSolid(color);
        }

        return;
    }

    // Without its file of shine and without pixel shaders, a layer is drawn black.
    if ((flags & TerrainTexture::F_NO_SPECULAR) || !CMap::enableSpecularTerrain) {
        if (!(flags & TerrainTexture::F_NO_SPECULAR) || shaders) {
            mapAreaTexture.m_texture = CMap::LoadTexture(mapAreaTexture.m_texName);
        } else {
            CImVector color;
            color.b = 0x00;
            color.g = 0x00;
            color.r = 0x00;
            color.a = 0xFF;
            mapAreaTexture.m_texture = TextureCreateSolid(color);
        }
    } else {
        char fileName[256];
        STORM_ASSERT((SStrLen(mapAreaTexture.m_texName) + 2) < sizeof(fileName));
        SStrCopy(fileName, mapAreaTexture.m_texName, STORM_MAX_STR);
        char* dot = SStrChrR(fileName, '.');
        STORM_ASSERT(dot);
        SStrCopy(dot, "_s.blp", STORM_MAX_STR);
        mapAreaTexture.m_texture = CMap::LoadTexture(fileName);
    }
}

HTEXTURE CMapArea::HeightTexture(uint32_t textureId) {
    if (this->m_heightTextures.empty()) {
        this->m_heightTextures.resize(this->tile->textures.size());
    }

    HeightTextureSlot& slot = this->m_heightTextures[textureId];

    if (!slot.asked) {
        slot.asked = true;
        const uint32_t file = this->tile->textures[textureId].heightFile;
        char name[260];

        // A file that is not there would give a texture of one colour, which says nothing of heights.
        if (file && CMap::PlacedFileName(*this->tile, file, TerrainTexture::NO_NAME, "blp", this, name, sizeof(name)) && SFile::FileExists(name)) {
            slot.texture = CMap::LoadTexture(name);
        }
    }

    return slot.texture;
}

void CMapArea::PurgeChunks(CiRect* chunkRect) {
    int32_t minY = chunkRect->minY - this->tileChunkIndex.y;
    int32_t minX = chunkRect->minX - this->tileChunkIndex.x;
    int32_t maxY = chunkRect->maxY - this->tileChunkIndex.y;
    int32_t maxX = chunkRect->maxX - this->tileChunkIndex.x;

    for (int32_t y = minY; y <= maxY; y++) {
        for (int32_t x = minX; x <= maxX; x++) {
            CMapChunk* chunk = this->chunkTable[MAP_CHUNKS_PER_AREA_AXIS * y + x];

            if (chunk) {
                this->chunkTable[MAP_CHUNKS_PER_AREA_AXIS * y + x] = nullptr;
                CMap::FreeBaseObjLink(chunk->m_parentLinkList.Head());
                CMapArea::PurgeChunk(chunk);
            }
        }
    }
}

CMapChunk* CMapArea::PrepareChunk(int32_t x, int32_t y) {
    STORM_ASSERT(GetChunk(x, y) == NULL);
    STORM_ASSERT(this->tile);

    int32_t index = x + MAP_CHUNKS_PER_AREA_AXIS * y;

    CMapChunk* chunk = CMap::AllocMapChunk();
    CMapBaseObjLink* link = CMap::AllocBaseObjLink(chunk);
    link->ref = this;
    this->chunkLinkList.LinkToTail(link);

    chunk->aIndex.x = x;
    chunk->flags = MAPOBJ_FLAG_NONE;
    chunk->aIndex.y = y;
    chunk->cOffset.x = x + this->tileChunkIndex.x;
    chunk->cOffset.y = y + this->tileChunkIndex.y;
    chunk->sOffset.x = 8 * (x + this->tileChunkIndex.x);
    chunk->sOffset.y = 8 * (y + this->tileChunkIndex.y);
    chunk->Create(*this->tile, this->tile->chunks[index]);

    return chunk;
}

void CMapArea::Update(int32_t addToScene, CiRect* chunkRect) {
    bool squaresMade = !TerrainChunkNumbers::g_listened;

    for (int32_t chunkY = chunkRect->minY; chunkY <= chunkRect->maxY; chunkY++) {
        int32_t localY = chunkY & MAP_CHUNK_INDEX_MASK;

        for (int32_t chunkX = chunkRect->minX; chunkX <= chunkRect->maxX; chunkX++) {
            int32_t localX = chunkX & MAP_CHUNK_INDEX_MASK;

            if (chunkX >= CWorld::gbChunkRect.minX && chunkX <= CWorld::gbChunkRect.maxX && chunkY >= CWorld::gbChunkRect.minY && chunkY <= CWorld::gbChunkRect.maxY) {
                CMapChunk** slot = &this->chunkTable[localX + MAP_CHUNKS_PER_AREA_AXIS * localY];
                CMapChunk* chunk = *slot;

                if (!chunk) {
                    if (!squaresMade) {
                        this->MakeSquaresNow(*chunkRect);
                        squaresMade = true;
                    }

                    this->PrepareChunk(localX, localY);
                    chunk = *slot;
                }

                if (addToScene && CWorldScene::InsideFrustumRect(chunkRect)) {
                    CWorldScene::AddMapChunk(chunk);
                    chunk->CullAndBucketChunk();
                }
            } else {
                CMapChunk* chunk = this->chunkTable[MAP_CHUNKS_PER_AREA_AXIS * localY + localX];

                if (chunk) {
                    this->chunkTable[MAP_CHUNKS_PER_AREA_AXIS * chunk->aIndex.y + chunk->aIndex.x] = nullptr;
                    CMap::FreeBaseObjLink(chunk->m_parentLinkList.Head());
                    CMapArea::PurgeChunk(chunk);
                }
            }
        }
    }

    TerrainSquares::EndNow();
}

/** The chunks of the area the view covers, and those it covers next. */
TerrainSquares::ChunkSet CMapArea::ChunksNearView() const {
    const CiRect& view = CWorld::gbChunkRect;
    const int32_t minX = std::max(view.minX - TerrainSquares::AHEAD - this->tileChunkIndex.x, 0);
    const int32_t minY = std::max(view.minY - TerrainSquares::AHEAD - this->tileChunkIndex.y, 0);
    const int32_t maxX = std::min(view.maxX + TerrainSquares::AHEAD - this->tileChunkIndex.x, MAP_CHUNKS_PER_AREA_AXIS - 1);
    const int32_t maxY = std::min(view.maxY + TerrainSquares::AHEAD - this->tileChunkIndex.y, MAP_CHUNKS_PER_AREA_AXIS - 1);
    TerrainSquares::ChunkSet around;

    for (int32_t y = minY; y <= maxY; y++) {
        for (int32_t x = minX; x <= maxX; x++) {
            around.set(static_cast<size_t>(MAP_CHUNKS_PER_AREA_AXIS * y + x));
        }
    }

    return around;
}

void CMapArea::MakeSquaresAhead() {
    const CiRect& view = CWorld::gbChunkRect;

    if (!TerrainChunkNumbers::g_listened || !this->tile || (view.minX == this->m_squaresView.minX && view.minY == this->m_squaresView.minY && view.maxX == this->m_squaresView.maxX && view.maxY == this->m_squaresView.maxY)) {
        return;
    }

    this->m_squaresView = view;
    TerrainSquares::ChunkSet wanted = this->ChunksNearView();

    for (int32_t index = 0; index < MAP_CHUNKS_PER_AREA; index++) {
        const size_t chunk = static_cast<size_t>(index);
        const int32_t x = this->tileChunkIndex.x + index % MAP_CHUNKS_PER_AREA_AXIS;
        const int32_t y = this->tileChunkIndex.y + index / MAP_CHUNKS_PER_AREA_AXIS;

        if (!wanted[chunk]) {
            if (this->m_squares) {
                TerrainSquares::FreeLater(this->m_squares->Take(static_cast<uint32_t>(index)));
            }
        } else if (this->chunkTable[index] || (x >= view.minX && x <= view.maxX && y >= view.minY && y <= view.maxY) || (this->m_squares && !this->m_squares->IsMissing(static_cast<uint32_t>(index)))) {
            // It lives, or is made with this very view, or has them or is about to.
            wanted.reset(chunk);
        }
    }

    if (wanted.none()) {
        return;
    }

    if (!this->m_squares) {
        this->m_squares = std::make_shared<TerrainSquares::Ahead>(this->tile, CMap::s_map.BigWeights());
    }

    JobThreads::Run([squares = this->m_squares, wanted] { squares->Make(wanted, nullptr); });
}

/** Has the squares made of the chunks of a rectangle that are made next and have none. */
void CMapArea::MakeSquaresNow(const CiRect& chunkRect) {
    const CiRect& view = CWorld::gbChunkRect;
    std::array<uint32_t, TerrainSquares::MOST_AT_ONCE> missing;
    uint32_t count = 0;

    for (int32_t y = std::max(chunkRect.minY, view.minY); y <= std::min(chunkRect.maxY, view.maxY); y++) {
        for (int32_t x = std::max(chunkRect.minX, view.minX); x <= std::min(chunkRect.maxX, view.maxX); x++) {
            const uint32_t index = static_cast<uint32_t>(MAP_CHUNKS_PER_AREA_AXIS * (y & MAP_CHUNK_INDEX_MASK) + (x & MAP_CHUNK_INDEX_MASK));

            if (!this->chunkTable[index] && TerrainSquares::Count(this->tile->chunks[index]) && !(this->m_squares && this->m_squares->IsReady(index)) && count < missing.size()) {
                missing[count++] = index;
            }
        }
    }

    if (count) {
        TerrainSquares::MakeNow(*this->tile, std::span<const uint32_t>(missing.data(), count), CMap::s_map.BigWeights());
    }
}

TerrainSquares::Memory CMapArea::TakeSquares(const CMapChunk& chunk) {
    return this->m_squares ? this->m_squares->Take(static_cast<uint32_t>(MAP_CHUNKS_PER_AREA_AXIS * chunk.aIndex.y + chunk.aIndex.x)) : nullptr;
}

void CMapArea::DropSquares() {
    if (this->m_squares) {
        this->m_squares->Abandon();
        TerrainSquares::FreeLater(std::move(this->m_squares));
    }

    this->m_squaresView.minX = NO_VIEW;
}

void CMapArea::LoadTextures() {
    int32_t streaming = SFile::IsStreamingMode();

    this->m_textures.m_chunk = 16;

    // The names of the textures named by number are kept here: the list does not grow once it is filled, so the
    // textures may point into it.
    size_t byNumber = 0;

    for (const TerrainTexture& texture : this->tile->textures) {
        byNumber += texture.name == TerrainTexture::NO_NAME;
    }

    this->m_textureNames.clear();
    this->m_textureNames.reserve(byNumber);

    for (const TerrainTexture& texture : this->tile->textures) {
        CMapAreaTexture* areaTexture = this->m_textures.New();
        areaTexture->m_texture = nullptr;

        if (texture.name == TerrainTexture::NO_NAME) {
            char name[260];
            CMap::PlacedFileName(*this->tile, texture.file, TerrainTexture::NO_NAME, "blp", this, name, sizeof(name));
            areaTexture->m_texName = this->m_textureNames.emplace_back(name).c_str();
        } else {
            areaTexture->m_texName = this->tile->Name(texture.name);
        }

        if (!streaming) {
            this->LoadTerrainTexture(this->m_textures.m_data[this->m_textures.Count() - 1], this->m_textures.Count() - 1);
        }
    }
}

/** Makes the area of a tile that was read; an area without ground of a tile that was refused. */
void CMapArea::Attach(std::shared_ptr<TerrainTile> read, std::shared_ptr<TerrainSquares::Ahead> squares) {
    STORM_ASSERT(CMap::bActive);
    STORM_ASSERT(!this->tile);

    this->tile = read ? std::move(read) : MakeEmptyTerrainTile();

    if (!this->tile) {
        // Not even a tile without ground could be made: there is no memory left to go on with.
        SErrDisplayAppFatal("No memory for the tile %d %d", this->index.x, this->index.y);
    }

    this->m_squares = std::move(squares);

    if (!TerrainChunkNumbers::g_listened) {
        // Who listened left while the tile was read.
        this->DropSquares();
    }

    this->LoadTextures();
}

void CMapArea::WaitLoad() {
    this->load->hurry = true;
    AsyncFileReadWait(this->asyncObject);
}

void CMapArea::CancelLoad() {
    if (this->asyncObject) {
        this->load->hurry = true;

        // A read the file thread still holds frees its load itself, once the thread has let go of it.
        if (AsyncFile::Cancel(this->asyncObject, CMapArea::FreeAsyncObject)) {
            delete this->load;
        }

        this->asyncObject = nullptr;
        this->load = nullptr;
    }
}

void CMapArea::ParseCallback(void* param) {
    static_cast<TerrainTileLoad*>(param)->Parse();
}

void CMapArea::PostloadCallback(void* param) {
    CMapArea* area = static_cast<CMapArea*>(param);

    const bool readFailed = area->asyncObject->readFailed != 0;
    AsyncFileReadDestroyObject(area->asyncObject);
    area->asyncObject = nullptr;

    std::unique_ptr<TerrainTileLoad> load(area->load);
    area->load = nullptr;
    load->Parse();

    if (readFailed) {
        // What was parsed is not the file: the reason is the read, not what the reader made of the buffer.
        load->tile.reset();
        load->squares.reset();
        load->report = ReadReport();
        load->report.reason = "the file could not be read";
    }

    char fileName[256];
    CMap::TileFileName(area->index.x, area->index.y, CMap::TILE_FILE_ROOT, fileName, sizeof(fileName));
    LogReport(fileName, load->report);

    // The ground is shown without what a file that could not be read sets on it, and the console says so. On a map
    // that names its tiles by their place, a tile without the file of what is seen from far is usual.
    static const char* const PART_TEXT[TerrainTileLoad::PART_COUNT] = { "textures", "buildings and models", "buildings and models seen from far" };

    for (uint32_t part = TerrainTileLoad::PART_OBJECTS; part < TerrainTileLoad::PART_COUNT; part++) {
        if (load->parts[part].unread && (part == TerrainTileLoad::PART_OBJECTS || load->partsByNumber)) {
            ConsoleWriteA("Tile without its %s: %s could not be read", WARNING_COLOR, PART_TEXT[part], load->parts[part].name.c_str());
        }
    }

    area->Attach(std::move(load->tile), std::move(load->squares));
}

CMapArea::CMapArea() {
    this->index.x = 0;
    this->index.y = 0;
    this->tileChunkIndex.x = 0;
    this->tileChunkIndex.y = 0;
    this->chunkLinkList.SetLinkOffset(offsetof(CMapBaseObjLink, refLink));
    this->load = nullptr;
    this->asyncObject = nullptr;
    this->m_squaresView.minX = NO_VIEW;
    memset(this->chunkTable, 0, sizeof(this->chunkTable));
}

void CMapArea::Load(const char* fileName) {
    STORM_ASSERT(!this->IsRequested());

    // A tile that cannot be opened is a tile without ground: it never closes the client.
    SFileImpl* file = nullptr;
    const uint32_t size = SFileOpenFile(fileName, &file) ? SFileGetFileSize(file, nullptr) : 0;

    if (!size) {
        // Nothing to read: the file thread is not asked for it.
        ReadReport report;
        report.reason = file ? "an empty file" : "the file could not be opened";

        if (file) {
            SFileCloseFile(file);
        }

        LogReport(fileName, report);
        this->Attach(nullptr, nullptr);
        return;
    }

    this->load = new TerrainTileLoad();
    this->load->facts = TerrainMapFacts(CMap::s_map);

    if (TerrainChunkNumbers::g_listened) {
        this->load->squaresWanted = this->ChunksNearView();
    }

    this->load->partsByNumber = CMap::s_map.filesByNumber;

    // The names of the other files, should the ground turn out to be that of a tile in several files.
    static constexpr CMap::TILE_FILE KINDS[TerrainTileLoad::PART_COUNT] = { CMap::TILE_FILE_TEXTURES, CMap::TILE_FILE_OBJECTS, CMap::TILE_FILE_FAR_OBJECTS };

    for (uint32_t part = 0; part < TerrainTileLoad::PART_COUNT; part++) {
        char name[256];

        if (CMap::TileFileName(this->index.x, this->index.y, KINDS[part], name, sizeof(name))) {
            this->load->parts[part].name = name;
        }
    }

    this->load->size = size;
    this->load->file = std::make_unique_for_overwrite<std::byte[]>(this->load->size);

    this->asyncObject = AsyncFileReadAllocObject();
    STORM_ASSERT(asyncObject);
    this->asyncObject->file = file;
    this->asyncObject->buffer = this->load->file.get();
    this->asyncObject->size = this->load->size;
    this->asyncObject->userArg = this;
    this->asyncObject->userPostloadCallback = &CMapArea::PostloadCallback;
    this->asyncObject->userParseCallback = &CMapArea::ParseCallback;
    this->asyncObject->userParseArg = this->load;
    AsyncFileReadObject(this->asyncObject, 0);
}

CMapArea::~CMapArea() {
    STORM_ASSERT(asyncObject == NULL);
    STORM_ASSERT(load == NULL);
}
