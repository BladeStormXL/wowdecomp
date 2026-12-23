#include "game/network/battlenet/tumor/CreepTendril.h"
#include <cstring>
#include <malloc.h>
#include <new>
#include "engine/storm/storm.h"
#include "game/network/battlenet/tumor/Tendril.h"
#include "game/network/battlenet/tumor/TumorManager.h"

uint32_t Battlenet::CreepTendril::s_instances;

Battlenet::CreepTendril::CreepInitializeFunc Battlenet::CreepTendril::s_creepInitialize;

Battlenet::CreepTendril::CreepTeardownFunc Battlenet::CreepTendril::s_creepTeardown;

Battlenet::CreepTendril::CreepCreateFunc Battlenet::CreepTendril::s_creepCreate;

Battlenet::CreepTendril::CreepDestroyFunc Battlenet::CreepTendril::s_creepDestroy;

Battlenet::Library* Battlenet::CreepTendril::s_creepModule;

Creep::Interface::Remote::~Remote() = default;

void Creep::Interface::Remote::Log(const char* message) {
    this->LogLevel(message, 5);
}

bool Battlenet::CreepTendril::Initialize() {
    STORM_ASSERT(s_instances == 0);
    STORM_ASSERT(!s_creepModule);

    if (Battlenet::CreepTendril::s_creepModule) {
        return true;
    }

    Battlenet::CreepTendril::s_creepModule = Battlenet::Library::LoadApplicationBundle("Battle.net-prearxan", *Battlenet::g_allocator);

    if (!Battlenet::CreepTendril::s_creepModule) {
        Battlenet::CreepTendril::s_creepModule = Battlenet::Library::LoadApplicationBundle("Battle.net", *Battlenet::g_allocator);

        if (!Battlenet::CreepTendril::s_creepModule) {
            return false;
        }
    }

    Battlenet::CreepTendril::s_creepInitialize = reinterpret_cast<CreepInitializeFunc>(Battlenet::CreepTendril::s_creepModule->GetProc(1u));

    if (Battlenet::CreepTendril::s_creepInitialize) {
        Battlenet::CreepTendril::s_creepTeardown = reinterpret_cast<CreepTeardownFunc>(Battlenet::CreepTendril::s_creepModule->GetProc(2u));

        if (Battlenet::CreepTendril::s_creepTeardown) {
            Battlenet::CreepTendril::s_creepCreate = reinterpret_cast<CreepCreateFunc>(Battlenet::CreepTendril::s_creepModule->GetProc(3u));

            if (Battlenet::CreepTendril::s_creepCreate) {
                if (Battlenet::GetProc(Battlenet::CreepTendril::s_creepModule, reinterpret_cast<void*&>(Battlenet::CreepTendril::s_creepDestroy), 4) && Battlenet::CreepTendril::s_creepInitialize()) {
                    return true;
                }
            }
        }
    }

    Battlenet::CreepTendril::s_creepModule->Destroy();
    Battlenet::CreepTendril::s_creepModule = nullptr;
    return false;
}

