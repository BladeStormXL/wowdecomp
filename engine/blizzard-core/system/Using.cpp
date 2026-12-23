#include <cstdint>
#include "engine/blizzard-core/text/String.h"
#include "engine/blizzard-core/system/Using.h"

char System_Using::s_UsingNames[STRINGPOOL_SIZE];

System_Using::Depends System_Using::s_Depends[DEPENDS_MAX];

System_Using::UsingRec System_Using::use[USING_MAX];

System_Using::UsingHashTable System_Using::s_Using;

char* System_Using::s_UsingNamesTail;

int16_t System_Using::s_NextUsingID;

int32_t System_Using::s_NextDependsID;

static System_Using::UsingGlobalUse s_usingGlobalUse;

uint32_t System_Using::UsingHashTable::Hash(const char* name) {
    uint32_t hash = 0x1000193;

    for (; *name; name++) {
        hash = (hash ^ static_cast<uint8_t>(*name)) * 0x1000193;
    }

    return hash ? hash : 1;
}

bool System_Using::UsingHashTable::Find(const char* name, uint32_t& slot) {
    uint32_t hash = Hash(name);
    slot = hash & (HASH_SIZE - 1);

    while (this->m_entries[slot].m_hash) {
        if (this->m_entries[slot].m_hash == hash) {
            return true;
        }

        slot = (slot + 1) & (HASH_SIZE - 1);
    }

    return false;
}

void System_Using::UsingHashTable::Insert(const char* name, uint16_t value) {
    uint32_t slot;

    if (!this->Find(name, slot)) {
        this->m_used++;
        this->m_entries[slot].m_hash = Hash(name);
        this->m_entries[slot].m_value = value;
    }
}

void System_Using::ShutdownUnused() {
    bool done;

    do {
        done = true;

        for (uint32_t i = 0; i < HASH_SIZE; i++) {
            if (!s_Using.m_entries[i].m_hash) {
                continue;
            }

            UsingRec* rec = &use[s_Using.m_entries[i].m_value];

            if (rec->shutdownproc && rec->refCount <= 0) {
                rec->shutdownproc();
                rec->shutdownproc = nullptr;

                for (Depends* depends = rec->depends; depends; depends = depends->next) {
                    use[depends->id].refCount--;
                }

                rec->dependCount = 0;
                rec->depends = nullptr;
                done = false;
            }
        }
    } while (!done);
}

void System_Using::RegisterNull() {
}

System_Using::UsingRec* System_Using::Intern(const char* name) {
    uint32_t slot;

    if (s_Using.Find(name, slot)) {
        return &use[s_Using.m_entries[slot].m_value];
    }

    int16_t id = s_NextUsingID++;

    if (!s_UsingNamesTail) {
        s_UsingNamesTail = s_UsingNames;
    }

    UsingRec* rec = &use[id];
    rec->refCount = 0;
    rec->dependCount = 0;
    rec->depends = nullptr;
    rec->name = s_UsingNamesTail;
    rec->id = id;
    rec->shutdownproc = RegisterNull;
    s_UsingNamesTail += Blizzard::String::Copy(s_UsingNamesTail, name, static_cast<uint32_t>(s_UsingNames + STRINGPOOL_SIZE - s_UsingNamesTail)) + 1;
    s_Using.Insert(name, id);

    return rec;
}

void Blizzard::Using::StartUsing(const char* name) {
    System_Using::Intern(name)->refCount++;
}

void Blizzard::Using::StopUsing(const char* name) {
    System_Using::Intern(name)->refCount--;
    System_Using::ShutdownUnused();
}

void Blizzard::Using::DependsOn(const char* me, const char* dependsOn) {
    System_Using::UsingRec* rec = System_Using::Intern(me);
    System_Using::UsingRec* dep = System_Using::Intern(dependsOn);
    System_Using::Depends** link = &rec->depends;

    for (System_Using::Depends* depends = rec->depends; depends; depends = depends->next) {
        if (depends->id == dep->id) {
            return;
        }

        link = &depends->next;
    }

    rec->dependCount++;
    dep->refCount++;
    *link = &System_Using::s_Depends[System_Using::s_NextDependsID++];
    (*link)->id = dep->id;
    (*link)->next = nullptr;
}

Blizzard::Using::GlobalObject::GlobalObject() {
    this->m_name = "Blizzard::Using::GlobalUse";
    Blizzard::Using::StartUsing("Blizzard::Using::GlobalUse");
}

Blizzard::Using::GlobalObject::~GlobalObject() {
    Blizzard::Using::StopUsing(this->m_name);
}

Blizzard::Using::Use::Use(const char* name) {
    this->m_name = name;
    Blizzard::Using::StartUsing(name);
}

Blizzard::Using::Use::~Use() {
    Blizzard::Using::StopUsing(this->m_name);
}

System_Using::UsingGlobalUse::UsingGlobalUse() : Blizzard::Using::Use("Blizzard::Using::GlobalUse") {
    Blizzard::Using::DependsOn("Blizzard::Using::GlobalUse", "Blizzard::File");
    Blizzard::Using::DependsOn("Blizzard::Using::GlobalUse", "Blizzard::Memory");
}
