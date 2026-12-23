#include "game/network/battlenet/tumor/Tumor.h"
#include <cstring>
#include <new>
#include "engine/storm/storm.h"
#include "game/network/battlenet/Battlenet.h"

Battlenet::Tumor::Tumor(Application& application) {
    this->m_application = &application;
    this->m_nextTendrilId = 1;

    for (int32_t i = 0; i < NUM_EVENT_BINDINGS; i++) {
        this->m_eventBindings[i].m_subscriber = nullptr;
        this->m_eventBindings[i].m_active = false;
        this->m_eventBindings[i].m_tendrilId = 0;
        this->m_eventBindings[i].m_eventId.m_value = 0;
    }

    for (int32_t i = 0; i < NUM_CONNECTION_BINDINGS; i++) {
        this->m_connectionBindings[i].m_connection = 0;
        this->m_connectionBindings[i].m_client = nullptr;
        this->m_connectionBindings[i].m_active = false;
        this->m_connectionBindings[i].m_tendrilId = 0;
    }

    for (int32_t i = 0; i < NUM_TOKEN_BINDINGS; i++) {
        this->m_tokenBindings[i].m_token = 0;
        this->m_tokenBindings[i].m_request = 0;
        this->m_tokenBindings[i].m_client = nullptr;
        this->m_tokenBindings[i].m_active = false;
    }

    memset(this->m_adapters, 0, sizeof(this->m_adapters));
    memset(this->m_eventAdapters, 0, sizeof(this->m_eventAdapters));
}

Battlenet::Tumor::~Tumor() {
    for (int32_t i = 0; i < NUM_ADAPTERS; i++) {
        if (this->m_adapters[i]) {
            Battlenet::Delete(this->m_adapters[i]);
            this->m_adapters[i] = nullptr;
        }
    }

    for (int32_t i = 0; i < NUM_ADAPTERS; i++) {
        if (this->m_eventAdapters[i]) {
            Battlenet::Delete(this->m_eventAdapters[i]);
            this->m_eventAdapters[i] = nullptr;
        }
    }
}

bool Battlenet::Initialize(Allocator& allocator) {
    STORM_ASSERT(!g_allocator || g_allocator == &allocator);

    Battlenet::g_allocator = &allocator;
    return true;
}

void Battlenet::Teardown() {
    Battlenet::g_allocator = nullptr;
}

bool Battlenet::Tumor::AllocTendrilId(uint32_t& tendrilId) {
    tendrilId = this->m_nextTendrilId++;
    uint32_t first = tendrilId;

    do {
        uint32_t i = 0;

        while (!this->m_eventAdapters[i] || this->m_eventAdapters[i]->m_tendrilId != tendrilId) {
            if (++i >= NUM_ADAPTERS) {
                return true;
            }
        }

        tendrilId = this->m_nextTendrilId++;
    } while (tendrilId != first);

    return false;
}

void Battlenet::Tumor::Process(uint32_t time) {
    for (int32_t i = 0; i < NUM_ADAPTERS; i++) {
        if (this->m_adapters[i]) {
            static_cast<SystemClient*>(this->m_adapters[i])->Process(time);
        }
    }
}

Battlenet::Tumor::ConnectionBinding* Battlenet::Tumor::FindConnectionBinding(uint32_t connection) {
    uint32_t i = 0;

    while (!this->m_connectionBindings[i].m_active || this->m_connectionBindings[i].m_connection != connection) {
        if (++i >= NUM_CONNECTION_BINDINGS) {
            return nullptr;
        }
    }

    return &this->m_connectionBindings[i];
}

Battlenet::Tumor::TokenBinding* Battlenet::Tumor::FindTokenBinding(uint32_t token) {
    uint32_t i = 0;

    while (!this->m_tokenBindings[i].m_active || this->m_tokenBindings[i].m_token != token) {
        if (++i >= NUM_TOKEN_BINDINGS) {
            return nullptr;
        }
    }

    return &this->m_tokenBindings[i];
}

