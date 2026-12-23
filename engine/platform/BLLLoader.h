#ifndef ENGINE_SOURCE_OS_BLLLOADER_H
#define ENGINE_SOURCE_OS_BLLLOADER_H

#include <cstddef>
#include <cstdint>

class BLLLoader {
    public:
    uint8_t* m_image;
    uint32_t m_imageSize;
    int32_t m_loadedDlls;

    ~BLLLoader();
    void* GetExport(int32_t ordinal);
    bool Load(const void* data, uint32_t size);
    void Unload();
};

#endif
