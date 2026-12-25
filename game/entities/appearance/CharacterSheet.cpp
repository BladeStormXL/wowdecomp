#include "game/entities/appearance/CharacterSheet.h"
#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <utility>
#include "engine/base/Handle.h"
#include "engine/base/Processor.h"
#include "engine/base/Profile.h"
#include "engine/base/Prop.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/images/MippedImg.h"
#include "engine/graphics/images/blp.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/services/AsyncFile.h"
#include "engine/storm/SThread.h"
#include "engine/storm/storm.h"
#include "game/entities/appearance/CharacterComponent.h"

// See CharacterSheet.h.

namespace {

/// The threads that put the sheets together. They start with the first one. As many as the processor has for what goes on
/// beside the frame, and four at most: a sheet takes about 11 MB while it is made.
struct Makers {
    std::mutex lock;
    std::condition_variable wake;
    std::deque<std::function<void()>> waiting;
    bool stop = false;
    std::vector<SThread> threads;
    HPROPCONTEXT propContext = nullptr;
};

Makers s_makers;

uint32_t STORMAPI MakerThread(void* param) {
    Makers& makers = *static_cast<Makers*>(param);
    PropSelectContext(makers.propContext);

    while (true) {
        std::function<void()> work;
        {
            std::unique_lock lock(makers.lock);
            makers.wake.wait(lock, [&makers] { return makers.stop || !makers.waiting.empty(); });

            if (makers.stop) {
                return 0;
            }

            work = std::move(makers.waiting.front());
            makers.waiting.pop_front();
        }

        work();
    }
}

/// Runs work on one of the threads, or here when there are none.
void RunOnMaker(std::function<void()> work) {
    if (CCharacterComponent::s_bComponentThread && s_makers.threads.empty()) {
        s_makers.stop = false;
        s_makers.propContext = PropGetSelectedContext();
        s_makers.threads = std::vector<SThread>(std::clamp(Processor::GetBackgroundThreadCount(), 1u, 4u));

        for (size_t i = 0; i < s_makers.threads.size(); i++) {
            if (!SThread::Create(&MakerThread, &s_makers, s_makers.threads[i], const_cast<char*>("Characters"), 0)) {
                s_makers.threads.resize(i);
                break;
            }
        }
    }

    if (s_makers.threads.empty()) {
        work();
        return;
    }

    {
        std::lock_guard lock(s_makers.lock);
        s_makers.waiting.push_back(std::move(work));
    }

    s_makers.wake.notify_one();
}

void FreeBytes(void* bytes) {
    SMemFree(bytes, __FILE__, __LINE__, 0);
}

/// The pictures that are being read or that a sheet waits for, by path.
std::unordered_map<std::string, std::weak_ptr<CharacterPicture>> s_pictures;

/// A read that was given up while the thread of the files had it.
void FreeGivenUp(CAsyncObject* object) {
    void* data = object->buffer;
    AsyncFileReadDestroyObject(object);
    SMemFree(data, __FILE__, __LINE__, 0);
}

struct FreePixels {
    void operator()(MipBits* bits) const {
        SMemFree(bits, __FILE__, __LINE__, 0);
    }
};

using Pixels = std::unique_ptr<MipBits, FreePixels>;

uint8_t Mix(uint32_t under, uint32_t over, uint32_t alpha) {
    return static_cast<uint8_t>((under * (255 - alpha) + over * alpha + 127) / 255);
}

uint8_t Product(uint32_t a, uint32_t b) {
    return static_cast<uint8_t>((a * b + 127) / 255);
}

uint8_t Overlaid(uint32_t under, uint32_t over) {
    return static_cast<uint8_t>(under < 128 ? 2 * under * over / 255 : 255 - 2 * (255 - under) * (255 - over) / 255);
}

uint8_t Screened(uint32_t under, uint32_t over) {
    return static_cast<uint8_t>(255 - (255 - under) * (255 - over) / 255);
}

/// Lays one row on another.
void Lay(CharacterBlend blend, C4Pixel* under, const C4Pixel* over, int32_t width) {
    // Each colour of the row by the same rule, by the alpha of the layer or by its product with the one under it.
    const auto each = [&](auto alphaOf, auto colorOf) {
        for (int32_t x = 0; x < width; x++) {
            const uint32_t alpha = alphaOf(under[x], over[x]);
            under[x].b = Mix(under[x].b, colorOf(under[x].b, over[x].b), alpha);
            under[x].g = Mix(under[x].g, colorOf(under[x].g, over[x].g), alpha);
            under[x].r = Mix(under[x].r, colorOf(under[x].r, over[x].r), alpha);
        }
    };
    const auto alphaOver = [](const C4Pixel&, const C4Pixel& o) -> uint32_t { return o.a; };
    const auto colorOver = [](uint8_t, uint8_t o) { return o; };

    switch (blend) {
        case CharacterBlend::Copy:
            memcpy(under, over, sizeof(C4Pixel) * static_cast<size_t>(width));
            break;

        case CharacterBlend::Alpha:
            each(alphaOver, colorOver);
            break;

        case CharacterBlend::Multiply:
            each([](const C4Pixel& u, const C4Pixel& o) -> uint32_t { return Product(u.a, o.a); }, Product);
            break;

        case CharacterBlend::Overlay:
            each(alphaOver, Overlaid);
            break;

        case CharacterBlend::Screen:
            each(alphaOver, Screened);
            break;

        case CharacterBlend::AlphaAdd:
            each(alphaOver, colorOver);

            for (int32_t x = 0; x < width; x++) {
                under[x].a = static_cast<uint8_t>(over[x].a + Product(under[x].a, 255 - over[x].a));
            }

            break;
    }
}

/// Where the pixels of a stretched side come from: two neighbours and how much of the second, out of 256.
struct Between {
    int32_t first;
    int32_t second;
    uint32_t part;
};

std::vector<Between> Stretch(int32_t from, int32_t to) {
    std::vector<Between> places(static_cast<size_t>(to));

    for (int32_t i = 0; i < to; i++) {
        // The middle of the pixel, in 1/256 of a pixel of the picture.
        const int64_t middle = std::clamp<int64_t>((static_cast<int64_t>(2 * i + 1) * from * 128) / to - 128, 0, static_cast<int64_t>(from - 1) * 256);
        places[i].first = static_cast<int32_t>(middle >> 8);
        places[i].second = std::min(places[i].first + 1, from - 1);
        places[i].part = static_cast<uint32_t>(middle & 0xFF);
    }

    return places;
}

/// Lays a picture on its rectangle of the sheet.
void LayPicture(const CharacterPictureBytes& bytes, const CharacterSheetLayer& layer, C4Pixel* sheet, uint32_t sheetWidth) {
    CBLPFile file;

    if (!file.Source(bytes.data.get(), bytes.size)) {
        return;
    }

    // The smallest level that is not smaller than the rectangle.
    uint32_t level = 0;

    while (level + 1 < file.m_numLevels && file.Width(level + 1) >= static_cast<uint32_t>(layer.width) && file.Height(level + 1) >= static_cast<uint32_t>(layer.height)) {
        level++;
    }

    const int32_t width = static_cast<int32_t>(file.Width(level)), height = static_cast<int32_t>(file.Height(level));
    uint8_t* data = nullptr;
    uint32_t stride = static_cast<uint32_t>(width) * sizeof(C4Pixel);

    if (!file.Lock(PIXEL_ARGB8888, level, data, stride) || !data) {
        return;
    }

    // A row of the picture, as pixels.
    const auto read = [&](int32_t y, std::vector<C4Pixel>& row) { memcpy(row.data(), data + static_cast<size_t>(stride) * y, sizeof(C4Pixel) * row.size()); };
    std::vector<C4Pixel> above(static_cast<size_t>(width));

    if (width == layer.width && height == layer.height) {
        for (int32_t y = 0; y < height; y++) {
            read(y, above);
            Lay(layer.blend, sheet + static_cast<size_t>(layer.y + y) * sheetWidth + layer.x, above.data(), width);
        }
    } else {
        const std::vector<Between> columns = Stretch(width, layer.width), rows = Stretch(height, layer.height);
        std::vector<C4Pixel> below(static_cast<size_t>(width)), row(static_cast<size_t>(layer.width));

        for (int32_t y = 0; y < layer.height; y++) {
            // A stretched picture has the same two rows for several of the sheet.
            if (!y || rows[y].first != rows[y - 1].first) {
                read(rows[y].first, above);
                read(rows[y].second, below);
            }

            const uint32_t down = rows[y].part;

            for (int32_t x = 0; x < layer.width; x++) {
                const Between& at = columns[x];
                const auto mix = [&](uint8_t C4Pixel::* part) {
                    const uint32_t top = above[at.first].*part * (256 - at.part) + above[at.second].*part * at.part;
                    const uint32_t bottom = below[at.first].*part * (256 - at.part) + below[at.second].*part * at.part;
                    return static_cast<uint8_t>((top * (256 - down) + bottom * down + 32768) >> 16);
                };
                row[x] = { mix(&C4Pixel::b), mix(&C4Pixel::g), mix(&C4Pixel::r), mix(&C4Pixel::a) };
            }

            Lay(layer.blend, sheet + static_cast<size_t>(layer.y + y) * sheetWidth + layer.x, row.data(), layer.width);
        }
    }

    file.Unlock(level);
}

/// Makes a level from the one before: each pixel is the mean of the four it covers.
void Halve(const C4Pixel* from, uint32_t fromWidth, uint32_t fromHeight, C4Pixel* to) {
    const uint32_t width = std::max(fromWidth >> 1, 1u), height = std::max(fromHeight >> 1, 1u);
    const uint32_t right = fromWidth > 1 ? 1 : 0;
    const size_t down = fromHeight > 1 ? fromWidth : 0;

    for (uint32_t y = 0; y < height; y++) {
        const C4Pixel* row = from + static_cast<size_t>(y) * 2 * fromWidth;

        for (uint32_t x = 0; x < width; x++, row += 2, to++) {
            const C4Pixel &a = row[0], &b = row[right], &c = row[down], &d = row[down + right];
            to->b = static_cast<uint8_t>((a.b + b.b + c.b + d.b + 2) >> 2);
            to->g = static_cast<uint8_t>((a.g + b.g + c.g + d.g + 2) >> 2);
            to->r = static_cast<uint8_t>((a.r + b.r + c.r + d.r + 2) >> 2);
            to->a = static_cast<uint8_t>((a.a + b.a + c.a + d.a + 2) >> 2);
        }
    }
}

/// Packs a level in DXT1 blocks. A block that goes over the edge repeats the last pixels. Stops when it is given up.
void Pack(const C4Pixel* pixels, uint32_t width, uint32_t height, C4Pixel* out, const std::atomic<bool>& givenUp) {
    for (uint32_t y = 0; y < height && !givenUp.load(std::memory_order_relaxed); y += 4) {
        // A block is two words, as many bytes as two pixels.
        for (uint32_t x = 0; x < width; x += 4, out += 2) {
            alignas(16) uint8_t block[16 * sizeof(C4Pixel)];
            uint32_t packed[2];
            static_assert(sizeof(packed) == 2 * sizeof(C4Pixel));

            for (uint32_t i = 0; i < 16; i++) {
                memcpy(block + i * sizeof(C4Pixel), &pixels[static_cast<size_t>(std::min(y + (i >> 2), height - 1)) * width + std::min(x + (i & 3), width - 1)], sizeof(C4Pixel));
            }

            CompressBlockSSE(block, sizeof(C4Pixel) * 4, packed);
            memcpy(out, packed, sizeof(packed));
        }
    }
}

} // namespace

