#pragma once

#include <cstdint>
#include "game/ecs/ext_api.h"
#include "game/ecs/ext_host_api.h"

/**
 * The world of entities of the client, and the host of the extension tables (ext_api.h).
 *
 * Each object of the object manager has one entity, from its constructor to its destructor. The frame stays the
 * client's: it names seven points, and the systems of a point run there. The library behind is not visible from here,
 * and this library knows nothing of the game classes: the client gives it a few functions to read an object.
 *
 * Everything here belongs to the main thread, the one that made the world.
 */
namespace Ecs {
    enum Phase : uint32_t {
        PHASE_BEGIN_FRAME,    // start of the network poll: tables are removed, what they registered starts
        PHASE_AFTER_NETWORK,  // end of the network poll: lives and field changes are given out, then systems
        PHASE_AFTER_MOVE,     // units and transports moved
        PHASE_BEFORE_CAMERA,  // world update, before passengers and camera
        PHASE_UPDATE,         // end of the world update
        PHASE_AFTER_ENTITIES, // the visible set is decided
        PHASE_AFTER_ANIMATE,  // bones and name plates are final
        NUM_PHASES
    };

    /** What the host asks the client about an object; `object` is the pointer given to ObjectBorn. */
    struct Client {
        /** Complete: its fields and its place can be read, and it may be announced. */
        bool (*ready)(void* object);
        uint32_t (*fieldCount)(void* object);
        const uint32_t* (*fields)(void* object);
        void (*transform)(void* object, ext_transform* out);
        /** The entity of a present object, 0 if the client does not know the GUID. */
        uint64_t (*find)(uint64_t guid);
        /** A line of the host or of an extension; `name` is null for the host. */
        void (*log)(const char* name, int32_t level, const char* text);
        /** The millisecond clock that the times of auras and casts are counted on. */
        uint32_t (*now)();
        /**
         * The aura slots of a unit or a player that hold a spell, in the order of the slots: writes the first `most`
         * of them and returns how many there are.
         */
        uint32_t (*auras)(void* object, ext_aura* out, uint32_t most);
        /** The cast and the channel a unit or a player shows; now_ms and reserved are not its to fill. */
        void (*cast)(void* object, ext_cast* out);
        /** Gives back the memory of a box, and nothing else: no object, no entity may be touched from here. */
        void (*freeBox)(uint32_t box, void* data);
    };

    /**
     * A box: memory of the client that hangs on the entity of an object. Which objects have a place for it goes by its
     * kind: every object, items and bags, bags alone, and for the others units and players. The object keeps a plain
     * pointer to it and reads it without asking here; the entity owns it and gives it back through Client::freeBox when
     * the box is released or when the entity dies, after the destructors of the object.
     */
    enum Box : uint32_t {
        BOX_AURAS,      // the aura slots of a unit and what is sorted from them
        BOX_CAST,       // the cast and the channel a unit shows
        BOX_NAME_PLATE, // what a unit keeps for its name plate
        BOX_THREAT,     // who a unit holds a grudge against, and whom it attacks
        BOX_COMBAT_ROUND, // the last round of a unit that attacks, until its end
        BOX_SOUND,      // the sounds a unit holds a handle on
        BOX_VEHICLE,    // what a unit is as a vehicle: its seats and who sits there
        BOX_PASSENGER,  // what a unit is as a passenger, from its way in to the end of its way out
        BOX_EFFECTS,    // the effects and the missiles a unit holds
        BOX_TINT,       // the colour a unit flashes with, until the flash is over
        BOX_MOUNT,      // what a unit keeps of its mount, until it is on foot again
        BOX_APPEARANCE, // the records of the display of a unit, its parts and its weapons: every unit has one, from its birth
        BOX_FADE,       // how opaque an object is and where its fade goes: every object has one, from its birth
        BOX_FACING,     // the way a unit is shown to face, which follows the way it faces: every unit has one, from its birth
        BOX_MOVEMENT,   // how a unit moves: where it is, its flags, its speeds, its path and its queue; every unit has one, from its birth
        BOX_NEWER_VISUALS, // what the newer spell visuals of a unit have still to do
        BOX_UNIT,       // what the client keeps of a unit beside its fields: every unit that is no player has one, from its birth
        BOX_PLAYER,     // what the client keeps of a player, as a unit and as a player: every player has one, from its birth
        BOX_ITEM,       // what the client keeps of an item, a bag being one: every item has one, from its birth
        BOX_BAG,        // the slots of a bag: every bag has one, from its birth
        BOX_DYNAMIC_OBJECT, // what the client keeps of what a spell leaves on the ground: every dynamic object has one, from its birth
        BOX_CORPSE,     // what the client keeps of a corpse: every corpse has one, from its birth
        BOX_GAME_OBJECT, // what the client keeps of a game object: every game object has one, from its birth
        NUM_BOXES
    };

