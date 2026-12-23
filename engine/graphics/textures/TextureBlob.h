#ifndef ENGINE_SOURCE_SERVICES_TEXTUREBLOB_H
#define ENGINE_SOURCE_SERVICES_TEXTUREBLOB_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/Types.h"
#include "engine/storm/stpl.h"

class CTexture;
class CTextureBlob;

struct SBlobTexture {
    // m_format low nibble; named from the PIXEL_DXT* format CreateTexture picks for each.
    enum ENCODING : uint8_t {
        ENCODING_DXT1 = 0,
        ENCODING_DXT3 = 1,
        ENCODING_DXT5 = 2,
        ENCODING_MASK = 0xF,
    };

    // m_numLevels high bit (so the field reads negative): HashTexture found the name already
    // hashed by another blob; RemoveTextures skips the hash delete and clears it (inferred).
    static constexpr uint8_t LEVELS_DUPLICATE_NAME = 0x80;

    uint32_t m_nameOffset;
    uint32_t m_dataOffset;
    uint8_t m_width;
    uint8_t m_height;
    int8_t m_numLevels;
    uint8_t m_format;
};

struct HASHKEY_TEXTUREBLOBFILE {
    const char* m_filename;

    HASHKEY_TEXTUREBLOBFILE();
    bool operator==(const HASHKEY_TEXTUREBLOBFILE& key) const;
};

class CTextureBlobTexture : public TSHashObject<CTextureBlobTexture, HASHKEY_TEXTUREBLOBFILE> {
    public:
    CTextureBlobTexture();
    ~CTextureBlobTexture();
    const uint8_t* GetLevel(uint32_t mipLevel) const;

    private:
    friend class CTextureBlob;

    CTextureBlob* m_blob;
    SBlobTexture* m_blobTexture;
};

class CTextureBlob {
    public:
    static int32_t CreateTexture(CTexture* texture, CTextureBlobTexture* blobTexture);
    static CTextureBlobTexture* GetTexture(const char* fileName);
    static int32_t Load(const char* fileName);
    static int32_t Unload(const char* fileName);
    static void UnloadAll();

    private:
    friend class CTextureBlobTexture;
    static void RebuildHashTable();
    static CTextureBlob* FindBlob(const char* fileName);

    char m_filename[260];
    uint8_t* m_fileData;
    SBlobTexture* m_textures;
    uint32_t m_textureCount;
    const char* m_names;
    uint8_t* m_levelData;
    public:
    TSLink<CTextureBlob> m_link;

    CTextureBlob();
    ~CTextureBlob();
    private:
    void Create();
    void HashTexture(SBlobTexture* texture);
    void HashTextures();
    void RemoveTextures();
};

#endif
