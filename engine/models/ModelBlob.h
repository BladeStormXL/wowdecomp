#ifndef ENGINE_SOURCE_SERVICES_MODELBLOB_H
#define ENGINE_SOURCE_SERVICES_MODELBLOB_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"

class CModelBlob;

struct HASHKEY_MODELBLOBFILE {
    const char* m_filename;

    HASHKEY_MODELBLOBFILE();
    bool operator==(const HASHKEY_MODELBLOBFILE& key) const;
};

class CModelBlob {
    private:
    struct SEntry {
        uint32_t m_filenameOffset;
        CAaBox m_boundingBox;
    };

    public:
    class CHashEntry : public TSHashObject<CHashEntry, HASHKEY_MODELBLOBFILE> {
        public:
        CModelBlob* m_blob;
        SEntry* m_entry;

        CHashEntry();
        ~CHashEntry();
    };

    CModelBlob(const char* fileName);
    ~CModelBlob();
    int32_t Query(const char* modelName, C3Vector& min, C3Vector& max);

    bool IsLoaded() const { return this->m_fileData != nullptr; } // (inferred)

    private:
    char m_filename[256];
    uint32_t m_version;
    uint8_t* m_fileData;
    SEntry* m_entries;
    uint32_t m_entryCount;
    const char* m_stringTable;

    void HashBlobEntry(SEntry* entry);
    void Load(const char* fileName);
};

void ModelBlobDestroy();
int32_t ModelBlobLoad(const char* fileName);
int32_t ModelBlobQuery(const char* modelName, C3Vector& min, C3Vector& max);

#endif