    /**
     * Makes the world and the client.* components. Needs nothing but the allocator; Open does it by itself when it comes
     * first.
     */
    void Initialize();
    void SetClient(const Client& client);
    /**
     * Where a failed assertion of the library behind goes, in the builds that keep them (debug features): its text, its
     * file and its line. The process ends when the function returns. Null: the error output. Allowed before Initialize.
     */
    using FatalFunc = void (*)(const char* file, int32_t line, const char* text);
    void SetFatal(FatalFunc fatal);
    /** Removes every table, open or closed, then the world. No thread of an extension may call anything after it. */
    void Shutdown();

    // ---- Objects. An entity is 0 when there is no world.

    /** Called by the constructor of an object, when its kind, GUID and fields are there. `typeId`: 0 to 7. */
    uint64_t ObjectBorn(void* object, uint64_t guid, uint32_t typeId, bool self);
    /** Out of range: the object waits, whole, and may return. */
    void ObjectAbsent(uint64_t entity);
    void ObjectReturned(uint64_t entity);
    /** Before the destructor, the object still whole: extensions that know it are told at once. */
    void ObjectDying(uint64_t entity);
    /** End of the destructor. */
    void ObjectDead(uint64_t entity);
    uint32_t ObjectCount();

    // ---- Boxes.

    /**
     * Gives a box to the entity. False, and nothing is kept, when there is no world, when the entity is 0 or has no
     * place for this kind of box, or when it holds a box of this kind already: the caller still owns the memory.
     */
    bool BoxAttach(uint64_t entity, Box box, void* data);
    /** Frees the box of the entity now, if it has one. */
    void BoxRelease(uint64_t entity, Box box);
    /** The box of the entity, null when it has none. For checks: the object has its own pointer. */
    void* BoxOf(uint64_t entity, Box box);
    /** How many entities hold a box of this kind now. For checks. */
    uint32_t BoxCount(Box box);

    // ---- The model of an object in the world.

    /**
     * Notes the model the object shows in the world from now on, null for none: to be called wherever the object changes
     * the model it keeps, and nowhere else. The entity holds a copy, which the object does not read; it is born with
     * none. The pointer is not followed here.
     */
    void ModelSet(uint64_t entity, void* model);
    /** The model last noted for the entity, null when it has none or when there is no such entity. */
    void* ModelOf(uint64_t entity);

    // ---- The place of an object: where it is, the way it faces, its scale, what carries it.

    /**
     * Writes the place of every object in range that has one (every kind but items and containers), read or not, from
     * what the client answers (Client::transform): position, facing, scale and transport as the object itself gives
     * them at the call. The client calls it at the two moments of a frame where the places are settled:
     *   - the end of movement, once transports, units and the events of the active mover are done, before the systems of
     *     AfterMove;
     *   - the end of the world update, once passengers are placed on their seats and the smooth facing of the visible
     *     units is done, before the systems of Update.
     * So the copy is right at AfterMove, and from Update to the end of the frame. At BeforeCamera it is the one of
     * AfterMove, unless an extension that reads the places there had them written again: a passenger on its way in or
     * out and the facing of a unit that turns may differ. At BeginFrame and at
     * AfterNetwork it may be one step late: a message of the server (a teleport, a new path, a transport, a scale) or a
     * key moved the object after the last write, and the movement of this frame has not run. The last four phases do
     * not run while nothing is painted: the copy is then the one of AfterMove. An object out of range keeps the place
     * it had when it left; one that is not complete yet has none (zeros).
     */
    void PublishTransforms();
    /**
     * The place last written for the entity: nothing is worked out. Null when there is no such entity or when its kind
     * has no place. For the systems of the client and for checks; the object itself never reads it.
     */
    const ext_transform* TransformOf(uint64_t entity);

    // ---- The world of the game: from the object manager of a map to its end.

    void WorldEnter(uint32_t mapId);
    /** Before the objects are destroyed: every announced entity leaves, then the world, at once. */
    void WorldLeave();
    bool WorldPresent();

    // ---- Fields changed by packets.

