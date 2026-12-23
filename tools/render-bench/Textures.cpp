#include <windows.h>
#include <winioctl.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <vector>
#include "engine/base/Handle.h"
#include "engine/base/Status.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/streaming/Streaming.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/images/MippedImg.h"
#include "engine/graphics/images/Types.h"
#include "engine/graphics/images/blp.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/math/C2Vector.h"
#include "engine/math/Color.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CRect.h"
#include "engine/math/geometry/CiRect.h"
#include "tools/render-bench/Startup.h"
#include "tools/render-bench/Textures.h"

namespace {

// ---- The files

enum class Kind {
    Raw,
    Dxt5,
    Bc5,
    Palette,
};

/// What is wrong with a file.
enum class Damage {
    None,
    /// It ends with its level of 4 texels, as some of the game do: its picture shows.
    TailCut,
    /// Its header has no level under 4 texels: its picture shows.
    TailEmpty,
    /// Its header has no second level.
    Empty,
    /// Its second level starts in the header.
    Inside,
    /// It ends in its header.
    Short,
    /// It ends in its first level.
    Cut,
    /// A size no picture has.
    Huge,
    /// A level that starts past the end.
    Offset,
    /// A format the client does not know.
    Format,
    /// Two of those it has a number for, and no texels.
    Format8,
    Format10,
};

struct File {
    const char* name;
    Kind kind;
    uint32_t side;
    bool levels = true;
    Damage damage = Damage::None;
    /// Not a square when it is not 0: one much wider has the colours of its top half alone, whatever its small levels lose.
    uint32_t height = 0;
};

const File FILES[] = {
    { "large-raw", Kind::Raw, 2048 },
    { "large-dxt5", Kind::Dxt5, 4096 },
    { "large-bc5", Kind::Bc5, 4096 },
    { "large-palette", Kind::Palette, 2048 },
    { "large-one-level", Kind::Raw, 1024, false },
    { "short", Kind::Raw, 64, true, Damage::Short },
    { "cut", Kind::Raw, 2048, true, Damage::Cut },
    { "huge", Kind::Raw, 64, true, Damage::Huge },
    { "offset", Kind::Dxt5, 256, true, Damage::Offset },
    { "format", Kind::Dxt5, 256, true, Damage::Format },
    { "format-8", Kind::Dxt5, 256, true, Damage::Format8 },
    { "format-10", Kind::Dxt5, 256, true, Damage::Format10 },
    { "empty", Kind::Dxt5, 256, true, Damage::Empty },
    { "inside", Kind::Dxt5, 256, true, Damage::Inside },
    { "tail-cut", Kind::Dxt5, 256, true, Damage::TailCut },
    { "tail-empty", Kind::Dxt5, 256, true, Damage::TailEmpty },
    // The widest a file can be, which is more than some cards take.
    { "wide", Kind::Dxt5, 32768, true, Damage::None, 64 },
};

/// Files that come again and again, each under the size the client reads at a time.
constexpr uint32_t STREAM_FILES = 6;
constexpr uint32_t STREAM_SIDE = 512;

using Color = std::array<uint8_t, 4>;

/// Of the four quarters, in the order of the bytes: blue, green, red, alpha. Each stands in 5, 6 and 5 bits as it is.
constexpr Color QUARTERS[4] = { { 0, 0, 255, 255 }, { 255, 0, 0, 255 }, { 0, 255, 255, 255 }, { 255, 255, 255, 255 } };
/// What the client gives for a texture it could not make.
constexpr Color REFUSED = { COLOR_GREEN_BGRA };

bool IsWide(uint32_t width, uint32_t height) {
    return width >= height * 8;
}

uint32_t Quarter(uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    return (x * 2 >= width ? 1 : 0) + (y * 2 >= height && !IsWide(width, height) ? 2 : 0);
}

bool HasTail(const File& file) {
    return file.damage != Damage::TailCut && file.damage != Damage::TailEmpty;
}

bool IsRefused(const File& file) {
    return file.damage != Damage::None && HasTail(file);
}

/**
 * What a quarter of a file looks like.
 *
 * @param isLast  drawn so small that only the last level shows, which is a block of one colour
 */
Color Seen(const File& file, uint32_t quarter, bool isLast) {
    if (IsRefused(file)) {
        return REFUSED;
    }

    const Color& color = QUARTERS[isLast ? 0 : file.height && IsWide(file.side, file.height) ? quarter & 1 : quarter];
    return file.kind == Kind::Bc5 ? Color{ 255, color[1], color[2], 255 } : color;
}

void AppendLevel(std::vector<uint8_t>& bytes, Kind kind, uint32_t width, uint32_t height) {
    if (kind == Kind::Dxt5 || kind == Kind::Bc5) {
        const uint32_t columns = std::max(width / 4, 1u);
        const uint32_t rows = std::max(height / 4, 1u);

        for (uint32_t y = 0; y < rows; y++) {
            for (uint32_t x = 0; x < columns; x++) {
                const Color& color = QUARTERS[Quarter(x, y, columns, rows)];
                const uint16_t value = static_cast<uint16_t>((color[2] >> 3) << 11 | (color[1] >> 2) << 5 | color[0] >> 3);
                const uint8_t low = static_cast<uint8_t>(value);
                const uint8_t high = static_cast<uint8_t>(value >> 8);

                if (kind == Kind::Bc5) {
                    bytes.insert(bytes.end(), { color[2], color[2], 0, 0, 0, 0, 0, 0, color[1], color[1], 0, 0, 0, 0, 0, 0 });
                    continue;
                }

                bytes.insert(bytes.end(), { 255, 255, 0, 0, 0, 0, 0, 0, low, high, low, high, 0, 0, 0, 0 });
            }
        }

        return;
    }

    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            const uint32_t quarter = Quarter(x, y, width, height);

            if (kind == Kind::Palette) {
                bytes.push_back(static_cast<uint8_t>(quarter));
            } else {
                bytes.insert(bytes.end(), QUARTERS[quarter].begin(), QUARTERS[quarter].end());
            }
        }
    }

    if (kind == Kind::Palette) {
        bytes.insert(bytes.end(), static_cast<size_t>(width) * height, 255);
    }
}

