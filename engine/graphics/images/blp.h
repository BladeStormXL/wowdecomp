#ifndef ENGINE_SOURCE_BLPFILE_BLP_H
#define ENGINE_SOURCE_BLPFILE_BLP_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/graphics/images/Types.h"
#include "engine/services/Types.h"

class CBLPFile {

    public:
    /* 0000 */ MipBits* m_images;
    /* 0004 */ BLPHeader m_header;
    /* 0498 */ void* m_inMemoryImage;
    /* 049C */ BOOL m_inMemoryNeedsFree;
    /* 04A0 */ uint32_t m_numLevels;
    /* 04A4 */ uint32_t m_quality;
    /* 04A8 */ uint32_t m_colorMapping;
    /* 04AC */ MipMapAlgorithm m_mipMapAlgorithm;
    /* 04B0 */ uint8_t* m_lockDecompMem;

    /// A whole chain of 8192x8192 in 32 bits, or of 16384x16384 in blocks of 16 bytes, is 342 MB. A size above this one comes
    /// from a damaged archive, and no memory is taken on its word.
    static constexpr uint32_t MAX_FILE_BYTES = 352u << 20;

    /**
     * Whether a file of this size can be a picture: asked before it is read.
     */
    static bool IsFileSizeValid(uint32_t bytes);
    static int32_t ValidateHeader(const BLPHeader& header);

    CBLPFile();
    ~CBLPFile();

    void Close();
    uint32_t HasMips() const;
    uint32_t Height(uint32_t mipLevel) const;
    int32_t Lock(PIXEL_FORMAT format, uint32_t mipLevel, uint8_t*& data, uint32_t& stride);
    int32_t LockChain(PIXEL_FORMAT pixelFormat, MipBits*& images, uint32_t mipLevel);
    int32_t LockChain2(const char* fileName, PIXEL_FORMAT format, MipBits*& images, uint32_t mipLevel, int32_t inPlace);
    int32_t Open(const char* fileName, int32_t flags);
    uint32_t Pixels(uint32_t mipLevel) const;
    /**
     * Takes a file in memory, which has to stay there until its levels are read.
     *
     * @param bytes  the size of the file: one that ends before its levels do is refused
     */
    int32_t Source(void* data, uint32_t bytes);
    int32_t Unlock(uint32_t mipLevel);
    uint32_t Width(uint32_t mipLevel) const;

    protected:
    void DecompPalARGB1555DitherFloydSteinberg(uint8_t* out, const void* in, uint32_t width, uint32_t height);
    void DecompPalARGB2565DitherFloydSteinberg(uint8_t* out, const void* in, uint32_t width, uint32_t height);
    void DecompPalARGB4444DitherFloydSteinberg(uint8_t* out, const void* in, uint32_t width, uint32_t height);
    void DecompPalARGB565DitherFloydSteinberg(uint8_t* out, const void* in, uint32_t width, uint32_t height);
    void DecompPalARGB8888(uint8_t* out, const void* tempBuffer, uint32_t colorSize);
    int32_t DecompPalDither(PIXEL_FORMAT format, uint32_t mipLevel, uint8_t* out, const void* in);
    void DecompPalFastPath(uint8_t* data, const void* tempbuffer, uint32_t colorSize);
    int32_t GetFormatSize(PIXEL_FORMAT format, uint32_t mipLevel, uint32_t* size, uint32_t* stride) const;
    /**
     * Whether a file of this size holds a level whole, after its header. A header says that it has none by a size or an
     * offset of zero.
     */
    bool HasLevel(uint32_t mipLevel, uint32_t bytes) const;
    BOOL IsValidMip(uint32_t mipLevel) const;
    /**
     * What is read of the file for a level, whatever size its header gives.
     */
    uint64_t StoredBytes(uint32_t mipLevel) const;

    private:
    int32_t Lock2(const char* fileName, PIXEL_FORMAT format, uint32_t mipLevel, uint8_t* data, uint32_t& stride);

    protected:
    static uint8_t s_eightBitAlphaLookup[16];
    static uint8_t s_oneBitAlphaLookup[2];
};

#endif