Battlenet::Tumor::EventBinding* Battlenet::Tumor::AllocEventBinding() {
    uint32_t i = 0;

    while (this->m_eventBindings[i].m_active) {
        if (++i >= NUM_EVENT_BINDINGS) {
            DebugLog("Ran out of room in Tumor::m_eventBindings");
            return nullptr;
        }
    }

    return &this->m_eventBindings[i];
}

Battlenet::Tumor::ConnectionBinding* Battlenet::Tumor::AllocConnectionBinding() {
    uint32_t i = 0;

    while (this->m_connectionBindings[i].m_active) {
        if (++i >= NUM_CONNECTION_BINDINGS) {
            DebugLog("Ran out of room in Tumor::m_connectionBindings");
            return nullptr;
        }
    }

    return &this->m_connectionBindings[i];
}

Battlenet::Tumor::TokenBinding* Battlenet::Tumor::AllocTokenBinding() {
    uint32_t i = 0;

    while (this->m_tokenBindings[i].m_active) {
        if (++i >= NUM_TOKEN_BINDINGS) {
            DebugLog("Ran out of room in Tumor::m_tokenBindings");
            return nullptr;
        }
    }

    TokenBinding* binding = &this->m_tokenBindings[i];
    binding->m_token = i;
    return binding;
}

void Battlenet::Tumor::Subscribe(BSN::FourCC eventId, EventSubscriber& subscriber, const uint32_t& tendrilId) {
    EventBinding* binding = this->AllocEventBinding();

    if (binding) {
        binding->m_eventId = eventId;
        binding->m_subscriber = &subscriber;
        binding->m_active = true;
        binding->m_tendrilId = tendrilId;
    }
}

Battlenet::Tumor::Adapter* Battlenet::Tumor::AllocAdapter(SystemClient& client, const uint32_t& tendrilId) {
    uint32_t index = 0;

    while (this->m_adapters[index]) {
        if (++index >= NUM_ADAPTERS) {
            DebugLog("No space in Tumor::m_adapters for new Tendril");
            return nullptr;
        }
    }

    void* memory = Battlenet::g_allocator->Alloc(sizeof(Adapter));
    Adapter* adapter = memory ? new (memory) Adapter(client, this, index, tendrilId) : nullptr;
    this->m_adapters[index] = adapter;
    return adapter;
}

Battlenet::Tumor::EventAdapter* Battlenet::Tumor::AllocEventAdapter(BSN::FourCC eventId, EventSubscriber& subscriber, const uint32_t& tendrilId) {
    uint32_t index = 0;

    while (this->m_eventAdapters[index]) {
        if (++index >= NUM_ADAPTERS) {
            DebugLog("No space in Tumor::m_eventAdapters for new Tendril");
            return nullptr;
        }
    }

    void* memory = Battlenet::g_allocator->Alloc(sizeof(EventAdapter));
    EventAdapter* adapter = memory ? new (memory) EventAdapter(eventId, subscriber, this, index, tendrilId) : nullptr;
    this->m_eventAdapters[index] = adapter;
    return adapter;
}

void Battlenet::Tumor::RemoveTendril(const uint32_t& tendrilId) {
    for (int32_t i = 0; i < NUM_ADAPTERS; i++) {
        if (this->m_eventAdapters[i] && this->m_eventAdapters[i]->m_tendrilId == tendrilId) {
            Battlenet::Delete(this->m_eventAdapters[i]);
            this->m_eventAdapters[i] = nullptr;
        }
    }

    for (int32_t i = 0; i < NUM_ADAPTERS; i++) {
        if (this->m_adapters[i] && this->m_adapters[i]->m_tendrilId == tendrilId) {
            Battlenet::Delete(this->m_adapters[i]);
            this->m_adapters[i] = nullptr;
        }
    }

    for (int32_t i = 0; i < NUM_EVENT_BINDINGS; i++) {
        if (this->m_eventBindings[i].m_active && this->m_eventBindings[i].m_tendrilId == tendrilId) {
            this->m_eventBindings[i].m_active = false;
        }
    }

    for (int32_t i = 0; i < NUM_CONNECTION_BINDINGS; i++) {
        if (this->m_connectionBindings[i].m_active && this->m_connectionBindings[i].m_tendrilId == tendrilId) {
            this->m_connectionBindings[i].m_active = false;
        }
    }
}

