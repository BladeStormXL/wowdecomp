#include "game/ecs/Host.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <windows.h>

// The functions of the table (ext_api.h), and what a table registered: components, systems, events.

namespace Ecs {
    static thread_local uint32_t t_hostDepth;
    // Calls of the loader's log function in progress: on all threads, and on this one.
    static std::atomic<uint32_t> s_logCalls;
    static thread_local uint32_t t_logCalls;

    static const uint32_t ALL_KINDS = 0xFEu;
    static const char* const s_phaseNames[NUM_PHASES] = { "BeginFrame", "AfterNetwork", "AfterMove", "BeforeCamera", "Update", "AfterEntities", "AfterAnimate" };

    // Marks the functions of the table for InHostCode.
    struct HostCode {
        HostCode() {
            t_hostDepth++;
        }

        ~HostCode() {
            t_hostDepth--;
        }
    };

    bool InHostCode() {
        return t_hostDepth != 0;
    }

    // ---- Calls into an extension

    bool Invoke(Table* table, Mode mode, void (*thunk)(void* data), void* data) {
        Host* host = s_host;

        if (table->Stopped()) {
            return false;
        }

        Table* current = host->current;
        Mode previous = table->mode;
        uint32_t depth = t_hostDepth;
        host->current = table;
        table->mode = mode;
        host->busy++;
        t_hostDepth = 0;

        bool ok = true;

        if (host->call) {
            ok = host->call(&table->api, thunk, data);
        } else {
            thunk(data);
        }

        t_hostDepth = depth;
        host->busy--;
        table->mode = previous;
        host->current = current;

        if (!ok) {
            // No more calls from now on; what it registered goes at the next BeginFrame.
            table->faulted = true;
            g_phaseWork[PHASE_BEGIN_FRAME]++;
        }

        return ok;
    }

    struct LifeCall {
        ext_life_fn fn;
        ext_life life;
    };

    void SendLife(Table* table, uint32_t event, const ecs_entity_t* entities, uint32_t count) {
        Host* host = s_host;
        bool world = event == EXT_LIFE_WORLD_ENTER || event == EXT_LIFE_WORLD_LEAVE;
        Mode mode = event == EXT_LIFE_ENTER || event == EXT_LIFE_WORLD_ENTER ? MODE_EVENT : MODE_READ;

        for (size_t i = 0; i < table->lifeWatches.size(); i++) {
            const LifeWatch watch = table->lifeWatches[i];

            if (!watch.active) {
                continue;
            }

            LifeCall call = { watch.fn, { sizeof(ext_life), event, 0, host->mapId, nullptr, watch.user, &table->api } };

            if (!world) {
                host->batch.clear();

                for (uint32_t j = 0; j < count; j++) {
                    if (KindOf(entities[j]) & watch.kinds) {
                        host->batch.push_back(entities[j]);
                    }
                }

                if (host->batch.empty()) {
                    continue;
                }

                call.life.count = static_cast<uint32_t>(host->batch.size());
                call.life.entities = host->batch.data();
            }

            if (!Invoke(table, mode, [](void* data) { static_cast<LifeCall*>(data)->fn(&static_cast<LifeCall*>(data)->life); }, &call)) {
                return;
            }
        }
    }

    struct FieldCall {
        ext_field_fn fn;
        ext_field_changes changes;
    };

    void SendFields(Table* table, const std::vector<ext_field_change>& changes) {
        Host* host = s_host;

        for (size_t i = 0; i < table->fieldWatches.size(); i++) {
            const FieldWatch watch = table->fieldWatches[i];

            if (!watch.active) {
                continue;
            }

            host->watched.clear();
            ecs_entity_t entity = 0;
            uint32_t kind = 0;

            for (const ext_field_change& change : changes) {
                if (change.entity != entity) {
                    entity = change.entity;
                    kind = KindOf(entity);
                }

                if ((kind & watch.kinds) && change.field - watch.first < watch.count) {
                    host->watched.push_back(change);
                }
            }

            if (host->watched.empty()) {
                continue;
            }

            FieldCall call = { watch.fn, { sizeof(ext_field_changes), static_cast<uint32_t>(host->watched.size()), host->watched.data(), watch.user, &table->api } };

            if (!Invoke(table, MODE_EVENT, [](void* data) { static_cast<FieldCall*>(data)->fn(&static_cast<FieldCall*>(data)->changes); }, &call)) {
                return;
            }
        }
    }

    struct RowsCall {
        ext_system_fn fn;
        ext_rows rows;
    };

