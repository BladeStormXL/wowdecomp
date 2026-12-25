#pragma once

// Inner header of the Ecs library: the only place, with its sources, that sees flecs.

#include <cstdint>
#include <mutex>
#include <shared_mutex>
#include <vector>
#include "flecs.h"
#include "game/ecs/Ecs.h"

namespace Ecs {
    enum : uint32_t {
        NUM_TYPES = 8,
        MAX_FIELDS = 1326,
        WATCH_BYTES = (MAX_FIELDS + 7) / 8,
        MAX_TERMS = 16,
    };

    enum : uint32_t {
        LIFE_ABSENT = 1,    // out of range, disabled for the queries
        LIFE_ANNOUNCED = 2, // complete and present: extensions may know it
        LIFE_LISTED = 4,    // on the list of changed lives
    };

    // Values of the host on every game entity.
    struct Life {
        uint32_t flags;
        uint32_t slot; // place in Host::announced
    };

    struct Legacy {
        void* object;
    };

    // One for each kind of box, on every unit and player from birth: null while there is no data.
    struct BoxSlot {
        void* data;
    };

    // The model an object shows in the world, as its object last gave it: a copy, on every entity from birth.
    struct ModelCopy {
        void* model;
    };

    // What the client publishes of its units and players for the extensions that ask for it: a copy of data the client
    // owns elsewhere. It is on no entity until a table has found its name, and leaves them all with the last such table.
    enum Copy : uint32_t {
        COPY_AURAS, // "client.Auras.1"
        COPY_CAST,  // "client.Cast.1"
        NUM_COPIES
    };

    enum Mode : uint32_t {
        MODE_NONE,   // not in a callback: setup
        MODE_EVENT,  // enter, world enter, field changes: reads and writes
        MODE_READ,   // leave, world leave: reads
        MODE_SYSTEM, // a system: reads, delayed writes
    };

    struct Table;

    struct Component {
        ecs_entity_t id; // its entity, generation included: what the tables, the queries and the extension use
        uint32_t size;
        uint32_t kinds;
        bool active;
        char name[64];
    };

    struct System {
        Table* table;
        ecs_entity_t id;
        ext_system_fn fn;
        void* user;
        uint32_t phase;
        uint32_t termCount;
        char name[64];
        uint32_t sizes[MAX_TERMS]; // term i is field i of the query
        bool readsTransform;
        bool active;
        uint32_t readsCopies; // one bit for each Copy in its terms
    };

    struct LifeWatch {
        uint32_t kinds;
        ext_life_fn fn;
        void* user;
        bool active;
    };

    struct FieldWatch {
        uint32_t kinds;
        uint32_t first;
        uint32_t count;
        ext_field_fn fn;
        void* user;
        bool active;
    };

    struct Pending {
        ecs_entity_t entity;
        ecs_entity_t component;
    };

    // One extension: its table and all it registered.
    struct Table {
        ext_api api;
        char name[32];
        Mode mode;
        bool inWorld;     // had its world enter
        bool entered;     // had it in this very frame: no field change of before
        bool faulted;     // a callback faulted: no more calls
        bool closing;     // closed inside a phase: freed at the next BeginFrame
        bool removed;     // nothing registered is left
        bool setupWaits;  // registered inside a phase: starts at the next BeginFrame
        uint32_t copies;        // one bit for each Copy it found by name
        uint32_t copiesCounted; // those that count in Host::copyUsers
        const char* lastError;
        std::vector<Component> components;
        std::vector<System*> systems;
        std::vector<LifeWatch> lifeWatches;
        std::vector<FieldWatch> fieldWatches;
        std::vector<Pending> pending; // writes of the running system that wait for its end

        bool Stopped() const {
            return this->faulted || this->closing || this->removed;
        }
    };

    struct FieldNote {
        ecs_entity_t entity;
        uint32_t field;
        uint32_t before;
    };