struct CharacterSheet::Work {
    struct Layer {
        CharacterPictureBytes bytes;
        CharacterSheetLayer place;
    };

    uint32_t width = 0;
    uint32_t height = 0;
    bool blocks = false;
    std::vector<Layer> layers;
    /// The levels, the largest first.
    Pixels pixels;
    std::atomic<bool> done = false;
    /// Whether a thread has it: the main thread makes the one it waits for itself when none does.
    std::atomic<bool> taken = false;
    /// Whether its sheet no longer wants it: it is left where it is.
    std::atomic<bool> givenUp = false;
};

std::shared_ptr<CharacterPicture> CharacterPicture::Of(const std::string& path) {
    std::weak_ptr<CharacterPicture>& known = s_pictures[path];
    std::shared_ptr<CharacterPicture> picture = known.lock();

    if (!picture) {
        picture = std::make_shared<CharacterPicture>(path);
        known = picture;
        picture->Start();
    }

    return picture;
}

std::shared_ptr<CharacterPicture> CharacterPicture::Of(HTEXTURECACHE texture) {
    uint32_t size = 0;
    std::shared_ptr<void> data = TextureCacheShareFile(texture, size);

    if (!data) {
        return nullptr;
    }

    // Another path than the file, which is of the pictures that are read here.
    std::shared_ptr<CharacterPicture> picture = std::make_shared<CharacterPicture>(std::string("*") + TextureCacheGetFileName(texture));
    picture->m_bytes = { std::move(data), size };
    return picture;
}