    // One batch of rows of a system. The guard sits inside: whatever the extension does, the iteration ends normally.
    static void RunRows(ecs_iter_t* it) {
        System* system = static_cast<System*>(it->ctx);

        if (it->count <= 0 || system->table->Stopped()) {
            return;
        }

        ext_column columns[MAX_TERMS];

        for (uint32_t i = 0; i < system->termCount; i++) {
            // A term is a field of the query, in the same order. An optional one is set for all the rows of a batch or
            // for none; a term that must not match is never set.
            columns[i].base = ecs_field_is_set(it, static_cast<int8_t>(i)) ? ecs_field_w_size(it, system->sizes[i], static_cast<int8_t>(i)) : nullptr;
            columns[i].stride = system->sizes[i];
            columns[i].size = system->sizes[i];
        }

        RowsCall call = { system->fn, { sizeof(ext_rows), static_cast<uint32_t>(it->count), it->entities, columns, system->termCount, it->delta_time, system->user, &system->table->api } };
        Invoke(system->table, MODE_SYSTEM, [](void* data) { static_cast<RowsCall*>(data)->fn(&static_cast<RowsCall*>(data)->rows); }, &call);
    }

    // The systems of a phase, in the order of their creation. Each one runs alone: what it set is there when it returns.
    void RunSystems(Phase phase, float delta) {
        Host* host = s_host;
        host->inSystems = true;
        // Writes of a system go through the stage, which delays them; through the world they would move the rows the
        // system walks.
        host->stage = ecs_get_stage(host->world, 0);

        for (System* system : host->phaseSystems[phase]) {
            Table* table = system->table;

            if (!table->inWorld || table->Stopped()) {
                continue;
            }

            ecs_run(host->world, system->id, delta, nullptr);
            table->pending.clear();
        }

        host->stage = nullptr;
        host->inSystems = false;
    }

    // ---- What a table registered

    void RebuildWatches() {
        Host* host = s_host;
        host->watchBuilds++;
        memset(host->watchBits, 0, sizeof(host->watchBits));
        memset(host->typeWatched, 0, sizeof(host->typeWatched));
        g_fieldWatches = 0;

        for (const Table* table : host->tables) {
            if (table->Stopped()) {
                continue;
            }

            for (const FieldWatch& watch : table->fieldWatches) {
                if (!watch.active) {
                    continue;
                }

                g_fieldWatches++;

                for (uint32_t typeId = 0; typeId < NUM_TYPES; typeId++) {
                    if (!(watch.kinds & (1u << typeId))) {
                        continue;
                    }

                    host->typeWatched[typeId] = true;

                    for (uint32_t field = watch.first; field < watch.first + watch.count; field++) {
                        host->watchBits[typeId][field >> 3] |= static_cast<uint8_t>(1u << (field & 7));
                    }
                }
            }
        }
    }

    void AttachComponents(Table* table, ecs_entity_t entity, uint32_t kind) {
        for (const Component& component : table->components) {
            if (component.active && (component.kinds & kind)) {
                ecs_add_id(s_host->world, entity, component.id);
            }
        }
    }

    void DetachComponents(ecs_entity_t entity) {
        for (const Table* table : s_host->tables) {
            for (const Component& component : table->components) {
                ecs_remove_id(s_host->world, entity, component.id);
            }
        }
    }

    // Starts what the table registered since the last time.
    static void Activate(Table* table) {
        Host* host = s_host;

        for (Component& component : table->components) {
            if (component.active) {
                continue;
            }

            component.active = true;

            if (table->inWorld && component.kinds) {
                for (ecs_entity_t entity : host->announced) {
                    if (KindOf(entity) & component.kinds) {
                        ecs_add_id(host->world, entity, component.id);
                    }
                }
            }
        }

        // The copies the table found by name, before its systems read them.
        for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
            if ((table->copies & ~table->copiesCounted) & (1u << copy)) {
                table->copiesCounted |= 1u << copy;
                CopyUse(copy);
            }
        }

        uint32_t firstRead = 0;