    extern uint32_t g_fieldWatches;
    const uint8_t* WatchedFieldsOf(uint64_t entity);
    /** One bit for each field somebody watches on this entity, or null: the usual case, one test. */
    inline const uint8_t* WatchedFields(uint64_t entity) {
        return g_fieldWatches ? WatchedFieldsOf(entity) : nullptr;
    }
    /** A packet is about to replace the word `field`, which holds `before`. */
    void NoteField(uint64_t entity, uint32_t field, uint32_t before);

    // ---- The frame.

    extern uint32_t g_phaseWork[NUM_PHASES];
    void RunPhaseWork(Phase phase);
    /** One test when the phase has nothing to do. */
    inline void RunPhase(Phase phase) {
        if (g_phaseWork[phase]) {
            RunPhaseWork(phase);
        }
    }

    // ---- Extension tables, for the part of the client that loads extensions.

    /**
     * One table for an extension. `name`: [a-z0-9_-], 1 to 31 characters, not open yet; null otherwise. The table lives
     * until Close.
     */
    const ext_api* Open(const char* name);
    /**
     * Removes all the table registered (systems, events, components): at once outside a phase, else at the next
     * BeginFrame. No callback is made. The table must not be used after the call; its memory stays, emptied, until
     * Shutdown, so that its address serves no other table and a late `log` of another thread is dropped.
     */
    void Close(const ext_api* table);
    /** False once a callback of the table faulted: it gets no more calls and all it registered is removed. */
    bool IsRunning(const ext_api* table);

    /**
     * Every call into an extension goes through this function: one call for one batch. It calls thunk(data) and returns
     * false when the extension faulted. Null: the default, which just calls.
     */
    using CallFunc = bool (*)(const ext_api* table, void (*thunk)(void* data), void* data);
    void SetCall(CallFunc call);

    /** Where the `log` of the tables goes. Null: the default, the log of the client (Client::log). */
    using LogFunc = void (*)(const ext_api* table, const char* name, int32_t level, const char* text);
    void SetLog(LogFunc log);

    /**
     * Called once in every frame at BeginFrame, after the removals, in the world or not (login screen included), for the
     * loader's own work of a frame. Null: none.
     */
    using FrameFunc = void (*)();
    void SetFrame(FrameFunc frame);

    /**
     * True while a function of a table runs for the calling thread: a fault then lies in the host and not in the
     * extension, and the function given to SetCall must let it through.
     */
    bool InHostCode();

    // ---- The extension host: one optional DLL that loads the extensions, given the functions above as a plain C table
    // (ext_host_api.h). Main thread only.

    /**
     * A table of the client that the DLL may ask for by name (`get`), one for each subject. The name is copied; the
     * table works until the DLL has been told EXT_HOST_STAGE_CLOSING, and its memory stays until ExtensionHostStop has
     * returned. To be called before ExtensionHostLoad, so that the DLL
     * finds it from its start on. The same name and version again replaces the table.
     *
     * `forget`, when given, is called when the table has served for the last time: once the DLL has been told that the
     * client closes (EXT_HOST_STAGE_CLOSING), and each time the DLL is about to be unloaded, its code still in memory.
     * The owner of the table drops there every function the DLL gave it, and answers nothing until it is published
     * again. It may be called more than once.
     */
    void ExtensionHostPublish(const char* name, uint32_t version, const void* table, void (*forget)() = nullptr);
    /**
     * For `forget` of a table: code of the DLL still runs on another thread and did not end in time. The DLL is then
     * left loaded, with `why` in the log of the client.
     */
    void ExtensionHostKeepLoaded(const char* why);
    /** A line of the client about the DLL or its tables, in the log of the client. */
    void ExtensionHostLog(int32_t level, const char* text);
    /**
     * Loads WarcraftXL64.dll from the folder of the executable, by its full path, and starts it. Absent: nothing, not
     * a line. Not loadable, without ext_host_start or refusing to start: one line in the log of the client, and
     * nothing of it stays.
     */
    void ExtensionHostLoad();
    /** The same for a DLL at a full path. True when it is loaded and has started. */
    bool ExtensionHostLoadFile(const wchar_t* path);
    /** Tells the DLL a stage of the life of the client (EXT_HOST_STAGE_*). A stage is told once, and never after a later one. */
    void ExtensionHostStage(uint32_t stage);
    /** Before Shutdown: lets the DLL stop, closes what it left open and unloads it. */
    void ExtensionHostStop();
}