uint32_t Battlenet::Tumor::Connect(uint32_t requestorId, const IP4::AddressPort& address, const uint32_t& tendrilId) {
    STORM_ASSERT(m_adapters[requestorId]);

    ConnectionBinding* binding = this->AllocConnectionBinding();

    if (!binding) {
        DebugLog("Couldn't get a connectionId!");
        return static_cast<uint32_t>(-1);
    }

    uint32_t connection = this->m_application->Connect(address, tendrilId);
    binding->m_connection = connection;
    binding->m_client = this->m_adapters[requestorId];
    binding->m_active = true;
    binding->m_tendrilId = tendrilId;
    return connection;
}

uint32_t Battlenet::Tumor::OpenDatagram(uint32_t requestorId, int32_t port, const uint32_t& tendrilId) {
    STORM_ASSERT(m_adapters[requestorId]);

    ConnectionBinding* binding = this->AllocConnectionBinding();

    if (!binding) {
        DebugLog("Couldn't get a connectionId!");
        return static_cast<uint32_t>(-1);
    }

    uint32_t connection = this->m_application->OpenDatagram(port, tendrilId);
    binding->m_connection = connection;
    binding->m_client = this->m_adapters[requestorId];
    binding->m_active = true;
    binding->m_tendrilId = tendrilId;
    return connection;
}

void Battlenet::Tumor::Resolved(uint32_t request, const Client::DNSInfo& info) {
    TokenBinding* binding = this->FindTokenBinding(request);

    if (binding) {
        binding->m_client->Resolved(binding->m_request, info);
        binding->m_token = 0;
        binding->m_client = nullptr;
        binding->m_active = false;
    }
}

void Battlenet::Tumor::Connected(uint32_t connection, const IP4::AddressPort& address) {
    ConnectionBinding* binding = this->FindConnectionBinding(connection);

    if (binding) {
        binding->m_client->Connected(connection, address);
    }
}

void Battlenet::Tumor::Disconnected(uint32_t connection) {
    ConnectionBinding* binding = this->FindConnectionBinding(connection);

    if (binding) {
        binding->m_client->Disconnected(connection);
        binding->m_connection = 0;
        binding->m_client = nullptr;
        binding->m_active = false;
    }
}

bool Battlenet::Tumor::Recv(uint32_t connection, void* data, uint32_t size, uint32_t& used) {
    ConnectionBinding* binding = this->FindConnectionBinding(connection);

    if (binding) {
        return binding->m_client->Recv(connection, data, size, used);
    }

    return false;
}

bool Battlenet::Tumor::RecvDatagram(uint32_t connection, void* data, uint32_t size, const IP4::AddressPort& address) {
    ConnectionBinding* binding = this->FindConnectionBinding(connection);

    if (binding) {
        return binding->m_client->RecvDatagram(connection, data, size, address);
    }

    return false;
}

void Battlenet::Tumor::SendEvent(const Event::Header& header, const BSN::EncodedObject* data) {
    if (header.m_destination.m_type == Event::Header::Target::TYPE_EVENT_ID) {
        STORM_ASSERT(header.m_destination.m_value);
        for (int32_t i = 0; i < NUM_EVENT_BINDINGS; i++) {
            if (this->m_eventBindings[i].m_active && this->m_eventBindings[i].m_eventId.m_value == header.m_destination.m_value) {
                this->m_eventBindings[i].m_subscriber->RecvEvent(header, data);
            }
        }
    } else if (header.m_destination.m_type == Event::Header::Target::TYPE_ADAPTER) {
        EventAdapter* adapter = this->m_eventAdapters[header.m_destination.m_value];

        if (adapter) {
            static_cast<EventSubscriber*>(adapter)->RecvEvent(header, data);
        }
    }
}