bool WriteBlp(const File& file, const std::string& path) {
    const uint32_t height = file.height ? file.height : file.side;
    BLPHeader header = {};
    header.magic = BLP_MAGIC_BLP2;
    header.formatVersion = 1;
    header.colorEncoding = file.kind == Kind::Raw ? COLOR_RAW : file.kind == Kind::Palette ? COLOR_PAL : COLOR_DXT;
    header.alphaSize = ALPHA_8;
    header.preferredFormat = static_cast<uint8_t>(file.kind == Kind::Dxt5 ? PIXEL_DXT5 : file.kind == Kind::Bc5 ? PIXEL_BC5 : PIXEL_ARGB8888);
    header.hasMips = file.levels;
    header.width = file.side;
    header.height = height;

    for (uint32_t i = 0; i < std::size(QUARTERS); i++) {
        header.m_extended.m_palette[i] = { QUARTERS[i][0], QUARTERS[i][1], QUARTERS[i][2], 0 };
    }

    std::vector<uint8_t> levels;
    levels.reserve(static_cast<size_t>(file.side) * height * 6);

    for (uint32_t level = 0; level < (file.levels ? CalcLevelCount(file.side, height) : 1); level++) {
        const size_t start = levels.size();
        const bool isTail = file.side >> level < 4;

        if (!HasTail(file) && isTail) {
            // Of a cut file, the header still has them.
            header.mipOffsets[level] = file.damage == Damage::TailCut ? static_cast<uint32_t>(sizeof(header) + start) : 0;
            header.mipSizes[level] = file.damage == Damage::TailCut ? 16 : 0;
            continue;
        }

        AppendLevel(levels, file.kind, std::max(file.side >> level, 1u), std::max(height >> level, 1u));
        header.mipOffsets[level] = static_cast<uint32_t>(sizeof(header) + start);
        header.mipSizes[level] = static_cast<uint32_t>(levels.size() - start);
    }

    size_t headerBytes = sizeof(header);

    switch (file.damage) {
        case Damage::Short:
            headerBytes = 100;
            levels.clear();
            break;
        case Damage::Cut:
            levels.resize(5u << 20);
            break;
        case Damage::Offset:
            header.mipOffsets[1] = 0xFFFFFFF0;
            break;
        case Damage::Format:
            header.preferredFormat = 77;
            break;
        case Damage::Format8:
            header.preferredFormat = 8;
            break;
        case Damage::Format10:
            header.preferredFormat = 10;
            break;
        case Damage::Empty:
            header.mipSizes[1] = 0;
            break;
        case Damage::Inside:
            header.mipOffsets[1] = 16;
            break;
        default:
            break;
    }

    FILE* out = fopen(path.c_str(), "wb");

    if (!out) {
        return false;
    }

    fwrite(&header, 1, headerBytes, out);
    fwrite(levels.data(), 1, levels.size(), out);
    bool written = fclose(out) == 0;

    if (file.damage == Damage::Huge) {
        // Without the room on the disk: only its size is large.
        const HANDLE handle = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        DWORD returned = 0;
        LARGE_INTEGER size;
        size.QuadPart = 0xF0000000;
        written = DeviceIoControl(handle, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &returned, nullptr) && SetFilePointerEx(handle, size, nullptr, FILE_BEGIN) && SetEndOfFile(handle);
        CloseHandle(handle);
    }

    return written;
}