    struct Host {
        ecs_world_t* world;
        Client client;
        CallFunc call;
        LogFunc log;
        FrameFunc frame;
        uint32_t thread;

        ecs_entity_t guidId;
        ecs_entity_t kindId;
        ecs_entity_t transformId;
        ecs_entity_t legacyId;
        ecs_entity_t lifeId;
        ecs_entity_t modelId;
        ecs_entity_t announcedId;
        ecs_entity_t boxIds[NUM_BOXES];
        uint32_t boxCounts[NUM_BOXES] = {}; // entities that hold a box of each kind
        ecs_entity_t copyIds[NUM_COPIES];
        ecs_query_t* copyQueries[NUM_COPIES];
        uint32_t copyUsers[NUM_COPIES];   // tables that found it: it is on every unit and player while there is one
        uint32_t copyReaders[NUM_COPIES]; // running systems that read it: it is written in each frame while there is one
        ecs_table_t* birthTables[NUM_TYPES];
        ecs_query_t* transformQuery;

        uint32_t objectCount;
        ecs_entity_t self;
        bool worldPresent;
        uint32_t mapId;
        bool inSystems; // a system runs: nothing may be created
        ecs_world_t* stage; // where the running system delays its writes
        uint32_t busy; // inside a phase, an event or a callback: tables are not removed, setup waits
        Table* current;

        std::vector<ecs_entity_t> changed;
        std::vector<ecs_entity_t> announced;
        std::vector<FieldNote> notes;
        uint8_t watchBits[NUM_TYPES][WATCH_BYTES];
        bool typeWatched[NUM_TYPES];
        uint32_t watchBuilds; // times the two above were worked out again

        std::vector<Table*> tables;
        std::vector<Table*> retired; // closed, emptied, kept until Shutdown so that no address serves twice
        std::vector<System*> phaseSystems[NUM_PHASES];
        uint32_t transformReaders[NUM_PHASES];
        int64_t lastRun[NUM_PHASES];
        int64_t clockFrequency;

        // Scratch, kept to avoid an allocation in each frame.
        std::vector<ecs_entity_t> batch;
        std::vector<ecs_entity_t> entered;
        std::vector<ecs_entity_t> leaving;
        std::vector<ecs_entity_t> waiting;
        std::vector<ext_field_change> changes;
        std::vector<ext_field_change> watched;
    };

    extern Host* s_host;
    // Taken whole by the main thread around every change of Host::tables, Table::closing, Host::log and s_host (the
    // making of the world included), and shared by the log of a table, the one function another thread may call.
    extern std::shared_mutex g_tablesLock;

    // World.cpp
    bool OnMainThread();
    Life* LifeOf(ecs_entity_t entity);
    uint32_t KindOf(ecs_entity_t entity);
    void HostLog(int32_t level, const char* text);
    void ClientLog(const char* name, int32_t level, const char* text);
    void RefreshWork();
    uint32_t CopySize(uint32_t copy);
    void CopyUse(uint32_t copy);
    void CopyDrop(uint32_t copy);
    void CopyFill(uint32_t copy, void* object, void* out);
    void PublishCopy(uint32_t copy);

    // Extensions.cpp
    bool Invoke(Table* table, Mode mode, void (*thunk)(void* data), void* data);
    void TablesBeginFrame();
    void TablesShutdown();
    // Waits until no other thread is inside the log function a loader gave; false when the time is over first. To be
    // called once SetLog has replaced that function.
    bool LogCallsEnd(uint32_t milliseconds);
    void RebuildWatches();
    void RunSystems(Phase phase, float delta);
    void SendLife(Table* table, uint32_t event, const ecs_entity_t* entities, uint32_t count);
    void AttachComponents(Table* table, ecs_entity_t entity, uint32_t kind);
    void DetachComponents(ecs_entity_t entity);
    void SendFields(Table* table, const std::vector<ext_field_change>& changes);
}
