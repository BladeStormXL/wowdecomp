#ifndef ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_USING_USING_H
#define ENGINE_SOURCE_BLIZZARDCORE_SOURCE_SYSTEM_USING_USING_H

#include <cstdint>

#define USING_MAX 32
#define DEPENDS_MAX 128
#define STRINGPOOL_SIZE 1024
#define HASH_SIZE 64

namespace System_Using {

struct Depends {
    int16_t id;
    uint8_t unused_0002[2];
    Depends* next;
};

struct UsingRec {
    char* name;
    int16_t id;
    int16_t refCount;
    void (*shutdownproc)();
    int16_t dependCount;
    uint8_t unused_000E[2];
    Depends* depends;
};

class UsingHashTable {
    public:
    struct Entry {
        uint32_t m_hash;
        uint16_t m_value;
        uint8_t unused_0006[2];
    };

    static uint32_t Hash(const char* name);

    Entry m_entries[HASH_SIZE];
    uint32_t m_used;

    bool Find(const char* name, uint32_t& slot);
    void Insert(const char* name, uint16_t value);
};

extern char s_UsingNames[STRINGPOOL_SIZE];
extern Depends s_Depends[DEPENDS_MAX];
extern UsingRec use[USING_MAX];
extern UsingHashTable s_Using;
extern char* s_UsingNamesTail;
extern int16_t s_NextUsingID;
extern int32_t s_NextDependsID;

UsingRec* Intern(const char* name);
void RegisterNull();
void ShutdownUnused();

}

namespace Blizzard {
namespace Using {

// 12213 RTTI name; "Blizzard::Using::GlobalUse" is only the Using name it registers.
class GlobalObject {
    public:
    const char* m_name;

    GlobalObject();
    ~GlobalObject();
};

class Use {
    public:
    const char* m_name;

    Use(const char* name);
    ~Use();
};

void DependsOn(const char* me, const char* dependsOn);
void StartUsing(const char* name);
void StopUsing(const char* name);

}
}

namespace System_Using {

class UsingGlobalUse : public Blizzard::Using::Use {
    public:
    UsingGlobalUse();
};

}

#endif