Battlenet::Tumor::Adapter::Adapter(SystemClient& client, Tumor* tumor, uint32_t index, const uint32_t& tendrilId) {
    this->m_tendrilId = tendrilId;
    this->m_index = index;
    this->m_tumor = tumor;
    this->m_client = &client;
}

inline uint32_t Battlenet::Tumor::Resolve(uint32_t requestorId, uint32_t token, const char* hostname) {
    STORM_ASSERT(m_adapters[requestorId]);

    TokenBinding* binding = this->AllocTokenBinding();
    if (!binding) {
        return 0;
    }

    binding->m_request = token;
    binding->m_client = this->m_adapters[requestorId];
    binding->m_active = true;
    return this->m_application->Resolve(binding->m_token, hostname);
}

uint32_t Battlenet::Tumor::Adapter::Resolve(uint32_t token, const char* hostname) {
    return this->m_tumor->Resolve(this->m_index, token, hostname);
}

uint32_t Battlenet::Tumor::Adapter::Connect(const IP4::AddressPort& address, const uint32_t& tendrilId) {
    return this->m_tumor->Connect(this->m_index, address, tendrilId);
}

inline void Battlenet::Tumor::Disconnect(uint32_t requestorId, uint32_t connection) {
    STORM_ASSERT(m_adapters[requestorId]);

#if defined(WOWDECOMP_ASSERTIONS)
    const ConnectionBinding* binding = this->FindConnectionBinding(connection);
    STORM_ASSERT(binding);
    STORM_ASSERT(binding->m_client == m_adapters[requestorId]);
#endif
    this->m_application->Disconnect(connection);
}

void Battlenet::Tumor::Adapter::Disconnect(uint32_t connection) {
    this->m_tumor->Disconnect(this->m_index, connection);
}

inline bool Battlenet::Tumor::Send(uint32_t requestorId, uint32_t connection, const void* data, uint32_t size) {
    STORM_ASSERT(m_adapters[requestorId]);

#if defined(WOWDECOMP_ASSERTIONS)
    const ConnectionBinding* binding = this->FindConnectionBinding(connection);
    STORM_ASSERT(binding);
    STORM_ASSERT(binding->m_client == m_adapters[requestorId]);
#endif
    return this->m_application->Send(connection, data, size);
}

bool Battlenet::Tumor::Adapter::Send(uint32_t connection, const void* data, uint32_t size) {
    return this->m_tumor->Send(this->m_index, connection, data, size);
}

uint32_t Battlenet::Tumor::Adapter::OpenDatagram(int32_t port, const uint32_t& tendrilId) {
    return this->m_tumor->OpenDatagram(this->m_index, port, tendrilId);
}

inline void Battlenet::Tumor::CloseDatagram(uint32_t requestorId, uint32_t connection) {
    STORM_ASSERT(m_adapters[requestorId]);
    this->m_application->CloseDatagram(connection);
}

void Battlenet::Tumor::Adapter::CloseDatagram(uint32_t connection) {
    this->m_tumor->CloseDatagram(this->m_index, connection);
}

inline bool Battlenet::Tumor::SendDatagram(uint32_t requestorId, uint32_t connection, const void* data, uint32_t size, const IP4::AddressPort& address) {
    STORM_ASSERT(m_adapters[requestorId]);
    return this->m_application->SendDatagram(connection, data, size, address);
}

bool Battlenet::Tumor::Adapter::SendDatagram(uint32_t connection, const void* data, uint32_t size, const IP4::AddressPort& address) {
    return this->m_tumor->SendDatagram(this->m_index, connection, data, size, address);
}