CharacterPicture::CharacterPicture(std::string path) : m_path(std::move(path)) {}

CharacterPicture::~CharacterPicture() {
    if (this->m_reading) {
        void* bytes = this->m_reading->buffer;

        // When the thread of the files writes in it, FreeGivenUp frees it.
        if (AsyncFile::Cancel(this->m_reading, &FreeGivenUp)) {
            FreeBytes(bytes);
        }
    }

    const auto known = s_pictures.find(this->m_path);

    if (known != s_pictures.end() && known->second.expired()) {
        s_pictures.erase(known);
    }
}

void CharacterPicture::Start() {
    SFileImpl* file = nullptr;

    if (!SFile::OpenEx(nullptr, this->m_path.c_str(), 0, &file) || !file) {
        return;
    }

    const uint32_t size = SFileGetFileSize(file, nullptr);

    if (!CBLPFile::IsFileSizeValid(size)) {
        SFileCloseFile(file);
        return;
    }

    this->m_reading = AsyncFileReadAllocObject();
    this->m_reading->userArg = this;
    this->m_reading->userPostloadCallback = &CharacterPicture::Read;
    this->m_reading->file = file;
    this->m_reading->buffer = SMemAlloc(size, __FILE__, __LINE__, 0);
    this->m_reading->size = size;
    // As the pictures of the 3.3.5 characters.
    this->m_reading->priority = 130;
    AsyncFileReadObject(this->m_reading, 0);
}

