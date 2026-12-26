#include "game/ecs/Host.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <windows.h>

namespace Ecs {
    Host* s_host;
    uint32_t g_fieldWatches;
    uint32_t g_phaseWork[NUM_PHASES];
    std::shared_mutex g_tablesLock;
    // One line of the client's log at a time, whatever the thread.
    static std::mutex s_logLock;

    bool OnMainThread() {
        return s_host && GetCurrentThreadId() == s_host->thread;
    }

    Life* LifeOf(ecs_entity_t entity) {
        return static_cast<Life*>(ecs_get_mut_id(s_host->world, entity, s_host->lifeId));
    }

    uint32_t KindOf(ecs_entity_t entity) {
        const ext_kind* kind = static_cast<const ext_kind*>(ecs_get_id(s_host->world, entity, s_host->kindId));
        return kind ? kind->kind : 0;
    }

    void ClientLog(const char* name, int32_t level, const char* text) {
        std::shared_lock<std::shared_mutex> world(g_tablesLock);
        std::lock_guard<std::mutex> lock(s_logLock);

        if (s_host && s_host->client.log) {
            s_host->client.log(name, level, text);
        }
    }

    void HostLog(int32_t level, const char* text) {
        ClientLog(nullptr, level, text);
    }

    // What each phase has to do, for the test of RunPhase.
    void RefreshWork() {
        Host* host = s_host;

        for (uint32_t phase = 0; phase < NUM_PHASES; phase++) {
            g_phaseWork[phase] = static_cast<uint32_t>(host->phaseSystems[phase].size());
        }

        if (host->frame) {
            g_phaseWork[PHASE_BEGIN_FRAME]++;
        }

        for (const Table* table : host->tables) {
            if (table->closing || (table->faulted && !table->removed) || table->setupWaits) {
                g_phaseWork[PHASE_BEGIN_FRAME]++;
            }

            if (host->worldPresent && !table->inWorld && !table->Stopped()) {
                g_phaseWork[PHASE_AFTER_NETWORK]++;
            }
        }

        g_phaseWork[PHASE_AFTER_NETWORK] += static_cast<uint32_t>(host->changed.size() + host->notes.size());

        // A copy that a system of any phase reads is written at the end of the network poll.
        if (host->worldPresent) {
            for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
                g_phaseWork[PHASE_AFTER_NETWORK] += host->copyReaders[copy];
            }
        }
    }

    static FatalFunc s_fatal;

    void SetFatal(FatalFunc fatal) {
        s_fatal = fatal;
    }

#ifdef FLECS_LOG
    // What flecs has to say, in the builds that keep its assertions. A failed assertion comes here with its text, its
    // file and its line, then flecs asks for the end of the process.
    static void FlecsLog(int32_t level, const char* file, int32_t line, const char* text) {
        if (level <= -4) {
            if (s_fatal) {
                s_fatal(file ? file : "flecs", line, text);
            } else {
                fprintf(stderr, "flecs: %s:%d: %s\n", file ? file : "?", line, text);
                fflush(stderr);
            }
        } else if (level <= -2) {
            char message[600];
            snprintf(message, sizeof(message), "flecs: %s (%s:%d)", text, file ? file : "?", line);
            HostLog(level == -2 ? 1 : 2, message);
        }
    }

    static void FlecsAbort() {
        abort();
    }