uint64_t Battlenet::Tumor::Adapter::GetCurrentTime() const {
    return this->m_tumor->m_application->GetCurrentTime();
}

uint64_t Battlenet::Tumor::Adapter::GetCurrentTick() const {
    return this->m_tumor->m_application->GetCurrentTick();
}

void Battlenet::Tumor::Adapter::LogLevel(const char* message, int32_t level) {
    this->m_tumor->m_application->LogLevel(message, level);
}

Battlenet::ApplicationFile* Battlenet::Tumor::Adapter::OpenApplicationFile(const char* name) {
    return this->m_tumor->m_application->OpenApplicationFile(name);
}

void Battlenet::Tumor::Adapter::CloseApplicationFile(ApplicationFile* file) {
    this->m_tumor->m_application->CloseApplicationFile(file);
}

Battlenet::Tumor::Adapter::~Adapter() = default;

void Battlenet::Tumor::Adapter::Destroy() {
    Battlenet::Delete(this);
}

void Battlenet::Tumor::Adapter::Resolved(uint32_t request, const Client::DNSInfo& info) {
    this->m_client->Resolved(request, info);
}

void Battlenet::Tumor::Adapter::Connected(uint32_t connection, const IP4::AddressPort& address) {
    this->m_client->Connected(connection, address);
}

void Battlenet::Tumor::Adapter::Disconnected(uint32_t connection) {
    this->m_client->Disconnected(connection);
}

bool Battlenet::Tumor::Adapter::Recv(uint32_t connection, void* data, uint32_t size, uint32_t& used) {
    return this->m_client->Recv(connection, data, size, used);
}

bool Battlenet::Tumor::Adapter::RecvDatagram(uint32_t connection, void* data, uint32_t size, const IP4::AddressPort& address) {
    return this->m_client->RecvDatagram(connection, data, size, address);
}

void Battlenet::Tumor::Adapter::Process(uint32_t time) {
    this->m_client->Process(time);
}

Battlenet::Tumor::EventAdapter::EventAdapter(BSN::FourCC eventId, EventSubscriber& subscriber, Tumor* tumor, uint32_t index, const uint32_t& tendrilId) {
    this->m_eventId = eventId;
    this->m_tendrilId = tendrilId;
    this->m_tumor = tumor;
    this->m_index = index;
    this->m_subscriber = &subscriber;
}

void Battlenet::Tumor::EventAdapter::SendEvent(uint8_t eventType, uint32_t adapter, const BSN::EncodedObject* data) {
    Event::Header header;
    header.m_eventType = eventType;
    header.m_source.m_exists = true;
    header.m_source.m_adapter = this->m_index;
    header.m_source.m_event = this->m_eventId.m_value;
    header.m_destination.m_type = Event::Header::Target::TYPE_ADAPTER;
    header.m_destination.m_value = adapter;
    this->m_tumor->SendEvent(header, data);
}

void Battlenet::Tumor::EventAdapter::SendEvent(uint8_t eventType, BSN::FourCC eventId, const BSN::EncodedObject* data) {
    Event::Header header;
    header.m_eventType = eventType;
    header.m_source.m_exists = true;
    header.m_source.m_adapter = this->m_index;
    header.m_source.m_event = this->m_eventId.m_value;
    header.m_destination.m_type = Event::Header::Target::TYPE_EVENT_ID;
    header.m_destination.m_value = eventId.m_value;
    this->m_tumor->SendEvent(header, data);
}

void Battlenet::Tumor::EventAdapter::Subscribe(BSN::FourCC eventId, const uint32_t& tendrilId) {
    this->m_tumor->Subscribe(eventId, *this, tendrilId);
}

Battlenet::Tumor::EventAdapter::~EventAdapter() = default;

void Battlenet::Tumor::EventAdapter::RecvEvent(const Event::Header& header, const BSN::EncodedObject* data) {
    this->m_subscriber->RecvEvent(header, data);
}