void CharacterPicture::Read(void* param) {
    CharacterPicture* picture = static_cast<CharacterPicture*>(param);
    CharacterPictureBytes bytes = { std::shared_ptr<void>(picture->m_reading->buffer, &FreeBytes), static_cast<uint32_t>(picture->m_reading->size) };
    const bool failed = picture->m_reading->readFailed;
    AsyncFileReadDestroyObject(picture->m_reading);
    picture->m_reading = nullptr;

    if (!failed) {
        picture->m_bytes = std::move(bytes);
    }
}

bool CharacterPicture::IsReady(bool wait) {
    if (this->m_reading && wait) {
        AsyncFileReadWait(this->m_reading);
    }

    return !this->m_reading;
}

CharacterSheet::CharacterSheet(std::function<void()> lost) : m_lost(std::move(lost)) {}

CharacterSheet::~CharacterSheet() {
    this->GiveUpWork();

    if (this->m_texture) {
        // The model may hold the texture for longer than this.
        GxTexSetCannotUpdate(TextureGetGxTex(this->m_texture, 1, nullptr));
        TextureClose(this->m_texture);
    }
}

void CharacterSheet::GiveUpWork() {
    if (this->m_work) {
        this->m_work->givenUp.store(true, std::memory_order_relaxed);
        this->m_work.reset();
    }
}

void CharacterSheet::StopThreads() {
    {
        std::lock_guard lock(s_makers.lock);
        s_makers.stop = true;
        s_makers.waiting.clear();
    }

    s_makers.wake.notify_all();

    for (SThread& thread : s_makers.threads) {
        thread.Wait(0xFFFFFFFF);
        thread.Close();
    }

    s_makers.threads.clear();
}

std::string CharacterSheet::Key(uint32_t width, uint32_t height, const std::vector<CharacterSheetLayer>& layers) const {
    std::string key = std::to_string(width) + 'x' + std::to_string(height);

    for (const CharacterSheetLayer& layer : layers) {
        key += '|' + layer.picture->Path();

        for (const int32_t number : { static_cast<int32_t>(layer.blend), layer.x, layer.y, layer.width, layer.height }) {
            key += ',' + std::to_string(number);
        }
    }

    return key;
}

void CharacterSheet::Ask(uint32_t width, uint32_t height, EGxTexFormat format, std::vector<CharacterSheetLayer> layers) {
    std::string key = this->Key(width, height, layers);

    if (this->m_state != State::Lost && key == this->m_key) {
        return;
    }

    this->m_key = std::move(key);
    this->m_width = width;
    this->m_height = height;
    this->m_format = format;
    this->m_layers = std::move(layers);
    this->GiveUpWork();
    this->m_state = State::Reading;
}

bool CharacterSheet::Prepare(bool wait) {
    if (this->m_state == State::Reading) {
        bool ready = true;

        // All of them are asked, for the wait of each one to start now.
        for (const CharacterSheetLayer& layer : this->m_layers) {
            ready &= layer.picture->IsReady(wait);
        }

        if (!ready) {
            return false;
        }

        this->m_work = std::make_shared<Work>();
        this->m_work->width = this->m_width;
        this->m_work->height = this->m_height;
        this->m_work->blocks = this->m_format == GxTex_Dxt1;

        for (const CharacterSheetLayer& layer : this->m_layers) {
            if (layer.picture->Bytes()) {
                CharacterSheetLayer place = layer;
                place.picture.reset();
                this->m_work->layers.push_back({ layer.picture->Bytes(), std::move(place) });
            }
        }

        this->m_layers.clear();
        this->m_state = State::Working;

        if (!wait) {
            RunOnMaker([work = this->m_work] {
                if (!work->taken.exchange(true)) {
                    Compose(*work);
                }
            });
        }
    }

    if (this->m_state == State::Working) {
        if (wait && !this->m_work->taken.exchange(true)) {
            Compose(*this->m_work);
        }

        if (!this->m_work->done.load(std::memory_order_acquire)) {
            if (!wait) {
                return false;
            }

            this->m_work->done.wait(false, std::memory_order_acquire);
        }

        this->m_state = State::Made;
    }

    return this->m_state == State::Made || this->m_state == State::Shown;
}