/** A path that starts so is taken from the disk, in the folder of the run. */
std::string LooseName(const std::string& name) {
    return "\\\\textures\\" + name + ".blp";
}

bool WriteFiles() {
    CreateDirectoryA("textures", nullptr);
    bool written = true;

    for (const File& file : FILES) {
        written = WriteBlp(file, std::string("textures\\") + file.name + ".blp") && written;
    }

    for (uint32_t i = 0; i < STREAM_FILES; i++) {
        written = WriteBlp({ "", Kind::Raw, STREAM_SIDE }, "textures\\stream-" + std::to_string(i) + ".blp") && written;
    }

    char folder[MAX_PATH] = {};
    GetCurrentDirectoryA(sizeof(folder), folder);
    SFile::SetBasePath((std::string(folder) + "\\").c_str());
    return written;
}

// ---- What is asked of the client

HTEXTURE s_textures[std::size(FILES)];
HTEXTURE s_stream[STREAM_FILES];
bool s_right = true;

void Expect(bool condition, const std::string& what) {
    printf("%s: %s\n", condition ? "ok" : "WRONG", what.c_str());
    fflush(stdout);
    s_right = s_right && condition;
}

/** @param wrap  0 to 3: the same file with other flags is another texture */
HTEXTURE Ask(const std::string& name, uint32_t wrap = 0) {
    CStatus status;
    return TextureCreate(LooseName(name).c_str(), CGxTexFlags(GxTex_LinearMipLinear, wrap & 1, wrap >> 1 & 1), &status, 1);
}

void Close(HTEXTURE& texture) {
    if (texture) {
        HandleClose(std::bit_cast<HOBJECT>(texture));
        texture = nullptr;
    }
}

/** Those that came are dropped and asked for again, so that there are always more than the client reads at a time. */
void KeepStreaming() {
    for (uint32_t i = 0; i < STREAM_FILES; i++) {
        if (!s_stream[i] || TextureIsLoaded(s_stream[i])) {
            Close(s_stream[i]);
            s_stream[i] = Ask("stream-" + std::to_string(i));
        }
    }
}

bool AllLoaded() {
    return std::all_of(std::begin(s_textures), std::end(s_textures), [](HTEXTURE texture) { return TextureIsLoaded(texture); });
}

// ---- What is seen

/// Pixels of a square of the picture, and of the drawings under each other in two of them: the first shows the large levels,
/// the second the small ones, and the third those that a file without a tail does not have.
constexpr int32_t CELL = 150;
constexpr int32_t SIDES[3] = { 128, 16, 2 };
constexpr int32_t TOPS[3] = { 0, CELL, CELL + 50 };
constexpr const char* SIZE_NAMES[3] = { ", large", ", small", ", without its tail" };
constexpr int32_t COLUMNS = 10;

int32_t Left(uint32_t file) {
    return static_cast<int32_t>(file) % COLUMNS * CELL;
}

int32_t Top(uint32_t file, int32_t size) {
    return static_cast<int32_t>(file) / COLUMNS * 2 * CELL + TOPS[size];
}

