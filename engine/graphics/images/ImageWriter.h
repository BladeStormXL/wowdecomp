#ifndef ENGINE_SOURCE_IMAGES_IMAGEWRITER_H
#define ENGINE_SOURCE_IMAGES_IMAGEWRITER_H

#include <cstddef>
#include <cstdint>

struct IWRect {
    int16_t x;
    int16_t width;
    int16_t y;
    int16_t height;
};

struct IWEmbedParams {
    const uint8_t* m_bits;
    uint32_t m_byteCount;
    uint8_t* m_pixels;
    uint32_t m_width;
    uint32_t m_height;
    uint32_t m_bytesPerPixel;
    IWRect* m_rects;
    uint32_t m_rectCount;
};

struct IWJpegParams {
    const void* m_pixels;
    const char* m_fileName;
    uint32_t m_width;
    uint32_t m_height;
    uint32_t m_bytesPerPixel;
    uint32_t m_quality;
    int32_t m_subsample;
    const char* m_comment;
    int32_t unused_0020;
};

class IWBitMatrix {
    public:
    static int32_t ResetScratch();
    static void FreeScratch();

    IWBitMatrix();
    ~IWBitMatrix();
    int32_t Initialize(uint32_t size, const char* name, const uint8_t* data);

    const char* m_name;
    uint32_t m_rows;
    uint32_t m_columns;
    const uint8_t* m_data;
    uint32_t m_byteSize;
    int32_t m_static;
};

class IWEncoder {
    public:
    IWEncoder();
    ~IWEncoder();
    virtual int32_t Initialize(uint32_t codeBits, uint32_t repeat) = 0;
    virtual void Reset();
    virtual uint32_t Encode(const uint8_t* data, uint32_t size) = 0;

    uint32_t m_codeBits;
    uint32_t m_sourceBitCount;
    uint32_t m_checkBitCount;
    uint32_t m_repeat;
    const uint8_t* m_data;
    uint32_t m_dataSize;
    uint8_t* m_encoded;
    uint32_t m_encodedCapacity;
    uint32_t m_encodedSize;
};

struct IWCheckNode;

struct IWBitNode {
    uint16_t m_index;
    uint8_t unused_0002;
    uint8_t m_checkCount;
    uint8_t unused_0004[16];
    IWCheckNode* m_checks[6];
};

struct IWCheckNode {
    int32_t m_bitCount;
    IWBitNode* m_bits[8];
};

class IWLdpcEncoder : public IWEncoder {
    public:
    IWLdpcEncoder();
    ~IWLdpcEncoder();
    int32_t Initialize(uint32_t codeBits, uint32_t repeat) override;
    void Reset() override;
    uint32_t Encode(const uint8_t* data, uint32_t size) override;
    uint32_t GetEncodedSize(uint32_t size);
    int32_t BuildGraph();

    uint32_t m_checkNodeCount;
    uint32_t m_columnWeight;
    uint32_t m_rowWeight;
    IWBitMatrix m_sourceBit;
    IWBitMatrix m_checkBit;
    IWBitMatrix m_invCheckBit;
    IWCheckNode* m_checkNodes;
    IWBitNode* m_bitNodes;
    uint8_t* m_codeword;
    uint8_t* m_sourceBits;
};

int32_t ImageWriterEmbedData(const void* pixels, uint32_t width, uint32_t height, uint32_t bytesPerPixel, const uint8_t* data, uint32_t dataSize);
int32_t ImageWriterInitialize(uint32_t dataSize, void* (*allocFunc)(size_t bytes), void (*freeFunc)(void* ptr), int32_t flags);
int32_t ImageWriterShutdown();
int32_t ImageWriterWriteJpeg(const char* fileName, const void* pixels, uint32_t width, uint32_t height, uint32_t bytesPerPixel, uint32_t quality);

#endif