#endif

    static ecs_entity_t NewComponent(ecs_world_t* world, uint32_t size, uint32_t align) {
        ecs_component_desc_t desc = {};
        desc.entity = ecs_new_low_id(world);
        desc.type.size = static_cast<ecs_size_t>(size);
        desc.type.alignment = static_cast<ecs_size_t>(align);
        return ecs_component_init(world, &desc);
    }

    // The entity loses its box: it dies, or the world ends. Only the memory goes; the table is locked meanwhile.
    static void FreeBoxes(ecs_iter_t* it, uint32_t box) {
        BoxSlot* slots = static_cast<BoxSlot*>(ecs_field_w_size(it, sizeof(BoxSlot), 0));

        for (int32_t i = 0; i < it->count; i++) {
            if (slots[i].data) {
                if (s_host->client.freeBox) {
                    s_host->client.freeBox(box, slots[i].data);
                }

                slots[i].data = nullptr;
                s_host->boxCounts[box]--;
            }
        }
    }

    // The hook of one kind of box.
    template <uint32_t BOX>
    static void FreeBoxesOf(ecs_iter_t* it) {
        FreeBoxes(it, BOX);
    }

    // The kinds of object, by their number: 0 to 7.
    static bool IsUnit(uint32_t typeId) {
        return typeId == 3 || typeId == 4;
    }

    static bool IsBag(uint32_t typeId) {
        return typeId == 2;
    }

    static bool IsItem(uint32_t typeId) {
        return typeId == 1 || IsBag(typeId);
    }

    // Whether the objects of this kind have a place for this kind of box.
    static bool HasBox(uint32_t typeId, uint32_t box) {
        switch (box) {
            case BOX_FADE:
                return true;
            case BOX_ITEM:
                return IsItem(typeId);
            case BOX_BAG:
                return IsBag(typeId);
            case BOX_DYNAMIC_OBJECT:
                return typeId == 6;
            case BOX_CORPSE:
                return typeId == 7;
            case BOX_GAME_OBJECT:
                return typeId == 5;
            default:
                return IsUnit(typeId);
        }
    }

    void Initialize() {
        if (s_host) {
            return;
        }

#ifdef FLECS_LOG
        ecs_os_set_api_defaults();
        ecs_os_api_t api = ecs_os_get_api();
        api.log_ = FlecsLog;
        api.abort_ = FlecsAbort;
        ecs_os_set_api(&api);
        ecs_log_enable_colors(false);
#endif

        Host* host = new Host();
        host->thread = GetCurrentThreadId();
        host->world = ecs_init();
        ecs_world_t* world = host->world;

        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        host->clockFrequency = frequency.QuadPart;

        host->guidId = NewComponent(world, sizeof(ext_guid), alignof(ext_guid));
        host->kindId = NewComponent(world, sizeof(ext_kind), alignof(ext_kind));
        host->transformId = NewComponent(world, sizeof(ext_transform), alignof(ext_transform));
        host->legacyId = NewComponent(world, sizeof(Legacy), alignof(Legacy));
        host->lifeId = NewComponent(world, sizeof(Life), alignof(Life));
        host->modelId = NewComponent(world, sizeof(ModelCopy), alignof(ModelCopy));
        host->announcedId = ecs_new_low_id(world);

        static const ecs_iter_action_t freeBox[NUM_BOXES] = { FreeBoxesOf<BOX_AURAS>, FreeBoxesOf<BOX_CAST>, FreeBoxesOf<BOX_NAME_PLATE>, FreeBoxesOf<BOX_THREAT>, FreeBoxesOf<BOX_COMBAT_ROUND>, FreeBoxesOf<BOX_SOUND>, FreeBoxesOf<BOX_VEHICLE>, FreeBoxesOf<BOX_PASSENGER>, FreeBoxesOf<BOX_EFFECTS>,
            FreeBoxesOf<BOX_TINT>, FreeBoxesOf<BOX_MOUNT>, FreeBoxesOf<BOX_APPEARANCE>, FreeBoxesOf<BOX_FADE>, FreeBoxesOf<BOX_FACING>, FreeBoxesOf<BOX_MOVEMENT>, FreeBoxesOf<BOX_NEWER_VISUALS>, FreeBoxesOf<BOX_UNIT>, FreeBoxesOf<BOX_PLAYER>, FreeBoxesOf<BOX_ITEM>, FreeBoxesOf<BOX_BAG>, FreeBoxesOf<BOX_DYNAMIC_OBJECT>, FreeBoxesOf<BOX_CORPSE>, FreeBoxesOf<BOX_GAME_OBJECT> };

        for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
            host->copyIds[copy] = NewComponent(world, CopySize(copy), 8);
        }

        for (uint32_t box = 0; box < NUM_BOXES; box++) {
            host->boxIds[box] = NewComponent(world, sizeof(BoxSlot), alignof(BoxSlot));
            ecs_type_hooks_t hooks = {};
            hooks.on_remove = freeBox[box];
            ecs_set_hooks_id(world, host->boxIds[box], &hooks);
        }

        // One table for each kind of object: an entity is born with all its components, in one move. Items and
        // containers have no place in the world.
        for (uint32_t typeId = 0; typeId < NUM_TYPES; typeId++) {
            ecs_table_t* table = ecs_table_add_id(world, nullptr, host->guidId);
            table = ecs_table_add_id(world, table, host->kindId);
            table = ecs_table_add_id(world, table, host->legacyId);
            table = ecs_table_add_id(world, table, host->lifeId);
            table = ecs_table_add_id(world, table, host->modelId);

            if (!IsItem(typeId)) {
                table = ecs_table_add_id(world, table, host->transformId);
            }

            for (uint32_t box = 0; box < NUM_BOXES; box++) {
                if (HasBox(typeId, box)) {
                    table = ecs_table_add_id(world, table, host->boxIds[box]);
                }
            }

            host->birthTables[typeId] = table;
        }

        ecs_query_desc_t query = {};
        query.terms[0].id = host->transformId;
        query.terms[0].inout = EcsInOut;
        query.terms[1].id = host->legacyId;
        query.terms[1].inout = EcsIn;
        query.terms[2].id = host->announcedId;
        query.terms[2].inout = EcsInOutNone;
        host->transformQuery = ecs_query_init(world, &query);

        for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
            query.terms[0].id = host->copyIds[copy];
            host->copyQueries[copy] = ecs_query_init(world, &query);
        }

        std::unique_lock<std::shared_mutex> lock(g_tablesLock);
        s_host = host;
    }

    void SetClient(const Client& client) {
        Initialize();
        std::lock_guard<std::mutex> lock(s_logLock);
        s_host->client = client;
    }

    void Shutdown() {
        Host* host = s_host;

        if (!host) {
            return;
        }

        {
            // A thread of an extension that still logs finds no table from here on.
            std::unique_lock<std::shared_mutex> lock(g_tablesLock);
            TablesShutdown();
        }

        ecs_query_fini(host->transformQuery);

        for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
            ecs_query_fini(host->copyQueries[copy]);
        }
        ecs_fini(host->world);

        {
            std::unique_lock<std::shared_mutex> lock(g_tablesLock);
            s_host = nullptr;
        }

        delete host;
        g_fieldWatches = 0;
        memset(g_phaseWork, 0, sizeof(g_phaseWork));
    }

    // ---- Objects

    static void List(ecs_entity_t entity, Life* life) {
        if (!(life->flags & LIFE_LISTED)) {
            life->flags |= LIFE_LISTED;
            s_host->changed.push_back(entity);
            g_phaseWork[PHASE_AFTER_NETWORK]++;
        }
    }

    uint64_t ObjectBorn(void* object, uint64_t guid, uint32_t typeId, bool self) {
        Host* host = s_host;

        if (!host || typeId >= NUM_TYPES || host->inSystems) {
            return 0;
        }

        ecs_world_t* world = host->world;
        ecs_entity_t entity = ecs_new_w_table(world, host->birthTables[typeId]);

        static_cast<ext_guid*>(ecs_get_mut_id(world, entity, host->guidId))->guid = guid;
        ext_kind* kind = static_cast<ext_kind*>(ecs_get_mut_id(world, entity, host->kindId));
        kind->kind = 1u << typeId;
        kind->flags = self ? EXT_KIND_FLAG_SELF : 0;
        static_cast<Legacy*>(ecs_get_mut_id(world, entity, host->legacyId))->object = object;
        static_cast<ModelCopy*>(ecs_get_mut_id(world, entity, host->modelId))->model = nullptr;

        if (!IsItem(typeId)) {
            memset(ecs_get_mut_id(world, entity, host->transformId), 0, sizeof(ext_transform));
        }

        for (uint32_t box = 0; box < NUM_BOXES; box++) {
            if (HasBox(typeId, box)) {
                static_cast<BoxSlot*>(ecs_get_mut_id(world, entity, host->boxIds[box]))->data = nullptr;
            }
        }

        if (IsUnit(typeId)) {
            // The object is not whole yet: its copies start empty.
            for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
                if (host->copyUsers[copy]) {
                    ecs_add_id(world, entity, host->copyIds[copy]);
                    memset(ecs_get_mut_id(world, entity, host->copyIds[copy]), 0, CopySize(copy));
                }
            }
        }

        Life* life = LifeOf(entity);
        life->flags = 0;
        life->slot = 0;
        List(entity, life);

        if (self) {
            host->self = entity;
        }

        host->objectCount++;
        return entity;
    }

    void ObjectAbsent(uint64_t entity) {
        Host* host = s_host;

        if (!host || !entity || host->inSystems) {
            return;
        }

        Life* life = LifeOf(entity);

        if (life && !(life->flags & LIFE_ABSENT)) {
            life->flags |= LIFE_ABSENT;
            List(entity, life);
            ecs_add_id(host->world, entity, EcsDisabled);
        }
    }

    void ObjectReturned(uint64_t entity) {
        Host* host = s_host;

        if (!host || !entity || host->inSystems) {
            return;
        }

        Life* life = LifeOf(entity);

        if (life && (life->flags & LIFE_ABSENT)) {
            life->flags &= ~LIFE_ABSENT;
            List(entity, life);
            ecs_remove_id(host->world, entity, EcsDisabled);
        }
    }

    // Takes an entity out of the announced ones. Its tag and the components of extensions stay: the caller removes
    // them, or the entity.
    static void Forget(ecs_entity_t entity, Life* life) {
        Host* host = s_host;
        ecs_entity_t last = host->announced.back();

        host->announced[life->slot] = last;
        host->announced.pop_back();

        if (last != entity) {
            LifeOf(last)->slot = life->slot;
        }

        life->flags &= ~LIFE_ANNOUNCED;
    }

    void ObjectDying(uint64_t entity) {
        Host* host = s_host;

        if (!host || !entity || host->inSystems) {
            return;
        }

        Life* life = LifeOf(entity);

        if (!life || !(life->flags & LIFE_ANNOUNCED)) {
            return;
        }

        host->busy++;

        for (size_t i = 0; i < host->tables.size(); i++) {
            if (host->tables[i]->inWorld) {
                SendLife(host->tables[i], EXT_LIFE_LEAVE, &entity, 1);
            }
        }

        host->busy--;
        Forget(entity, LifeOf(entity));
    }

    void ObjectDead(uint64_t entity) {
        Host* host = s_host;

        if (!host || !entity || host->inSystems) {
            return;
        }

        Life* life = LifeOf(entity);

        if (!life) {
            return;
        }

        if (life->flags & LIFE_ANNOUNCED) {
            Forget(entity, life);
        }

        if (host->self == entity) {
            host->self = 0;
        }

        ecs_delete(host->world, entity);
        host->objectCount--;
    }

    uint32_t ObjectCount() {
        return s_host ? s_host->objectCount : 0;
    }

    // ---- Copies of client data for extensions

    uint32_t CopySize(uint32_t copy) {
        return copy == COPY_AURAS ? sizeof(ext_auras) : sizeof(ext_cast);
    }

    // One more table uses the copy. The first one puts it, empty, on every unit and player, here or out of range.
    void CopyUse(uint32_t copy) {
        Host* host = s_host;

        if (host->copyUsers[copy]++) {
            return;
        }

        host->batch.clear();
        ecs_iter_t it = ecs_each_id(host->world, host->boxIds[0]);

        while (ecs_each_next(&it)) {
            host->batch.insert(host->batch.end(), it.entities, it.entities + it.count);
        }

        for (ecs_entity_t entity : host->batch) {
            ecs_add_id(host->world, entity, host->copyIds[copy]);
            memset(ecs_get_mut_id(host->world, entity, host->copyIds[copy]), 0, CopySize(copy));
        }

        host->batch.clear();
    }

    // The last table that used the copy takes it off every entity.
    void CopyDrop(uint32_t copy) {
        Host* host = s_host;

        if (!--host->copyUsers[copy]) {
            ecs_remove_all(host->world, host->copyIds[copy]);
        }
    }

    // Writes the copy of one object from what the client holds now.
    void CopyFill(uint32_t copy, void* object, void* out) {
        const Client& client = s_host->client;
        uint32_t now = client.now ? client.now() : 0;

        if (copy == COPY_AURAS) {
            ext_auras* auras = static_cast<ext_auras*>(out);
            uint32_t total = client.auras ? client.auras(object, auras->aura, EXT_AURAS_MOST) : 0;
            auras->count = total < EXT_AURAS_MOST ? total : EXT_AURAS_MOST;
            auras->total = total;
            auras->now_ms = now;
            auras->reserved = 0;
        } else {
            ext_cast* cast = static_cast<ext_cast*>(out);

            if (client.cast) {
                client.cast(object, cast);
            } else {
                memset(cast, 0, sizeof(*cast));
            }

            cast->now_ms = now;
            cast->reserved = 0;
        }
    }

    // The copy of every announced unit and player, written once for all the systems that read it: at the end of each
    // network poll while a system reads it, and when its first reader starts.
    void PublishCopy(uint32_t copy) {
        Host* host = s_host;
        ecs_iter_t it = ecs_query_iter(host->world, host->copyQueries[copy]);
        size_t size = CopySize(copy);

        while (ecs_query_next(&it)) {
            uint8_t* copies = static_cast<uint8_t*>(ecs_field_w_size(&it, size, 0));
            const Legacy* objects = static_cast<const Legacy*>(ecs_field_w_size(&it, sizeof(Legacy), 1));

            for (int32_t i = 0; i < it.count; i++) {
                CopyFill(copy, objects[i].object, copies + size * static_cast<size_t>(i));
            }
        }
    }

    // ---- Boxes

    static BoxSlot* SlotOf(uint64_t entity, Box box) {
        Host* host = s_host;

        if (!host || !entity || box >= NUM_BOXES || !ecs_is_alive(host->world, entity)) {
            return nullptr;
        }

        return static_cast<BoxSlot*>(ecs_get_mut_id(host->world, entity, host->boxIds[box]));
    }

    bool BoxAttach(uint64_t entity, Box box, void* data) {
        BoxSlot* slot = SlotOf(entity, box);

        if (!slot || !data) {
            return false;
        }

        if (slot->data) {
            // Writing over it would lose the first one for good.
            HostLog(2, "a box is attached to an entity that has one already: refused");
            return false;
        }

        slot->data = data;
        s_host->boxCounts[box]++;
        return true;
    }

    void BoxRelease(uint64_t entity, Box box) {
        BoxSlot* slot = SlotOf(entity, box);

        if (slot && slot->data) {
            void* data = slot->data;
            slot->data = nullptr;
            s_host->boxCounts[box]--;

            if (s_host->client.freeBox) {
                s_host->client.freeBox(box, data);
            }
        }
    }

    void* BoxOf(uint64_t entity, Box box) {
        const BoxSlot* slot = SlotOf(entity, box);
        return slot ? slot->data : nullptr;
    }

    uint32_t BoxCount(Box box) {
        return s_host && box < NUM_BOXES ? s_host->boxCounts[box] : 0;
    }

    // ---- The model of an object in the world

    void ModelSet(uint64_t entity, void* model) {
        Host* host = s_host;

        if (host && entity && ecs_is_alive(host->world, entity)) {
            static_cast<ModelCopy*>(ecs_get_mut_id(host->world, entity, host->modelId))->model = model;
        }
    }

    void* ModelOf(uint64_t entity) {
        Host* host = s_host;

        if (!host || !entity || !ecs_is_alive(host->world, entity)) {
            return nullptr;
        }

        return static_cast<const ModelCopy*>(ecs_get_id(host->world, entity, host->modelId))->model;
    }

    const ext_transform* TransformOf(uint64_t entity) {
        Host* host = s_host;

        if (!host || !entity || !ecs_is_alive(host->world, entity)) {
            return nullptr;
        }

        return static_cast<const ext_transform*>(ecs_get_id(host->world, entity, host->transformId));
    }

    // ---- The world of the game

    void WorldEnter(uint32_t mapId) {
        Host* host = s_host;

        if (!host) {
            return;
        }

        host->worldPresent = true;
        host->mapId = mapId;
        memset(host->lastRun, 0, sizeof(host->lastRun));
        RefreshWork();
    }

    static void Unannounce(ecs_entity_t entity) {
        Host* host = s_host;

        Forget(entity, LifeOf(entity));
        DetachComponents(entity);
        ecs_remove_id(host->world, entity, host->announcedId);
    }

    void WorldLeave() {
        Host* host = s_host;

        if (!host || !host->worldPresent || host->inSystems) {
            return;
        }

        host->busy++;

        for (size_t i = 0; i < host->tables.size(); i++) {
            Table* table = host->tables[i];

            if (table->inWorld) {
                SendLife(table, EXT_LIFE_LEAVE, host->announced.data(), static_cast<uint32_t>(host->announced.size()));
                SendLife(table, EXT_LIFE_WORLD_LEAVE, nullptr, 0);
                table->inWorld = false;
            }
        }

        while (!host->announced.empty()) {
            Unannounce(host->announced.back());
        }

        for (ecs_entity_t entity : host->changed) {
            if (ecs_is_alive(host->world, entity)) {
                LifeOf(entity)->flags &= ~LIFE_LISTED;
            }
        }

        host->changed.clear();
        host->notes.clear();
        host->worldPresent = false;
        host->busy--;
        RefreshWork();
    }

    bool WorldPresent() {
        return s_host && s_host->worldPresent;
    }

    // ---- Fields

    const uint8_t* WatchedFieldsOf(uint64_t entity) {
        Host* host = s_host;

        if (!host || !entity) {
            return nullptr;
        }

        const Life* life = LifeOf(entity);

        if (!life || !(life->flags & LIFE_ANNOUNCED)) {
            return nullptr;
        }

        uint32_t typeId = static_cast<uint32_t>(__builtin_ctz(KindOf(entity) | (1u << NUM_TYPES)));
        return typeId < NUM_TYPES && host->typeWatched[typeId] ? host->watchBits[typeId] : nullptr;
    }

    void NoteField(uint64_t entity, uint32_t field, uint32_t before) {
        s_host->notes.push_back({ entity, field, before });
        g_phaseWork[PHASE_AFTER_NETWORK]++;
    }

    // ---- The frame

    // Compares what extensions know with the present: who left, who came.
    static void GiveOutLives() {
        Host* host = s_host;
        ecs_world_t* world = host->world;

        host->leaving.clear();
        host->entered.clear();
        host->waiting.clear();

        for (ecs_entity_t entity : host->changed) {
            if (!ecs_is_alive(world, entity)) {
                continue;
            }

            Life* life = LifeOf(entity);
            life->flags &= ~LIFE_LISTED;
            bool absent = (life->flags & LIFE_ABSENT) != 0;
            void* object = static_cast<const Legacy*>(ecs_get_id(world, entity, host->legacyId))->object;
            bool present = !absent && host->client.ready && host->client.ready(object);

            if (life->flags & LIFE_ANNOUNCED) {
                if (!present) {
                    host->leaving.push_back(entity);

                    if (!absent) {
                        // Here, but not complete any more: it leaves, and is looked at again until it is.
                        life->flags |= LIFE_LISTED;
                        host->waiting.push_back(entity);
                    }
                }
            } else if (present) {
                host->entered.push_back(entity);
            } else if (!absent) {
                // Not complete yet: looked at again in the next frame.
                life->flags |= LIFE_LISTED;
                host->waiting.push_back(entity);
            }
        }

        host->changed.swap(host->waiting);

        if (!host->leaving.empty()) {
            for (size_t i = 0; i < host->tables.size(); i++) {
                if (host->tables[i]->inWorld) {
                    SendLife(host->tables[i], EXT_LIFE_LEAVE, host->leaving.data(), static_cast<uint32_t>(host->leaving.size()));
                }
            }

            for (ecs_entity_t entity : host->leaving) {
                Unannounce(entity);
            }
        }

        for (ecs_entity_t entity : host->entered) {
            ecs_add_id(world, entity, host->announcedId);
            Life* life = LifeOf(entity);
            life->flags |= LIFE_ANNOUNCED;
            life->slot = static_cast<uint32_t>(host->announced.size());
            host->announced.push_back(entity);

            // Its place, once: the value that stays when nothing reads it again before it goes out of range.
            ext_transform* transform = static_cast<ext_transform*>(ecs_get_mut_id(world, entity, host->transformId));

            if (transform && host->client.transform) {
                host->client.transform(static_cast<const Legacy*>(ecs_get_id(world, entity, host->legacyId))->object, transform);
            }
        }

        for (size_t i = 0; i < host->tables.size(); i++) {
            Table* table = host->tables[i];

            if (table->Stopped()) {
                continue;
            }

            const std::vector<ecs_entity_t>& entities = table->inWorld ? host->entered : host->announced;
            table->entered = !table->inWorld;

            if (!table->inWorld) {
                table->inWorld = true;
                SendLife(table, EXT_LIFE_WORLD_ENTER, nullptr, 0);
            }

            for (ecs_entity_t entity : entities) {
                AttachComponents(table, entity, KindOf(entity));
            }

            SendLife(table, EXT_LIFE_ENTER, entities.data(), static_cast<uint32_t>(entities.size()));
        }
    }

    // One record for each word a packet changed since the last frame, with its first old value.
    static void GiveOutFields() {
        Host* host = s_host;

        if (host->notes.empty()) {
            return;
        }

        std::stable_sort(host->notes.begin(), host->notes.end(), [](const FieldNote& a, const FieldNote& b) {
            return a.entity != b.entity ? a.entity < b.entity : a.field < b.field;
        });

        host->changes.clear();
        ecs_entity_t entity = 0;
        const uint32_t* fields = nullptr;
        uint32_t fieldCount = 0;
        uint32_t lastField = 0;

        for (const FieldNote& note : host->notes) {
            if (note.entity != entity) {
                entity = note.entity;
                fields = nullptr;
                fieldCount = 0;

                if (ecs_is_alive(host->world, entity) && (LifeOf(entity)->flags & LIFE_ANNOUNCED)) {
                    void* object = static_cast<const Legacy*>(ecs_get_id(host->world, entity, host->legacyId))->object;
                    fields = host->client.fields(object);
                    fieldCount = host->client.fieldCount(object);
                }
            } else if (note.field == lastField) {
                continue;
            }

            lastField = note.field;

            if (fields && note.field < fieldCount && fields[note.field] != note.before) {
                host->changes.push_back({ entity, note.field, note.before, fields[note.field], 0 });
            }
        }

        host->notes.clear();

        if (host->changes.empty()) {
            return;
        }

        for (size_t i = 0; i < host->tables.size(); i++) {
            Table* table = host->tables[i];

            if (table->inWorld && !table->entered) {
                SendFields(table, host->changes);
            }
        }
    }

    // The place of every announced entity: those in range that are complete.
    void PublishTransforms() {
        Host* host = s_host;

        if (!host || !host->worldPresent || !host->client.transform || host->inSystems || !OnMainThread()) {
            return;
        }

        ecs_iter_t it = ecs_query_iter(host->world, host->transformQuery);

        while (ecs_query_next(&it)) {
            ext_transform* transforms = static_cast<ext_transform*>(ecs_field_w_size(&it, sizeof(ext_transform), 0));
            const Legacy* objects = static_cast<const Legacy*>(ecs_field_w_size(&it, sizeof(Legacy), 1));

            for (int32_t i = 0; i < it.count; i++) {
                host->client.transform(objects[i].object, &transforms[i]);
            }
        }
    }

    void RunPhaseWork(Phase phase) {
        Host* host = s_host;

        if (!host || phase >= NUM_PHASES || !OnMainThread() || host->busy) {
            return;
        }

        if (phase == PHASE_BEGIN_FRAME) {
            TablesBeginFrame();

            if (host->frame) {
                host->frame();
            }
        }

        if (!host->worldPresent) {
            RefreshWork();
            return;
        }

        host->busy++;

        if (phase == PHASE_AFTER_NETWORK) {
            GiveOutLives();
            GiveOutFields();

            for (uint32_t copy = 0; copy < NUM_COPIES; copy++) {
                if (host->copyReaders[copy]) {
                    PublishCopy(copy);
                }
            }
        }

        if (!host->phaseSystems[phase].empty()) {
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            float delta = host->lastRun[phase] ? static_cast<float>(static_cast<double>(now.QuadPart - host->lastRun[phase]) / static_cast<double>(host->clockFrequency)) : 0.0f;
            host->lastRun[phase] = now.QuadPart;

            if (host->transformReaders[phase] && host->client.transform) {
                PublishTransforms();
            }

            RunSystems(phase, delta);
        } else {
            host->lastRun[phase] = 0;
        }

        host->busy--;
        RefreshWork();
    }
}
