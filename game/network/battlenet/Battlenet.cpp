#include "game/network/battlenet/Battlenet.h"
#include <cstring>
#include "engine/storm/storm.h"

Battlenet::Allocator* Battlenet::g_allocator;

Battlenet::Allocator::~Allocator() = default;

uint32_t Battlenet::StringCopy(void* dest, const char* source, uint32_t size) {
    if (!size) {
        return 0;
    }

    size--;
    uint32_t length = static_cast<uint32_t>(strlen(source));

    if (size > length) {
        size = length;
    }

    memcpy(dest, source, size);
    static_cast<char*>(dest)[size] = '\0';
    return size;
}

Battlenet::Event::Header::Header() {
    this->m_source.m_exists = false;
    this->m_source.m_adapter = 0;
    this->m_source.m_event = static_cast<uint32_t>(-1);
    this->m_destination.m_type = Target::TYPE_EVENT_ID;
}

Battlenet::SystemClient::~SystemClient() = default;

void Battlenet::SystemServer::Log(const char* message) {
    this->LogLevel(message, 5);
}

Battlenet::SystemServer::~SystemServer() = default;

Battlenet::EventSubscriber::EventSubscriber() {
    this->m_eventId.m_value = 0;
}

Battlenet::EventSubscriber::~EventSubscriber() = default;

Battlenet::EventRouter::~EventRouter() = default;

Battlenet::Library::~Library() = default;

Battlenet::Library* Battlenet::Library::LoadApplicationBundle(const char* name, Allocator& allocator) {
    uint32_t length = SStrLen(name);

    if (length + 5 < length) {
        return nullptr;
    }

    char* path = static_cast<char*>(allocator.Alloc(length + 5));

    if (!path) {
        return nullptr;
    }

    memcpy(path, name, length);
    strcpy(&path[length], ".dll");

    Library* library = Battlenet::Library::Load(path, allocator);
    allocator.Free(path);
    return library;
}

void Battlenet::WindowsLibrary::Destroy() {
    Allocator* allocator = this->m_allocator;
    this->~WindowsLibrary();
    allocator->Free(this);
}

bool Battlenet::GetProc(Library* library, void*& proc, uint32_t ordinal) {
    proc = library->GetProc(ordinal);
    return proc != nullptr;
}