        for (System* system : table->systems) {
            if (!system->active) {
                system->active = true;
                host->phaseSystems[system->phase].push_back(system);
                host->transformReaders[system->phase] += system->readsTransform;

                for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
                    if ((system->readsCopies >> copy) & 1) {
                        firstRead |= host->copyReaders[copy] ? 0 : 1u << copy;
                        host->copyReaders[copy]++;
                    }
                }
            }
        }

        // No network poll wrote a copy that had no reader: its rows are empty, or hold what a `get` left. The first
        // system to read it may run before the next poll, so they are written here.
        for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
            if ((firstRead & (1u << copy)) && host->worldPresent) {
                PublishCopy(copy);
            }
        }

        for (LifeWatch& watch : table->lifeWatches) {
            watch.active = true;
        }

        for (FieldWatch& watch : table->fieldWatches) {
            watch.active = true;
        }

        table->setupWaits = false;
        RebuildWatches();
        RefreshWork();
    }

    static void Registered(Table* table) {
        if (s_host->busy) {
            table->setupWaits = true;
            g_phaseWork[PHASE_BEGIN_FRAME]++;
        } else {
            Activate(table);
        }
    }

    // Removes all the table registered. Never while a phase runs.
    static void Remove(Table* table) {
        Host* host = s_host;

        for (System* system : table->systems) {
            if (system->active) {
                std::vector<System*>& list = host->phaseSystems[system->phase];
                list.erase(std::find(list.begin(), list.end(), system));
                host->transformReaders[system->phase] -= system->readsTransform;

                for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
                    host->copyReaders[copy] -= (system->readsCopies >> copy) & 1;
                }

                // The next system of this phase starts with a delta of 0, as the first one did.
                if (list.empty()) {
                    host->lastRun[system->phase] = 0;
                }
            }

            ecs_delete(host->world, system->id);
            delete system;
        }

        // Deleting a component takes it off every entity.
        for (const Component& component : table->components) {
            ecs_delete(host->world, component.id);
        }

        for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
            if (table->copiesCounted & (1u << copy)) {
                CopyDrop(copy);
            }
        }

        table->copies = 0;
        table->copiesCounted = 0;
        table->systems.clear();
        table->components.clear();
        table->lifeWatches.clear();
        table->fieldWatches.clear();
        table->pending.clear();
        table->removed = true;
        table->inWorld = false;
        table->setupWaits = false;
    }

    // Takes a closed table off the list and keeps it, emptied, until the end of the world: its address is never given
    // to another table, and a thread that still calls its log reads a function that is there. Under the lock.
    static void Retire(Table* table) {
        Host* host = s_host;
        host->tables.erase(std::find(host->tables.begin(), host->tables.end(), table));
        std::vector<Component>().swap(table->components);
        std::vector<System*>().swap(table->systems);
        std::vector<LifeWatch>().swap(table->lifeWatches);
        std::vector<FieldWatch>().swap(table->fieldWatches);
        std::vector<Pending>().swap(table->pending);
        table->closing = true;
        host->retired.push_back(table);
    }

    void TablesBeginFrame() {
        Host* host = s_host;
        // The watch bits change with a table that goes; one that starts what it registered rebuilds them itself.
        bool rebuild = false;

        for (size_t i = 0; i < host->tables.size();) {
            Table* table = host->tables[i];

            if (table->closing) {
                Remove(table);
                rebuild = true;
                std::unique_lock<std::shared_mutex> lock(g_tablesLock);
                Retire(table);
                continue;
            }

            if (table->faulted && !table->removed) {
                Remove(table);
                rebuild = true;
            } else if (table->setupWaits) {
                Activate(table);
            }

            i++;
        }

        if (rebuild) {
            RebuildWatches();
        }

        RefreshWork();
    }

    void TablesShutdown() {
        Host* host = s_host;

        for (Table* table : host->tables) {
            Remove(table);
            delete table;
        }

        host->tables.clear();

        for (Table* table : host->retired) {
            delete table;
        }

        host->retired.clear();
    }

    // ---- The functions of the table

    static const char* const ERROR_NONE = "";
    static const char* const ERROR_THREAD = "called from another thread than the main one";
    static const char* const ERROR_REMOVED = "the table was removed";
    static const char* const ERROR_IN_CALLBACK = "setup is not allowed inside a callback";
    static const char* const ERROR_IN_SYSTEM = "setup is not allowed while a system runs";
    static const char* const ERROR_ENTITY = "no such entity, or it was not announced";
    static const char* const ERROR_COMPONENT = "not a component of the client or of this table";
    static const char* const ERROR_NOT_YOURS = "only your own components can be written";
    static const char* const ERROR_NO_WRITE = "writing is only allowed in enter, world enter, field and system callbacks";

    // Null from another thread, before anything of the host is read: the tables belong to the main thread.
    static Table* TableOf(const ext_api* api) {
        Host* host = s_host;

        if (!host || !api || !OnMainThread()) {
            return nullptr;
        }

        for (Table* table : host->tables) {
            if (&table->api == api && !table->closing) {
                return table;
            }
        }

        return nullptr;
    }

    // The table of a call, or null: wrong thread, or nothing left behind the table, which notes it.
    static Table* Enter(const ext_api* api) {
        Table* table = TableOf(api);

        if (!table) {
            return nullptr;
        }

        if (table->removed || table->faulted) {
            table->lastError = ERROR_REMOVED;
            return nullptr;
        }

        return table;
    }

    static Table* EnterSetup(const ext_api* api) {
        Table* table = Enter(api);

        if (table && table->mode != MODE_NONE) {
            table->lastError = ERROR_IN_CALLBACK;
            return nullptr;
        }

        if (table && s_host->inSystems) {
            table->lastError = ERROR_IN_SYSTEM;
            return nullptr;
        }

        return table;
    }

    static bool Known(const Table* table, ecs_entity_t entity) {
        Host* host = s_host;

        if (!table->inWorld || !entity || (entity >> 48) || !ecs_is_alive(host->world, entity)) {
            return false;
        }

        const Life* life = static_cast<const Life*>(ecs_get_id(host->world, entity, host->lifeId));
        return life && (life->flags & LIFE_ANNOUNCED);
    }

    static bool KnownOrError(Table* table, ecs_entity_t entity) {
        if (Known(table, entity)) {
            return true;
        }

        table->lastError = ERROR_ENTITY;
        return false;
    }

    static void* ObjectOf(ecs_entity_t entity) {
        return static_cast<const Legacy*>(ecs_get_id(s_host->world, entity, s_host->legacyId))->object;
    }

    static const Component* OwnComponent(const Table* table, ecs_entity_t component) {
        for (const Component& own : table->components) {
            if (own.id == component) {
                return &own;
            }
        }

        return nullptr;
    }

    // The size of a component the table may read, 0 if it may not.
    static uint32_t ReadableSize(const Table* table, ecs_entity_t component) {
        Host* host = s_host;

        if (!component) {
            return 0;
        }

        if (component == host->guidId) {
            return sizeof(ext_guid);
        }

        if (component == host->kindId) {
            return sizeof(ext_kind);
        }

        if (component == host->transformId) {
            return sizeof(ext_transform);
        }

        // A copy is read by the tables that found its name.
        for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
            if (component == host->copyIds[copy]) {
                return (table->copies & (1u << copy)) ? CopySize(copy) : 0;
            }
        }

        const Component* own = OwnComponent(table, component);
        return own ? own->size : 0;
    }

    static bool ValidName(const char* name, size_t most, bool dots) {
        if (!name || !name[0]) {
            return false;
        }

        size_t length = 0;

        for (; name[length]; length++) {
            char c = name[length];
            bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || (dots && ((c >= 'A' && c <= 'Z') || c == '.'));

            if (!ok || length >= most) {
                return false;
            }
        }

        return true;
    }

    static void ZeroComponent(void* data, int32_t count, const ecs_type_info_t* info) {
        memset(data, 0, static_cast<size_t>(count) * static_cast<size_t>(info->size));
    }

    static ext_component ApiComponentRegister(const ext_api* api, const char* name, uint32_t size, uint32_t align, uint32_t kinds) {
        HostCode mark;
        Table* table = EnterSetup(api);

        if (!table) {
            return 0;
        }

        size_t prefix = strlen(table->name);

        if (!ValidName(name, 63, true) || strncmp(name, table->name, prefix) != 0 || name[prefix] != '.' || !name[prefix + 1]) {
            table->lastError = "a component name is your own name, a dot, then letters, digits, '_', '-' or '.': 63 characters at most";
            return 0;
        }

        if (size < 1 || size > 4096 || align < 1 || align > 16 || (align & (align - 1))) {
            table->lastError = "size is 1 to 4096, align a power of two up to 16";
            return 0;
        }

        if (kinds & ~ALL_KINDS) {
            table->lastError = "unknown kind";
            return 0;
        }

        for (const Component& own : table->components) {
            if (!strcmp(own.name, name)) {
                table->lastError = "a component of this name exists";
                return 0;
            }
        }

        Host* host = s_host;
        ecs_component_desc_t desc = {};
        desc.entity = ecs_new(host->world);
        desc.type.size = static_cast<ecs_size_t>(size);
        desc.type.alignment = static_cast<ecs_size_t>(align);
        desc.type.hooks.ctor = ZeroComponent;

        Component component = {};
        component.id = ecs_component_init(host->world, &desc);
        component.size = size;
        component.kinds = kinds;
        strcpy(component.name, name);

        if (!component.id) {
            table->lastError = "the component could not be made";
            return 0;
        }

        table->components.push_back(component);
        Registered(table);
        return component.id;
    }

    static ext_component ApiComponentFind(const ext_api* api, const char* name) {
        HostCode mark;
        Table* table = EnterSetup(api);

        if (!table) {
            return 0;
        }

        if (name) {
            if (!strcmp(name, "client.Guid.1")) {
                return s_host->guidId;
            }

            if (!strcmp(name, "client.Kind.1")) {
                return s_host->kindId;
            }

            if (!strcmp(name, "client.Transform.1")) {
                return s_host->transformId;
            }

            // Only this version of each: another number is another layout, which this client does not have.
            static const char* const copies[NUM_COPIES] = { "client.Auras.1", "client.Cast.1" };

            for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
                if (!strcmp(name, copies[copy])) {
                    if (!(table->copies & (1u << copy))) {
                        table->copies |= 1u << copy;
                        Registered(table);
                    }

                    return s_host->copyIds[copy];
                }
            }

            for (const Component& own : table->components) {
                if (!strcmp(own.name, name)) {
                    return own.id;
                }
            }
        }

        table->lastError = "no component of this name";
        return 0;
    }

    static ext_phase ApiPhase(const ext_api* api, const char* name) {
        HostCode mark;
        Table* table = EnterSetup(api);

        if (!table) {
            return 0;
        }

        for (uint32_t phase = 0; name && phase < NUM_PHASES; phase++) {
            if (!strcmp(name, s_phaseNames[phase])) {
                return phase + 1;
            }
        }

        table->lastError = "no phase of this name";
        return 0;
    }

    static int32_t ApiSystemCreate(const ext_api* api, const char* name, ext_phase phase, const ext_term* terms, uint32_t termCount, ext_system_fn fn, void* user) {
        HostCode mark;
        Table* table = EnterSetup(api);

        if (!table) {
            return EXT_ERR_STATE;
        }

        if (!ValidName(name, 63, true)) {
            table->lastError = "a system name is letters, digits, '_', '-' or '.': 63 characters at most";
            return EXT_ERR_ARGUMENT;
        }

        for (const System* system : table->systems) {
            if (!strcmp(system->name, name)) {
                table->lastError = "a system of this name exists";
                return EXT_ERR_ARGUMENT;
            }
        }

        if (phase < 1 || phase > NUM_PHASES || !terms || termCount < 1 || termCount > MAX_TERMS || !fn) {
            table->lastError = "a system needs a phase, 1 to 16 terms and a function";
            return EXT_ERR_ARGUMENT;
        }

        Host* host = s_host;
        ecs_system_desc_t desc = {};
        System* system = new System();
        bool plain = false;

        for (uint32_t i = 0; i < termCount; i++) {
            uint32_t access = terms[i].access;
            uint32_t size = ReadableSize(table, terms[i].component);
            int32_t error = EXT_OK;

            if (!size) {
                table->lastError = ERROR_COMPONENT;
                error = EXT_ERR_ACCESS;
            } else if (access > (EXT_WRITE | EXT_OPTIONAL) && access != EXT_NOT) {
                table->lastError = "a term is EXT_READ or EXT_WRITE, with or without EXT_OPTIONAL, or EXT_NOT alone";
                error = EXT_ERR_ARGUMENT;
            } else if ((access & EXT_WRITE) && !OwnComponent(table, terms[i].component)) {
                table->lastError = ERROR_NOT_YOURS;
                error = EXT_ERR_ACCESS;
            }

            if (error != EXT_OK) {
                delete system;
                return error;
            }

            desc.query.terms[i].id = terms[i].component;

            if (access == EXT_NOT) {
                desc.query.terms[i].oper = EcsNot;
                desc.query.terms[i].inout = EcsInOutNone;
            } else {
                desc.query.terms[i].oper = (access & EXT_OPTIONAL) ? EcsOptional : EcsAnd;
                desc.query.terms[i].inout = (access & EXT_WRITE) ? EcsInOut : EcsIn;
            }

            system->sizes[i] = size;
            system->readsTransform |= terms[i].component == host->transformId && access != EXT_NOT;

            for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
                if (terms[i].component == host->copyIds[copy] && access != EXT_NOT) {
                    system->readsCopies |= 1u << copy;
                }
            }
            plain |= !(access & (EXT_OPTIONAL | EXT_NOT));
        }

        if (!plain) {
            delete system;
            table->lastError = "a system needs one term without EXT_OPTIONAL and EXT_NOT";
            return EXT_ERR_ARGUMENT;
        }

        // Only what was announced is ever given to an extension.
        desc.query.terms[termCount].id = host->announcedId;
        desc.query.terms[termCount].inout = EcsInOutNone;
        desc.entity = ecs_new(host->world);
        desc.callback = RunRows;
        desc.ctx = system;

        system->table = table;
        system->fn = fn;
        system->user = user;
        system->phase = static_cast<uint32_t>(phase - 1);
        system->termCount = termCount;
        strcpy(system->name, name);
        system->id = ecs_system_init(host->world, &desc);

        if (!system->id) {
            ecs_delete(host->world, desc.entity);
            delete system;
            table->lastError = "the system could not be made";
            return EXT_ERR_ARGUMENT;
        }

        table->systems.push_back(system);
        Registered(table);
        return EXT_OK;
    }

    static int32_t ApiOnLife(const ext_api* api, uint32_t kinds, ext_life_fn fn, void* user) {
        HostCode mark;
        Table* table = EnterSetup(api);

        if (!table) {
            return EXT_ERR_STATE;
        }

        if (!fn || (kinds & ~ALL_KINDS)) {
            table->lastError = "on_life needs a function and known kinds";
            return EXT_ERR_ARGUMENT;
        }

        table->lifeWatches.push_back({ kinds, fn, user, false });
        Registered(table);
        return EXT_OK;
    }

    static int32_t ApiOnField(const ext_api* api, uint32_t kinds, uint32_t first, uint32_t count, ext_field_fn fn, void* user) {
        HostCode mark;
        Table* table = EnterSetup(api);

        if (!table) {
            return EXT_ERR_STATE;
        }

        if (!fn || !kinds || (kinds & ~ALL_KINDS) || !count || first >= MAX_FIELDS || count > MAX_FIELDS - first) {
            table->lastError = "on_field needs a function, known kinds and 1 word or more below 1326";
            return EXT_ERR_ARGUMENT;
        }

        table->fieldWatches.push_back({ kinds, first, count, fn, user, false });
        Registered(table);
        return EXT_OK;
    }

    static ext_entity ApiSelf(const ext_api* api) {
        HostCode mark;
        Table* table = Enter(api);
        return table && Known(table, s_host->self) ? s_host->self : 0;
    }

    static ext_entity ApiEntityOf(const ext_api* api, uint64_t guid) {
        HostCode mark;
        Table* table = Enter(api);

        if (!table || !guid || !s_host->client.find) {
            return 0;
        }

        ecs_entity_t entity = s_host->client.find(guid);
        return Known(table, entity) ? entity : 0;
    }

    static uint64_t ApiGuidOf(const ext_api* api, ext_entity entity) {
        HostCode mark;
        Table* table = Enter(api);

        if (!table || !KnownOrError(table, entity)) {
            return 0;
        }

        return static_cast<const ext_guid*>(ecs_get_id(s_host->world, entity, s_host->guidId))->guid;
    }

    static uint32_t ApiKindOf(const ext_api* api, ext_entity entity) {
        HostCode mark;
        Table* table = Enter(api);
        return table && KnownOrError(table, entity) ? KindOf(entity) : 0;
    }

    static int32_t ApiIsAlive(const ext_api* api, ext_entity entity) {
        HostCode mark;
        Table* table = Enter(api);
        return table && Known(table, entity) ? 1 : 0;
    }

    static const void* ApiGet(const ext_api* api, ext_entity entity, ext_component component) {
        HostCode mark;
        Table* table = Enter(api);

        if (!table || !KnownOrError(table, entity)) {
            return nullptr;
        }

        if (!ReadableSize(table, component)) {
            table->lastError = ERROR_COMPONENT;
            return nullptr;
        }

        Host* host = s_host;

        if (component == host->transformId) {
            // True at the moment of the call: computed again for this one entity. Not for one that went out of range:
            // what its place hangs on, a transport, may be gone, and the last value stays.
            ext_transform* transform = static_cast<ext_transform*>(ecs_get_mut_id(host->world, entity, component));
            const Life* life = static_cast<const Life*>(ecs_get_id(host->world, entity, host->lifeId));

            if (transform && host->client.transform && !(life->flags & LIFE_ABSENT)) {
                host->client.transform(ObjectOf(entity), transform);
            }

            return transform;
        }

        for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
            if (component == host->copyIds[copy]) {
                // True at the moment of the call, out of range too: the object is whole as long as its entity lives.
                void* value = ecs_get_mut_id(host->world, entity, component);

                if (value) {
                    CopyFill(copy, ObjectOf(entity), value);
                } else if (!(table->copiesCounted & (1u << copy))) {
                    table->lastError = "this copy was found inside a phase or a callback: it serves from the next frame";
                }

                return value;
            }
        }

        return ecs_get_id(host->world, entity, component);
    }

    static uint32_t ApiFieldCount(const ext_api* api, ext_entity entity) {
        HostCode mark;
        Table* table = Enter(api);
        return table && KnownOrError(table, entity) ? s_host->client.fieldCount(ObjectOf(entity)) : 0;
    }

    static uint32_t ApiFieldsCopy(const ext_api* api, ext_entity entity, uint32_t first, uint32_t count, uint32_t* out) {
        HostCode mark;
        Table* table = Enter(api);

        if (!table || !KnownOrError(table, entity)) {
            return 0;
        }

        if (!out) {
            table->lastError = "fields_copy needs a place to copy to";
            return 0;
        }

        void* object = ObjectOf(entity);
        uint32_t fieldCount = s_host->client.fieldCount(object);

        if (first >= fieldCount) {
            return 0;
        }

        count = std::min(count, fieldCount - first);
        memcpy(out, s_host->client.fields(object) + first, count * sizeof(uint32_t));
        return count;
    }

    static uint32_t ApiFieldU32(const ext_api* api, ext_entity entity, uint32_t field) {
        uint32_t value = 0;
        ApiFieldsCopy(api, entity, field, 1, &value);
        return value;
    }

    // The table and its component for a write, or null with the reason.
    static const Component* EnterWrite(const ext_api* api, ext_entity entity, ext_component component, Table** table, int32_t* error) {
        *table = Enter(api);
        *error = EXT_ERR_STATE;

        if (!*table) {
            return nullptr;
        }

        if ((*table)->mode != MODE_EVENT && (*table)->mode != MODE_SYSTEM) {
            (*table)->lastError = ERROR_NO_WRITE;
            return nullptr;
        }

        if (!KnownOrError(*table, entity)) {
            *error = EXT_ERR_ENTITY;
            return nullptr;
        }

        const Component* own = OwnComponent(*table, component);

        if (!own) {
            (*table)->lastError = ERROR_NOT_YOURS;
            *error = EXT_ERR_ACCESS;
        }

        return own;
    }

    static int32_t ApiSet(const ext_api* api, ext_entity entity, ext_component component, const void* value) {
        HostCode mark;
        Table* table;
        int32_t error;
        const Component* own = EnterWrite(api, entity, component, &table, &error);

        if (!own) {
            return error;
        }

        Host* host = s_host;
        uint8_t zeros[4096];

        if (!value) {
            memset(zeros, 0, own->size);
            value = zeros;
        }

        if (table->mode == MODE_SYSTEM) {
            // Delayed to the end of the system: the rows it walks may not move under it.
            ecs_set_id(host->stage, entity, component, own->size, value);
            table->pending.push_back({ entity, component });
        } else {
            ecs_set_id(host->world, entity, component, own->size, value);
        }

        return EXT_OK;
    }

    static void* ApiEdit(const ext_api* api, ext_entity entity, ext_component component) {
        HostCode mark;
        Table* table;
        int32_t error;

        if (!EnterWrite(api, entity, component, &table, &error)) {
            return nullptr;
        }

        for (const Pending& pending : table->pending) {
            if (pending.entity == entity && pending.component == component) {
                table->lastError = "this value was set or unset in this system and waits for its end";
                return nullptr;
            }
        }

        return ecs_get_mut_id(s_host->world, entity, component);
    }

    static int32_t ApiUnset(const ext_api* api, ext_entity entity, ext_component component) {
        HostCode mark;
        Table* table;
        int32_t error;

        if (!EnterWrite(api, entity, component, &table, &error)) {
            return error;
        }

        if (table->mode == MODE_SYSTEM) {
            ecs_remove_id(s_host->stage, entity, component);
            table->pending.push_back({ entity, component });
        } else {
            ecs_remove_id(s_host->world, entity, component);
        }

        return EXT_OK;
    }

    // From any thread: an extension may log from its own. The table is looked for by its address alone, under the lock
    // that every change of the list takes, so one that closes at the same moment is either still there or not found.
    // What the lock keeps whole for another thread: the list while a table comes or goes, the world while it ends, and
    // the function of the loader while it changes.
    static void ApiLog(const ext_api* api, int32_t level, const char* text) {
        HostCode mark;
        char name[32];
        LogFunc log = nullptr;

        {
            std::shared_lock<std::shared_mutex> lock(g_tablesLock);
            Host* host = s_host;
            Table* table = nullptr;

            if (host && api) {
                for (Table* each : host->tables) {
                    if (&each->api == api && !each->closing) {
                        table = each;
                        break;
                    }
                }
            }

            if (!table) {
                return;
            }

            if (!text) {
                // The last error belongs to the main thread.
                if (GetCurrentThreadId() == host->thread) {
                    table->lastError = "log needs a text";
                }

                return;
            }

            memcpy(name, table->name, sizeof(name));
            log = host->log;

            // Counted under the lock that read it: once the function is replaced, nobody else enters the old one.
            if (log) {
                s_logCalls++;
            }
        }

        // One line, copied.
        char line[512];
        size_t length = 0;

        for (; text[length] && length < sizeof(line) - 1; length++) {
            line[length] = text[length] == '\n' || text[length] == '\r' ? ' ' : text[length];
        }

        line[length] = 0;

        // Outside the lock: the function of the loader may close a table.
        if (log) {
            t_logCalls++;
            log(api, name, level, line);
            t_logCalls--;
            s_logCalls--;
        } else {
            ClientLog(name, level, line);
        }
    }

    static const char* ApiLastError(const ext_api* api) {
        HostCode mark;

        // Another thread cannot have its own last error: the one of the table belongs to the main thread.
        if (s_host && !OnMainThread()) {
            return ERROR_THREAD;
        }

        Table* table = TableOf(api);
        return table ? table->lastError : "not a table of this client";
    }

    static const void* ApiFindTable(const ext_api* api, const char* name, uint32_t version) {
        HostCode mark;
        Table* table = Enter(api);

        if (table) {
            table->lastError = "no table of this name and version";
        }

        return nullptr;
    }

    // ---- For the loader

    const ext_api* Open(const char* name) {
        Initialize();
        Host* host = s_host;

        if (!OnMainThread() || !ValidName(name, 31, false)) {
            return nullptr;
        }

        for (const Table* table : host->tables) {
            if (!table->closing && !strcmp(table->name, name)) {
                return nullptr;
            }
        }

        Table* table = new Table();
        strcpy(table->name, name);
        table->lastError = ERROR_NONE;

        ext_api& api = table->api;
        api.abi = EXT_ABI;
        api.struct_size = sizeof(ext_api);
        api.host = table;
        api.component_register = ApiComponentRegister;
        api.component_find = ApiComponentFind;
        api.phase = ApiPhase;
        api.system_create = ApiSystemCreate;
        api.on_life = ApiOnLife;
        api.on_field = ApiOnField;
        api.self = ApiSelf;
        api.entity_of = ApiEntityOf;
        api.guid_of = ApiGuidOf;
        api.kind_of = ApiKindOf;
        api.is_alive = ApiIsAlive;
        api.get = ApiGet;
        api.field_count = ApiFieldCount;
        api.field_u32 = ApiFieldU32;
        api.fields_copy = ApiFieldsCopy;
        api.set = ApiSet;
        api.edit = ApiEdit;
        api.unset = ApiUnset;
        api.log = ApiLog;
        api.last_error = ApiLastError;
        api.find_table = ApiFindTable;

        {
            std::unique_lock<std::shared_mutex> lock(g_tablesLock);
            host->tables.push_back(table);
        }

        RefreshWork();
        return &table->api;
    }

    void Close(const ext_api* api) {
        Host* host = s_host;
        Table* table = TableOf(api);

        if (!table) {
            return;
        }

        if (host->busy) {
            {
                std::unique_lock<std::shared_mutex> lock(g_tablesLock);
                table->closing = true;
            }

            RebuildWatches();
            g_phaseWork[PHASE_BEGIN_FRAME]++;
            return;
        }

        Remove(table);

        {
            std::unique_lock<std::shared_mutex> lock(g_tablesLock);
            Retire(table);
        }

        RebuildWatches();
        RefreshWork();
    }

    bool IsRunning(const ext_api* api) {
        const Table* table = TableOf(api);
        return table && !table->Stopped();
    }

    void SetCall(CallFunc call) {
        Initialize();
        s_host->call = call;
    }

    void SetLog(LogFunc log) {
        Initialize();
        std::unique_lock<std::shared_mutex> lock(g_tablesLock);
        s_host->log = log;
    }

    bool LogCallsEnd(uint32_t milliseconds) {
        ULONGLONG end = GetTickCount64() + milliseconds;

        // A call of this very thread, when the log function is what led here, is not waited for.
        while (s_logCalls.load() > t_logCalls) {
            if (GetTickCount64() >= end) {
                return false;
            }

            Sleep(1);
        }

        return true;
    }

    void SetFrame(FrameFunc frame) {
        Initialize();
        s_host->frame = frame;
        RefreshWork();
    }
}