int32_t Sizes(const File& file) {
    return HasTail(file) ? 2 : 3;
}

void DrawSquare(CGxTex* texture, int32_t left, int32_t top, int32_t side) {
    static const C2Vector TEXCOORDS[4] = { { 0.0f, 0.0f }, { 0.0f, 1.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f } };
    static const uint16_t INDICES[4] = { 0, 1, 2, 3 };
    const float x = static_cast<float>(left);
    const float y = static_cast<float>(top);
    const float size = static_cast<float>(side);
    const C3Vector vertices[4] = { { x, y, 0.0f }, { x, y + size, 0.0f }, { x + size, y, 0.0f }, { x + size, y + size, 0.0f } };
    const CImVector white = { 0xFF, 0xFF, 0xFF, 0xFF };
    GxRsSet(GxRs_Texture0, texture);
    GxPrimLockVertexPtrs(4, vertices, sizeof(C3Vector), nullptr, 0, &white, 0, nullptr, 0, TEXCOORDS, sizeof(C2Vector), nullptr, 0);
    GxDrawLockedElements(GxPrim_TriangleStrip, 4, INDICES);
    GxPrimUnlockVertexPtrs();
}

/** Draws every texture and looks at the middle of its quarters. */
void Look(const char* when) {
    CRect window = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_theGxDevicePtr->CapsWindowSize(window);
    CiRect rect;
    rect.minX = 0;
    rect.minY = 0;
    rect.maxX = static_cast<int32_t>(window.maxX - window.minX);
    rect.maxY = static_cast<int32_t>(window.maxY - window.minY);

    C44Matrix projection;
    GxuXformCreateOrtho(0.0f, static_cast<float>(rect.maxX), static_cast<float>(rect.maxY), 0.0f, -1.0f, 1.0f, projection);
    GxXformSetViewport(0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);
    GxXformSetProjection(projection);
    GxXformSetView(C44Matrix());
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, { 0x40, 0x40, 0x40, 0xFF });
    g_theGxDevicePtr->RsPush();
    GxRsSet(GxRs_Lighting, 0);
    GxRsSet(GxRs_Fog, 0);
    GxRsSet(GxRs_BlendingMode, GxBlend_Opaque);
    GxRsSet(GxRs_DepthTest, 0);
    GxRsSet(GxRs_DepthWrite, 0);
    GxRsSet(GxRs_Culling, 0);

    for (uint32_t i = 0; i < std::size(FILES); i++) {
        for (int32_t size = 0; size < Sizes(FILES[i]); size++) {
            DrawSquare(TextureGetGxTex(s_textures[i], 1, nullptr), Left(i), Top(i, size), SIDES[size]);
        }
    }

    g_theGxDevicePtr->RsPop();
    TSGrowableArray<CImVector> pixels;
    GxReadPixels(rect, pixels);

    if (pixels.Count() != static_cast<uint32_t>(rect.maxX * rect.maxY)) {
        Expect(false, std::string(when) + ": the device gives a picture");
        return;
    }

    for (uint32_t i = 0; i < std::size(FILES); i++) {
        for (int32_t size = 0; size < Sizes(FILES[i]); size++) {
            std::string seen;
            bool right = true;

            for (int32_t quarter = 0; quarter < 4; quarter++) {
                const int32_t x = Left(i) + SIDES[size] / 4 + (quarter & 1) * SIDES[size] / 2;
                const int32_t y = Top(i, size) + SIDES[size] / 4 + (quarter >> 1) * SIDES[size] / 2;
                const CImVector& pixel = pixels[static_cast<uint32_t>(y * rect.maxX + x)];
                const Color expected = Seen(FILES[i], static_cast<uint32_t>(quarter), size == 2);
                right = right && abs(pixel.b - expected[0]) <= 2 && abs(pixel.g - expected[1]) <= 2 && abs(pixel.r - expected[2]) <= 2;
                char text[16];
                snprintf(text, sizeof(text), " %02x%02x%02x", pixel.r, pixel.g, pixel.b);
                seen += text;
            }

            Expect(right, std::string(when) + ": " + FILES[i].name + (IsRefused(FILES[i]) ? " is refused" : " shows its picture") + SIZE_NAMES[size] + (right ? "" : ":" + seen));
        }
    }
}