Battlenet::CreepTendril::Instance::Instance(const Authentication::Settings& settings, TumorManager& manager) : Tendril(Battlenet::Event::CREEP, manager) {
    this->m_creep = nullptr;
    memcpy(&this->m_settings, &settings, sizeof(this->m_settings));
    STORM_ASSERT(s_creepModule);
    Battlenet::CreepTendril::s_instances++;

    BSN::Hard::SizeEncoder sizeEncoder;
    ProtocolHard::TypeInfoOf<Authentication::Settings>::Encode(this->m_settings, sizeEncoder);

    uint32_t size = (sizeEncoder.m_size + 7) >> 3;
    BSN::Hard::Encoder encoder;
    encoder.SetData(_alloca(size), size);
    ProtocolHard::TypeInfoOf<Authentication::Settings>::Encode(this->m_settings, encoder);

    this->m_creep = Battlenet::CreepTendril::s_creepCreate(this, encoder.m_data, (encoder.m_position + 7) >> 3);
    STORM_ASSERT(this->m_creep);

    this->m_eventHandlers[Event::EVENT_TYPE_UPDATE] = &Instance::ProcessEventData<Event::EVENT_TYPE_UPDATE>;
    this->m_eventHandlers[Event::EVENT_TYPE_UNKNOWN_2] = &Instance::ProcessEventData<Event::EVENT_TYPE_UNKNOWN_2>;
    this->m_eventHandlers[Event::EVENT_TYPE_UNKNOWN_3] = &Instance::ProcessEventData<Event::EVENT_TYPE_UNKNOWN_3>;
    this->m_eventHandlers[Event::EVENT_TYPE_UNKNOWN_10] = &Instance::ProcessEventData<Event::EVENT_TYPE_UNKNOWN_10>;
    this->m_eventHandlers[Event::EVENT_TYPE_UNKNOWN_11] = &Instance::ProcessEventData<Event::EVENT_TYPE_UNKNOWN_11>;
    this->m_eventHandlers[Event::EVENT_TYPE_LARVA] = &Instance::ProcessEventData<Event::EVENT_TYPE_LARVA>;
    this->m_eventHandlers[Event::EVENT_TYPE_CREEP] = &Instance::ProcessEventData<Event::EVENT_TYPE_CREEP>;
    this->m_eventHandlers[Event::EVENT_TYPE_UNKNOWN_9] = &Instance::ProcessEventData<Event::EVENT_TYPE_UNKNOWN_9>;
    this->m_eventHandlers[Event::EVENT_TYPE_UNKNOWN_8] = &Instance::ProcessEventData<Event::EVENT_TYPE_UNKNOWN_8>;
    this->m_eventHandlers[Event::EVENT_TYPE_UNKNOWN_14] = &Instance::ProcessEventData<Event::EVENT_TYPE_UNKNOWN_14>;
    this->m_eventHandlers[Event::EVENT_TYPE_UNKNOWN_15] = &Instance::ProcessEventData<Event::EVENT_TYPE_UNKNOWN_15>;
}

Battlenet::CreepTendril::Instance* Battlenet::CreepTendril::Instance::Create(const Authentication::Settings& settings, TumorManager& manager) {
    if (!Battlenet::CreepTendril::s_instances && !Battlenet::CreepTendril::Initialize()) {
        return nullptr;
    }

    void* memory = Battlenet::g_allocator->Alloc(sizeof(Instance));

    if (!memory) {
        return nullptr;
    }

    return new (memory) Instance(settings, manager);
}

Battlenet::CreepTendril::Instance::~Instance() {
    STORM_ASSERT(s_creepModule);

    Battlenet::CreepTendril::s_creepDestroy(this->m_creep);
    this->m_creep = nullptr;

    if (!--Battlenet::CreepTendril::s_instances && Battlenet::CreepTendril::s_creepModule) {
        Battlenet::CreepTendril::s_creepTeardown();
        Battlenet::CreepTendril::s_creepModule->Destroy();
        Battlenet::CreepTendril::s_creepModule = nullptr;
    }
}

void Battlenet::CreepTendril::Instance::Destroy() {
    Battlenet::Delete(this);
}

void Battlenet::CreepTendril::Instance::EnumFunctions(EnumFunctionsCallback callback, void* param) {
    this->m_creep->EnumFunctions(callback, param);
}

void Battlenet::CreepTendril::Instance::DoSubscriptions() {
    this->m_eventAdapter->Subscribe(Battlenet::Event::DATAGRAM_CONNECTION_INIT, this->m_tendrilId);
    this->m_eventAdapter->Subscribe(Battlenet::Event::S2_LOBBY, this->m_tendrilId);
}

void Battlenet::CreepTendril::Instance::RecvEvent(const Event::Header& header, const BSN::EncodedObject* data) {
    BSN::BSNEncodedObjectPtr<Event::Header, ::Protocol, 0> object(&header);
    object.IncRef();
    this->m_creep->RecvEvent(&object, data);
}

