#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "engine/graphics/device/Types.h"
#include "engine/graphics/images/Types.h"
#include "engine/services/Types.h"
#include "game/data/tables/CharacterLooks.h"
#include "game/entities/appearance/TextureCache.h"

/**
 * A texture put together for one character from the pictures of the newer files: a skin, a face on it, a scar, the
 * armour of the 3.3.5 files above them.
 *
 * The pictures are read by the thread of the files, laid and packed on the thread of the characters, and given to the
 * card by the main thread, in Go. What the character showed before stays until then. The pixels are kept for that time
 * alone: when the card loses the texture, its owner is told, and asks again.
 *
 * All of it is of the main thread.
 */

/// The bytes of a file. Freed with the last one who has them, on any thread.
struct CharacterPictureBytes {
    void* data = nullptr;
    uint32_t size = 0;

    CharacterPictureBytes() = default;
    ~CharacterPictureBytes();
    CharacterPictureBytes(const CharacterPictureBytes&) = delete;
    CharacterPictureBytes& operator=(const CharacterPictureBytes&) = delete;
};

/// A picture file. The characters that wait for the same one share it.
class CharacterPicture {
    public:
    /** The picture of a path. It starts to be read here, unless another character has it. */
    static std::shared_ptr<CharacterPicture> Of(const std::string& path);

    /** The picture a texture of the 3.3.5 files holds, copied. Null when it was not read or cannot be. */
    static std::shared_ptr<CharacterPicture> Of(HTEXTURECACHE texture);

    explicit CharacterPicture(std::string path);
    ~CharacterPicture();
    CharacterPicture(const CharacterPicture&) = delete;
    CharacterPicture& operator=(const CharacterPicture&) = delete;

    /** Whether it is read, or cannot be. */
    bool IsReady(bool wait);

    const std::string& Path() const {
        return this->m_path;
    }

    /** Null until it is ready, and when the file cannot be read. */
    const std::shared_ptr<CharacterPictureBytes>& Bytes() const {
        return this->m_bytes;
    }

    private:
    static void Read(void* param);
    void Start();

    std::string m_path;
    CAsyncObject* m_reading = nullptr;
    std::shared_ptr<CharacterPictureBytes> m_beingRead;
    std::shared_ptr<CharacterPictureBytes> m_bytes;
};

/// One picture on a sheet, stretched to its rectangle.
struct CharacterSheetLayer {
    std::shared_ptr<CharacterPicture> picture;
    CharacterBlend blend = CharacterBlend::Copy;
    /// In pixels of the sheet, inside it.
    int32_t x = 0;
    int32_t y = 0;
    int32_t width = 0;
    int32_t height = 0;
};

class CharacterSheet {
    public:
    /** @param lost    called when the card loses the texture: the owner asks for it again */
    explicit CharacterSheet(std::function<void()> lost);
    ~CharacterSheet();
    CharacterSheet(const CharacterSheet&) = delete;
    CharacterSheet& operator=(const CharacterSheet&) = delete;

    /**
     * Asks for a sheet, in place of the one that is being made. Does nothing for the one that is shown or being made.
     *
     * @param width     of all the asks of a sheet, as height and format: powers of two
     * @param layers    the first one under the others
     */
    void Ask(uint32_t width, uint32_t height, EGxTexFormat format, std::vector<CharacterSheetLayer> layers);

    /**
     * Goes on with what was asked.
     *
     * @param wait       comes back only when nothing is left but to give it to the card
     * @param hasCard    whether the card can be given a texture
     * @return           true when the texture shows what was asked
     */
    bool Go(bool wait, bool hasCard);

    /** Null until the first sheet is shown. */
    HTEXTURE Texture() const {
        return this->m_texture;
    }

    private:
    struct Work;
    enum class State { Shown, Reading, Working, Lost };

    static void Compose(Work& work);
    static void Fill(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t face, uint32_t level, void* userArg, uint32_t& texelStrideInBytes, const void*& texels);
    std::string Key(uint32_t width, uint32_t height, const std::vector<CharacterSheetLayer>& layers) const;

    std::function<void()> m_lost;
    State m_state = State::Lost;
    uint32_t m_width = 0;
    uint32_t m_height = 0;
    EGxTexFormat m_format = GxTex_Dxt1;
    /// What the sheet was asked for, as a text.
    std::string m_key;
    std::vector<CharacterSheetLayer> m_layers;
    std::shared_ptr<Work> m_work;
    /// What the card is about to be given.
    std::shared_ptr<Work> m_made;
    HTEXTURE m_texture = nullptr;
};