size_t CharacterSheet::BytesToGive() const {
    if (this->m_state != State::Made) {
        return 0;
    }

    // All the levels together are a third more than the first.
    const size_t pixels = static_cast<size_t>(this->m_width) * this->m_height;
    return (this->m_format == GxTex_Dxt1 ? pixels / 2 : pixels * sizeof(C4Pixel)) * 4 / 3;
}

void CharacterSheet::Give() {
    if (this->m_state != State::Made) {
        return;
    }

    this->m_given = std::move(this->m_work);
    this->m_state = State::Shown;

    if (!this->m_texture) {
        const CGxTexFlags flags(GxTex_LinearMipLinear, 0, 0, 0, 0, 0, 1);
        this->m_texture = TextureCreate(this->m_width, this->m_height, this->m_format, this->m_format == GxTex_Dxt1 ? GxTex_Dxt1 : GxTex_Argb8888, flags, this, &CharacterSheet::Fill, "CharacterSheet", 1);
    }

    GxTexUpdate(TextureGetGxTex(this->m_texture, 1, nullptr), 0, 0, static_cast<int32_t>(this->m_width), static_cast<int32_t>(this->m_height), 1);
}

void CharacterSheet::Compose(Work& work) {
    PROFILE_ZONE_N("Character sheet");
    const auto isGivenUp = [&work] { return work.givenUp.load(std::memory_order_relaxed); };

    if (isGivenUp()) {
        return;
    }

    Pixels pixels(MippedImgAllocA(PIXEL_ARGB8888, work.width, work.height, __FILE__, __LINE__));
    C4Pixel* sheet = pixels.get()[0].mip[0];
    std::fill_n(sheet, static_cast<size_t>(work.width) * work.height, C4Pixel{ 0, 0, 0, 255 });

    for (const Work::Layer& layer : work.layers) {
        if (isGivenUp()) {
            return;
        }

        LayPicture(layer.bytes, layer.place, sheet, work.width);
    }

    work.layers.clear();
    const uint32_t levels = CalcLevelCount(work.width, work.height);
    const auto side = [](uint32_t length, uint32_t level) { return std::max(length >> level, 1u); };

    for (uint32_t level = 1; level < levels; level++) {
        Halve(pixels.get()[level - 1].mip[0], side(work.width, level - 1), side(work.height, level - 1), pixels.get()[level].mip[0]);
    }

    if (work.blocks) {
        Pixels packed(MippedImgAllocA(PIXEL_DXT1, work.width, work.height, __FILE__, __LINE__));

        for (uint32_t level = 0; level < levels; level++) {
            Pack(pixels.get()[level].mip[0], side(work.width, level), side(work.height, level), packed.get()[level].mip[0], work.givenUp);
        }

        pixels = std::move(packed);
    }

    work.pixels = std::move(pixels);
    work.done.store(true, std::memory_order_release);
    work.done.notify_all();
}

void CharacterSheet::Fill(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t face, uint32_t level, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
    CharacterSheet* sheet = static_cast<CharacterSheet*>(userArg);

    switch (command) {
        case GxTex_Latch:
            texelStrideInBytes = sheet->m_format == GxTex_Dxt1 ? TextureGetBytesPerBlock(PIXEL_DXT1) * std::max(width >> 2, 1u) : static_cast<uint32_t>(sizeof(C4Pixel)) * width;
            // Without pixels the card keeps what it has.
            texels = sheet->m_given && level < CalcLevelCount(sheet->m_width, sheet->m_height) ? sheet->m_given->pixels.get()[level].mip[0] : nullptr;
            break;

        case GxTex_Unlock:
            sheet->m_given.reset();
            break;

        case GxTex_Recreate:
            sheet->m_given.reset();

            if (sheet->m_state == State::Shown) {
                sheet->m_state = State::Lost;
                sheet->m_lost();
            }

            break;

        default:
            break;
    }
}