void Battlenet::CreepTendril::Instance::Resolved(uint32_t request, const Client::DNSInfo& info) {
    BSN::Hard::SizeEncoder sizeEncoder;
    ProtocolHard::TypeInfoOf<Client::DNSInfo>::Encode(info, sizeEncoder);

    BSN::Hard::Encoder encoder;
    encoder.SetData(_alloca(sizeEncoder.m_size), sizeEncoder.m_size);
    ProtocolHard::TypeInfoOf<Client::DNSInfo>::Encode(info, encoder);

    this->m_creep->Resolved(request, encoder.m_data, (encoder.m_position + 7) >> 3);
}

void Battlenet::CreepTendril::Instance::Connected(uint32_t connection, const IP4::AddressPort& address) {
    BSN::Hard::SizeEncoder sizeEncoder;
    ProtocolHard::TypeInfoOf<IP4::AddressPort>::Encode(address, sizeEncoder);

    BSN::Hard::Encoder encoder;
    encoder.SetData(_alloca(sizeEncoder.m_size), sizeEncoder.m_size);
    ProtocolHard::TypeInfoOf<IP4::AddressPort>::Encode(address, encoder);

    this->m_creep->Connected(connection, encoder.m_data, (encoder.m_position + 7) >> 3);
}

void Battlenet::CreepTendril::Instance::Disconnected(uint32_t connection) {
    this->m_creep->Disconnected(connection);
}

bool Battlenet::CreepTendril::Instance::Recv(uint32_t connection, void* data, uint32_t size, uint32_t& used) {
    return this->m_creep->Recv(connection, data, size, used);
}

bool Battlenet::CreepTendril::Instance::RecvDatagram(uint32_t connection, void* data, uint32_t size, const IP4::AddressPort& address) {
    BSN::Hard::SizeEncoder sizeEncoder;
    int32_t r = ProtocolHard::TypeInfoOf<IP4::AddressPort>::Encode(address, sizeEncoder);
    STORM_ASSERT(r == BSN::CODEC_VALID);

    uint32_t addressSize = sizeEncoder.m_size;
    uint8_t* buffer = static_cast<uint8_t*>(_alloca(addressSize));

    BSN::Hard::Encoder encoder;
    encoder.SetData(buffer, addressSize);
    r = ProtocolHard::TypeInfoOf<IP4::AddressPort>::Encode(address, encoder);
    STORM_ASSERT(r == BSN::CODEC_VALID);

    return this->m_creep->RecvDatagram(connection, data, size, buffer, addressSize);
}

void Battlenet::CreepTendril::Instance::Process(uint32_t time) {
    this->m_creep->Process(time);
}

uint32_t Battlenet::CreepTendril::Instance::Resolve(uint32_t token, const char* hostname) {
    return this->m_adapter->Resolve(token, hostname);
}

uint32_t Battlenet::CreepTendril::Instance::Connect(const void* address, uint32_t addressSize) {
    BSN::Hard::Decoder decoder;
    decoder.SetData(address, addressSize);

    IP4::AddressPort decoded;

    if (ProtocolHard::TypeInfoOf<IP4::AddressPort>::Decode(decoded, decoder)) {
        DebugLog("Bad address from Creep");
        return 0;
    }

    return this->m_adapter->Connect(decoded, this->m_tendrilId);
}

void Battlenet::CreepTendril::Instance::Disconnect(uint32_t connection) {
    this->m_adapter->Disconnect(connection);
}

bool Battlenet::CreepTendril::Instance::Send(uint32_t connection, const void* data, uint32_t size) {
    return this->m_adapter->Send(connection, data, size);
}

uint32_t Battlenet::CreepTendril::Instance::OpenDatagram(int32_t port) {
    return this->m_adapter->OpenDatagram(port, this->m_tendrilId);
}