// ---- The frames

constexpr uint32_t FRAME_LIMIT = 1200;
/// Rounds of textures dropped before, while and after their files are read.
constexpr uint32_t DROPS = 24;
/// Frames in which a large file must come, whatever small ones are put before it.
constexpr uint32_t PASS_LIMIT = 120;

enum STEP {
    STEP_ASK,
    STEP_LOAD,
    STEP_BASE_MIP,
    STEP_NO_BASE_MIP,
    STEP_DROP,
    STEP_PASS,
    STEP_ASK_AGAIN,
    STEP_LOAD_AGAIN,
    STEP_LEAVE,
};

void AskForAll() {
    for (uint32_t i = 0; i < std::size(FILES); i++) {
        s_textures[i] = Ask(FILES[i].name);
    }
}

/** The texels given for a cube map that cannot be read again: its six faces are read side by side. */
void CheckDefaultCube() {
    constexpr uint32_t SIDE = 1024;
    const MipBits* levels = GetDefaultTexture(GxTex_CubeMap, SIDE, SIDE);
    bool white = true;

    for (uint32_t level = 0; SIDE >> level; level++) {
        const uint32_t texels = 6 * (SIDE >> level) * (SIDE >> level);
        const C4Pixel* bits = levels[level].mip[0];
        white = white && std::all_of(bits, bits + texels, [](const C4Pixel& texel) { return (texel.b & texel.g & texel.r & texel.a) == 0xFF; });
    }

    Expect(white, "a cube map that is not read again has six white faces");
}

/**
 * A large file, and small ones that are put before it again and again, as those a client that streams needs at once.
 *
 * @return whether it is over
 */
bool Pass(uint32_t frames) {
    static HTEXTURE s_large;
    KeepStreaming();

    if (!s_large) {
        s_large = Ask("large-dxt5", 3);
    }

    const bool streaming = Blizzard::Streaming::s_streamingReady;
    Blizzard::Streaming::s_streamingReady = true;

    for (HTEXTURE texture : s_stream) {
        if (!TextureIsLoaded(texture)) {
            TextureIncreasePriority(texture);
        }
    }

    Blizzard::Streaming::s_streamingReady = streaming;
    const bool loaded = TextureIsLoaded(s_large);

    if (!loaded && frames < PASS_LIMIT) {
        return false;
    }

    Expect(loaded, "a large file comes though small ones are put before it");
    Close(s_large);
    return true;
}

/** Large files asked for and given up, after as many frames as the round has: 0 to 3. */
bool Drop(uint32_t frame) {
    static HTEXTURE s_dropped[8];
    static uint32_t s_round;
    static uint32_t s_asked;

    if (!s_dropped[0]) {
        for (uint32_t i = 0; i < std::size(s_dropped); i++) {
            s_dropped[i] = Ask(FILES[i / 4].name, i % 4);
        }

        s_asked = frame;
    }

    if (frame - s_asked >= s_round % 4) {
        for (HTEXTURE& texture : s_dropped) {
            Close(texture);
        }

        s_round++;
    }

    return s_round == DROPS;
}

} // namespace

bool TexturesCheck() {
    std::vector<std::string> names;
    StartupListFiles(".blp", names);
    /// By encoding, format and bits of alpha.
    std::map<std::array<uint32_t, 3>, uint32_t> counts;
    uint32_t read = 0;
    uint32_t missing = 0;
    uint32_t refused = 0;
    uint32_t oneLevel = 0;
    /// Files whose header has no such level, and those with a level that nothing is drawn from, for this reason or their end.
    uint32_t withAbsent = 0;
    uint32_t withoutTail = 0;

    for (const std::string& name : names) {
        if (!SFile::FileExistsEx(name.c_str(), 0)) {
            missing++;
            continue;
        }

        CBLPFile file;
        const bool opened = file.Open(name.c_str(), 0) != 0;
        const BLPHeader& header = file.m_header;
        read++;
        oneLevel += opened && file.m_numLevels == 1 && header.width >= 256;
        const uint32_t levels = header.width && header.height && file.HasMips() ? std::min<uint32_t>(CalcLevelCount(header.width, header.height), BLP_MIP_SLOTS) : 1;
        bool absent = false;

        for (uint32_t level = 0; level < levels; level++) {
            absent = absent || !header.mipSizes[level] || header.mipOffsets[level] < offsetof(BLPHeader, m_extended);
        }

        withAbsent += absent;
        withoutTail += opened && file.m_numLevels < levels;

        if (absent && withAbsent <= 5) {
            printf("no such level: %s, %ux%u, encoding %u, %u of %u levels\n", name.c_str(), header.width, header.height, header.colorEncoding, file.m_numLevels, levels);
        }

        if (!opened) {
            refused++;
            printf("refused: %s, %ux%u, encoding %u, format %u, alpha %u, mips %u, first level at %u of %u bytes\n", name.c_str(), header.width, header.height, header.colorEncoding,
                header.preferredFormat, header.alphaSize, header.hasMips, header.mipOffsets[0], header.mipSizes[0]);
        } else if (!counts[{ header.colorEncoding, header.preferredFormat, header.alphaSize }]++) {
            printf("first of encoding %u, format %u, alpha %u: %s\n", header.colorEncoding, header.preferredFormat, header.alphaSize, name.c_str());
        }
    }

    for (const auto& [key, count] : counts) {
        printf("encoding %u, format %u, alpha %u: %u\n", key[0], key[1], key[2], count);
    }

    printf("%u textures read, %u refused, %u listed but not there; %u of 256 texels or more have one level\n", read, refused, missing, oneLevel);
    printf("%u have a level their header says is not there; %u are drawn without their last levels, for this or for the end of the file\n", withAbsent, withoutTail);
    return !refused;
}

TEXTURES_STATE TexturesPaint() {
    static STEP s_step = STEP_ASK;
    static uint32_t s_frame;
    static uint32_t s_start;
    s_frame++;

    if (s_frame - s_start > FRAME_LIMIT) {
        for (uint32_t i = 0; i < std::size(FILES); i++) {
            if (!TextureIsLoaded(s_textures[i])) {
                Expect(false, std::string(FILES[i].name) + " is loaded");
            }
        }

        return TEXTURES_WRONG;
    }

    switch (s_step) {
        case STEP_ASK:
            if (!WriteFiles()) {
                printf("could not write the files\n");
                return TEXTURES_WRONG;
            }

            CheckDefaultCube();
            KeepStreaming();
            AskForAll();
            s_step = STEP_LOAD;
            s_start = s_frame;
            break;

        case STEP_LOAD:
        case STEP_LOAD_AGAIN:
            KeepStreaming();

            if (AllLoaded()) {
                printf("loaded in %u frames\n", s_frame - s_start);
                Look(s_step == STEP_LOAD ? "read" : "read after files given up");
                s_step = s_step == STEP_LOAD ? STEP_BASE_MIP : STEP_LEAVE;
                s_start = s_frame;
            }

            break;

        case STEP_BASE_MIP:
            // Every texture asks for its texels again, now from its file by its name.
            g_theGxDevicePtr->DeviceSetBaseMipLevel(1);
            Look("base mip 1");
            s_step = STEP_NO_BASE_MIP;
            break;

        case STEP_NO_BASE_MIP:
            g_theGxDevicePtr->DeviceSetBaseMipLevel(0);
            Look("base mip 0");
            s_step = STEP_DROP;
            break;

        case STEP_DROP:
            if (Drop(s_frame)) {
                s_step = STEP_PASS;
                s_start = s_frame;
            }

            break;

        case STEP_PASS:
            if (Pass(s_frame - s_start)) {
                s_step = STEP_ASK_AGAIN;
            }

            break;

        case STEP_ASK_AGAIN:
            for (HTEXTURE& texture : s_textures) {
                Close(texture);
            }

            AskForAll();
            s_step = STEP_LOAD_AGAIN;
            s_start = s_frame;
            break;

        case STEP_LEAVE:
            for (HTEXTURE& texture : s_textures) {
                Close(texture);
            }

            AskForAll();
            return s_right ? TEXTURES_RIGHT : TEXTURES_WRONG;
    }

    return TEXTURES_RUNNING;
}