void Battlenet::CreepTendril::Instance::CloseDatagram(uint32_t connection) {
    this->m_adapter->CloseDatagram(connection);
}

bool Battlenet::CreepTendril::Instance::SendDatagram(uint32_t connection, const void* data, uint32_t size, const void* address, uint32_t addressSize) {
    BSN::Hard::Decoder decoder;
    decoder.SetData(address, addressSize);

    IP4::AddressPort decoded;

    if (ProtocolHard::TypeInfoOf<IP4::AddressPort>::Decode(decoded, decoder)) {
        DebugLog("Bad address from Creep");
        return false;
    }

    return this->m_adapter->SendDatagram(connection, data, size, decoded);
}

uint64_t Battlenet::CreepTendril::Instance::GetCurrentTime() const {
    return this->m_adapter->GetCurrentTime();
}

uint64_t Battlenet::CreepTendril::Instance::GetCurrentTick() const {
    return this->m_adapter->GetCurrentTick();
}

void Battlenet::CreepTendril::Instance::LogLevel(const char* message, int32_t level) {
    this->m_adapter->LogLevel(message, level);
}

Battlenet::ApplicationFile* Battlenet::CreepTendril::Instance::OpenApplicationFile(const char* name) {
    return this->m_adapter->OpenApplicationFile(name);
}

void Battlenet::CreepTendril::Instance::CloseApplicationFile(ApplicationFile* file) {
    this->m_adapter->CloseApplicationFile(file);
}

void Battlenet::CreepTendril::Instance::SendEvent(const BSN::EncodedObject* header, const BSN::EncodedObject* data) {
    BSN::BSNEncodedObject<Event::Header, ::Protocol> decoded;

    if (!decoded.EncodedObject::WalkAndGet(header)) {
        DebugLog("Bad event from Creep");
        return;
    }

    EventHandler handler = this->m_eventHandlers[decoded.m_data.m_eventType];
    (this->*handler)(decoded.m_data, data);
}

Battlenet::Service::Interface::Interface(TumorManager& manager) {
    this->m_manager = &manager;
    this->m_eventAdapter = nullptr;
    this->m_tendrilId = 0;
}

void Battlenet::Service::Interface::RecvEvent(const Event::Header& header, const BSN::EncodedObject* data) {
}

Battlenet::Service::Interface::~Interface() {
    if (this->m_tendrilId) {
        this->m_manager->GetTumor()->RemoveTendril(this->m_tendrilId);
    }
}

void Battlenet::Service::Interface::Register() {
    if (this->m_eventId.m_value) {
        Tumor* tumor = this->m_manager->GetTumor();
        tumor->AllocTendrilId(this->m_tendrilId);
        this->m_eventAdapter = tumor->AllocEventAdapter(this->m_eventId, *this, this->m_tendrilId);
        tumor->Subscribe(this->m_eventId, *this, this->m_tendrilId);
    }
}

void Battlenet::Service::Interface::SendEvent(const uint8_t& eventType, const BSN::FourCC& eventId, const BSN::EncodedObject* data) {
    if (this->m_eventAdapter) {
        this->m_eventAdapter->SendEvent(eventType, eventId, data);
    }
}

Battlenet::Tendril::Tendril(BSN::FourCC eventId, TumorManager& manager) : Service::Interface(manager) {
    this->m_eventId = eventId;

    if (this->m_eventId.m_value) {
        Tumor* tumor = this->m_manager->GetTumor();
        tumor->AllocTendrilId(this->m_tendrilId);
        this->m_eventAdapter = tumor->AllocEventAdapter(this->m_eventId, *this, this->m_tendrilId);
        tumor->Subscribe(this->m_eventId, *this, this->m_tendrilId);
    }

    this->m_adapter = manager.GetTumor()->AllocAdapter(*this, this->m_tendrilId);
}

Battlenet::Tendril::~Tendril() = default;

void Battlenet::Tendril::DoSubscriptions() {
}
