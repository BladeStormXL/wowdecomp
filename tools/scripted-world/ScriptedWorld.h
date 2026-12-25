#pragma once

#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

/**
 * ScriptedWorld: the client with a scripted server in place of its connection.
 *
 * Link.cpp    the functions of the client the linker sends here: the connection without a socket, the login without a
 *             login server, the error display.
 * Clock.cpp   the clock of the client, moved by the frames.
 * Driver.cpp  the frame handler: drives the glue as a person does, plays the scene, writes the logs, gives the verdict.
 * Packets.cpp the messages of the server, built from the layouts the client's handlers read.
 * Server.cpp  what the server holds (its objects) and what it answers when the client asks.
 * Scenes.cpp  the scenes.
 */

// ---- Clock.cpp

/** The client's clock in milliseconds. It moves by ClockFrame only, unless the real clock was asked for. */
uint32_t ClockNow();
/** One frame: 16 or 17 ms; waits for the real clock when the run is paced. */
void ClockFrame();
void ClockConfigure(bool real, bool paced);
/**
 * Sets the clock forward to this time, and the frames that follow to the lengths the first frames of a run have: from
 * here on a frame has the same time in every run, whatever the number of frames before. False, and nothing is done,
 * when the clock is past that time or is the real one.
 */
bool ClockAlign(uint32_t time);
/** The real time since the program began, in ms: for what a scene must do at a time the launcher knows. */
uint32_t ClockSinceStartMs();

// ---- Driver.cpp

/** A line of Logs/ScriptedWorld.log. */
void Log(const char* format, ...);
/** A line of Logs/ScriptedWorld.trace and of the log: what two runs must have in common. */
void Trace(const char* format, ...);
/** A check of the scene: written to the trace, and a failure makes the verdict. */
void Check(bool ok, const char* format, ...);
/** An assertion of the client, from the error display. */
void NoteAssertion(const char* file, int32_t line, const char* text);
/** A handler of the client returned before the end of a message of the server. */
void NoteUnread(uint32_t opcode, uint32_t read, uint32_t size);
/** Puts a watcher around every handler of the client that has none yet (Handlers.cpp). */
void WatchHandlers();
/** The time the client spent in its handlers of a message since the start, and the number of these messages. */
void HandlerTime(uint32_t opcode, uint64_t* nanoseconds, uint32_t* calls);
/** An address the client asked the internet for, by a function that is answered "no" (Network.cpp). */
void NoteUrl(const char* how, const char* url);
/** A call of the system that would leave the computer: refused, and the scene fails. From any thread. */
void NoteWayOut(const char* function, const char* detail);
void DriverStart();
/** The last line of a run: the verdict, the scene, whether assertions are compiled in. */
void DriverVerdict(const char* verdict);

// ---- Memory.cpp

/** Gives the program its limit of memory (-memory <GB>, 4 by default, 8 at most). False: the run must not go on. */
bool MemoryLimit();
/** Once a frame: stops the run with the code 123 when the limit is near. */
void MemoryFrame();
/** Ends the run with the verdict of too much memory and the code 123. */
void MemoryStop();
/** A request for memory was refused by the system, even if the code that asked went on. */
bool MemoryRefused();
uint32_t MemoryPeakMb();
int32_t DriverExitCode(int32_t clientResult);
/** Lua run in the client, as a key press or a click would. */
void RunLua(const char* source);
/** A global of the interface as text (a number as its text). False when it is nil or not a text. */
bool LuaGlobal(const char* name, std::string& value);
/** Writes the texts of a table of the interface in the trace, in their order, and empties the table: how an addon hands
 *  what it saw to a scene. */
void TraceLines(const char* table);
/** Milliseconds of the clock since the scene began. */
uint32_t SceneTime();
const char* Option(const char* name, const char* fallback);

// ---- Link.cpp

/** A message from the server: the 16 bit opcode and what follows it. It enters NetClient::WCMessageReady at once. */
void LinkDeliver(uint16_t opcode, const uint8_t* data, uint32_t size);
bool LinkConnected();
/** The server closes the connection. */
void LinkDrop();
/** Once a frame, before the client polls its connection. */
void LinkFrame();
/** Puts the login without a login server in place; again each time the client made itself a new one. */
void LinkInstallLogin();
/** From now on a message of the client with this opcode is written in the trace without what it says: for one that
 *  carries the clock of the client where two runs do not have the same. */
void LinkTraceWithoutBytes(uint32_t opcode);
/** The real functions behind the wrapped names (Link.cpp, Network.cpp): named so that the link fails when one is gone. */
extern void* const g_linkReal[];
extern void* const g_networkReal[];

/** How many messages the client sent with this opcode. */
uint32_t LinkSentCount(uint32_t opcode);
/** The bodies of the messages the client sent with this opcode, oldest first; any opcode, known to the client or not. */
const std::vector<std::vector<uint8_t>>& LinkSent(uint32_t opcode);

// ---- Packets.cpp

/** A message being written. */
class Out {
    public:
    std::vector<uint8_t> bytes;

    template <class T>
    Out& Put(T value) {
        const uint8_t* raw = reinterpret_cast<const uint8_t*>(&value);
        this->bytes.insert(this->bytes.end(), raw, raw + sizeof(T));
        return *this;
    }

    Out& U8(uint8_t value) { return this->Put(value); }
    Out& U16(uint16_t value) { return this->Put(value); }
    Out& U32(uint32_t value) { return this->Put(value); }
    Out& U64(uint64_t value) { return this->Put(value); }
    Out& F32(float value) { return this->Put(value); }
    Out& Str(const char* text);
    Out& Raw(const void* data, size_t size);
    /** A GUID with its mask byte, as SmartGUID reads it. */
    Out& Packed(uint64_t guid);
    void Send(uint16_t opcode) const;
};

/** What the client sent, being read. */
class In {
    public:
    const uint8_t* data;
    uint32_t size;
    uint32_t read = 0;

    In(const uint8_t* data, uint32_t size) : data(data), size(size) {}

    template <class T>
    T Get() {
        T value = {};

        if (this->read + sizeof(T) <= this->size) {
            memcpy(&value, this->data + this->read, sizeof(T));
        }

        this->read += sizeof(T);
        return value;
    }

    uint64_t Packed();
    std::string Str();
};

// ---- Server.cpp

/** The 3.3.5 high parts of the GUIDs the scenes use. */
uint64_t GuidPlayer(uint32_t low);
uint64_t GuidItem(uint32_t low);
uint64_t GuidUnit(uint32_t entry, uint32_t low);
uint64_t GuidGameObject(uint32_t entry, uint32_t low);
uint64_t GuidTransport(uint32_t low);

/** How an object stands in the world, for its creation block. */
struct Place {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float facing = 0.0f;
    uint64_t transport = 0;
    float tx = 0.0f;
    float ty = 0.0f;
    float tz = 0.0f;
    float tfacing = 0.0f;
    int8_t seat = -1;
};

/** An object of the server: its type, its fields by index from the start of the object, where it is. */
struct Thing {
    uint64_t guid = 0;
    uint8_t typeId = 0;
    std::string name;
    std::map<uint16_t, uint32_t> fields;
    Place place;
    uint16_t extraFlags = 0;
    uint32_t transportTime = 0;
    uint64_t rotation = 0;
    bool self = false;

    Thing& Set(uint16_t field, uint32_t value);
    Thing& SetFloat(uint16_t field, float value);
    Thing& SetGuid(uint16_t field, uint64_t value);
    Thing& SetBytes(uint16_t field, uint8_t a, uint8_t b, uint8_t c, uint8_t d);
    uint32_t Get(uint16_t field) const;
};

/** An update message being written: blocks in the order they are added. */
class Update {
    public:
    /** Objects that left the range: the client reads this block first, wherever it is asked for. */
    Update& OutOfRange(const std::vector<uint64_t>& guids);
    /** `again`: block type 3, the creation of an object the server says is new to the world. */
    Update& Create(const Thing& thing, bool again = false);
    /** Some fields of an object the client knows. */
    Update& Values(uint64_t guid, const std::map<uint16_t, uint32_t>& fields);
    Update& Values(const Thing& thing, std::initializer_list<uint16_t> fields);
    /** A block the scene writes by hand. */
    Update& Block(const Out& block);
    void Send(bool compressed = false) const;
    uint32_t Count() const { return this->count + (this->outOfRange.empty() ? 0 : 1); }

    private:
    void SendBlocks(bool compressed) const;
    std::vector<uint64_t> outOfRange;
    std::vector<uint64_t> created;
    Out blocks;
    uint32_t count = 0;
};

/** The made-up templates the client asks for by entry: answered from these. */
struct CreatureTemplate {
    std::string name;
    std::string subName;
    uint32_t type = 7;
    uint32_t displayId = 0;
};

struct GameObjectTemplate {
    std::string name;
    uint32_t type = 0;
    uint32_t displayId = 0;
    uint32_t prop[24] = {};
    std::string icon;
    std::string caption;
};

struct ItemTemplate {
    std::string name;
    uint32_t itemClass = 0;
    uint32_t subClass = 0;
    uint32_t displayId = 0;
    uint32_t inventoryType = 0;
    uint32_t containerSlots = 0;
    uint32_t sheathe = 0;
    uint32_t material = 0;
    // What only the scene of the items asks for.
    std::string description;
    uint32_t quality = 4;
    uint32_t flags = 0;
    int32_t buyPrice = 0;
    uint32_t sellPrice = 0;
    uint32_t requiredLevel = 80;
    int32_t stackable = 1;
    uint32_t statType = 0;
    uint32_t statValue = 0;
    float damageMin = 0.0f;
    float damageMax = 0.0f;
    uint32_t armor = 0;
    uint32_t spell = 0;
    uint32_t spellTrigger = 0;
    int32_t spellCharges = 0;
    uint32_t spellCooldown = 0;
    uint32_t bonding = 0;
    uint32_t pageText = 0;
    uint32_t startQuest = 0;
    uint32_t lockId = 0;
    uint32_t bagFamily = 0;
    uint32_t socketColor[3] = {};
    uint32_t socketBonus = 0;
    uint32_t gemProperties = 0;
    uint32_t maxDurability = 100;
    uint32_t duration = 0;
};

struct PlayerName {
    std::string name;
    uint8_t race = 1;
    uint8_t sex = 0;
    uint8_t classId = 1;
};

/** An aura in a slot of a unit, as the server sends it. A spell of 0 empties the slot. */
struct AuraSlot {
    uint8_t slot;
    uint32_t spell;
    uint8_t flags;
    uint8_t level;
    uint8_t stacks;
    /** 0 when the flags say the unit cast it itself. */
    uint64_t caster;
    uint32_t durationMs;
};

struct Server {
    std::map<uint32_t, CreatureTemplate> creatures;
    std::map<uint32_t, GameObjectTemplate> gameObjects;
    std::map<uint32_t, ItemTemplate> items;
    /** The entries of items the server leaves without an answer for now. */
    std::set<uint32_t> itemsKeptBack;
    /** The same for the entries of game objects. */
    std::set<uint32_t> gameObjectsKeptBack;
    std::map<uint64_t, PlayerName> names;
    /** The character of the account and what it carries. */
    Thing player;
    std::vector<Thing> carried;
    uint32_t mapId = 0;
    uint32_t zoneId = 0;
    uint32_t timeSyncCounter = 0;
    /** Called when the client asked to enter the world with the character; the scene sends the first packets. */
    std::function<void()> onPlayerLogin;
    /** The record of an item is told before the item, as a client with a warm cache has it. */
    bool tellItemsFirst = true;
    /** What the server believes the client has around the character: in range, and the auras of each unit by slot.
     *  The scenes compare the client with it. */
    std::set<uint64_t> inRange;
    std::map<uint64_t, std::map<uint8_t, AuraSlot>> auras;
    /** How many messages carried the health of each unit and player: the client calls its observers once for each. */
    std::map<uint64_t, uint32_t> healthSent;
    /** -drop: a kind of message the server keeps back while it goes on as if it had sent it ("auras", "moves", "values",
     *  "destroy"). The checks of a scene must then fail: it is how they are proven. */
    std::string drop;
    /** Set by a scene whose messages need not be read to their end: what is left unread is only written in the trace. */
    bool unreadAllowed = false;
    bool answerLogout = true;
    bool answerWorldPortAck = true;
    std::function<void()> onWorldPortAck;
};

extern Server g_server;

/** A message the client sent: recorded by the caller, answered here when the client waits for an answer. */
void ServerReceive(uint32_t opcode, const uint8_t* data, uint32_t size);
/** The connection was made: the server speaks first. */
void ServerConnected();
/** The record of an item, or that there is none; also sent unasked before an item is made. */
void ServerTellItem(uint32_t entry);
/** The record of a game object, or that there is none. */
void ServerTellGameObject(uint32_t entry);
const char* OpcodeName(uint32_t opcode);
/** The first packets of a session in the world: where the character is, the clock, the character and what it carries. */
void ServerSendLogin();
/** SMSG_NEW_WORLD and, once the client said it is there, the character again. */
void ServerChangeMap(uint32_t mapId, float x, float y, float z, float facing);
void ServerSendPlayer();

// World building, from the DBC files of the game data (Server.cpp).
/** Makes the level 80 character with every equipment slot filled and four bags with a few items. */
void BuildPlayer(uint32_t mapId, uint32_t zoneId, float x, float y, float z, float facing);
Thing MakeUnit(uint32_t entry, uint32_t low, const char* name, float x, float y, float z, float facing);
Thing MakePlayer(uint32_t low, const char* name, float x, float y, float z, float facing);
Thing MakeGameObject(uint32_t entry, uint32_t low, const char* name, uint32_t type, uint32_t displayId, float x, float y, float z, float facing);
Thing MakeItem(uint32_t entry, uint32_t low, uint64_t owner, uint64_t container);
/** An item entry for an inventory type, made up from the first record of Item.dbc that has it. */
uint32_t ItemEntryFor(uint32_t inventoryType, uint32_t nth, const char* name);
/** A creature display that exists, the nth of CreatureDisplayInfo.dbc that has a model. */
uint32_t CreatureDisplay(uint32_t nth);
/** A game object display whose model path holds this text (no case), the nth of them; 0 when none. */
uint32_t GameObjectDisplay(const char* text, uint32_t nth);

// Messages (Packets.cpp).
void SendDestroy(uint64_t guid, bool death);
/** SMSG_MONSTER_MOVE: a straight run from where the client has the unit to this point. */
void SendMonsterMove(const Thing& unit, float fromX, float fromY, float fromZ, float x, float y, float z, uint32_t durationMs, uint32_t splineId);
/** A movement message of a player (MSG_MOVE_HEARTBEAT and the like). */
void SendPlayerMove(uint16_t opcode, const Thing& player, uint32_t moveFlags, float x, float y, float z, float facing);
void SendAuras(uint64_t unit, const std::vector<AuraSlot>& auras, bool all);
/** A new session or a new map: the server has no aura on anything. */
void ServerForgetAuras();
/** Once a frame, before the messages written since the last one are handed to the client. */
void ServerFrame();

// ---- AuraScenes.cpp

/** The start of a cast, the end of one before its time, a channel, what is left of it (0 ends it), as a server tells them. */
void SendSpellStart(uint64_t caster, uint8_t castCount, uint32_t spell, uint32_t castTimeMs, uint64_t target);
void SendSpellFailure(uint64_t caster, uint8_t castCount, uint32_t spell, uint8_t reason);
void SendChannelStart(uint64_t caster, uint32_t spell, uint32_t durationMs);
void SendChannelUpdate(uint64_t caster, uint32_t remainingMs);
/** The fields a server sets on who channels: the spell and who it is channelled on. */
void SetChannelFields(Thing& unit, uint32_t spell, uint64_t target);
/** The memory the process holds for itself, in bytes. */
uint64_t MemoryNow();
/** The frames between the two calls: how many, their time, and the cycles of the main thread, in the log. */
void FramesStart();
void FramesEnd(const char* what);

// ---- SpellVisualScenes.cpp

/** The dynamic object of a spell that lies on the ground: its GUID, its spell, who cast it, where, and when for the server. */
Thing MakeArea(uint64_t guid, uint32_t spell, uint64_t caster, const float* place, uint32_t castTime);
/** What areas of newer visuals started that is not over yet, or of it only the models that are in the map. */
uint32_t OfAreas(bool shown);
/** Two spells of the data whose newer visual shows a model in an area: one with a looped sound too, one that is thrown. 0: none. */
void NewerAreaSpells(uint32_t& lasting, uint32_t& thrown);
/** SMSG_SPELL_GO with who was hit, who was missed and the place it was cast at (null: none). */
void SendGoAt(uint64_t caster, uint8_t castCount, uint32_t spell, const std::vector<uint64_t>& hits, const std::vector<uint64_t>& misses, const float* place, uint32_t serverTime);

// ---- Scenes.cpp

/** A scene: steps played one after the other. */
class Script {
    public:
    /** Runs when the clock moved this much after the step before. */
    void After(uint32_t ms, const char* text, std::function<void()> action);
    /** Waits until the test holds, then runs; the scene fails when it does not hold in time. */
    void When(const char* text, std::function<bool()> test, uint32_t timeoutMs, std::function<void()> action = nullptr);

    struct Step {
        uint32_t delay;
        uint32_t timeout;
        std::string text;
        std::function<bool()> test;
        std::function<void()> action;
    };

    std::vector<Step> steps;
};

struct Scene {
    const char* name;
    const char* text;
    void (*build)(Script& script);
};

const Scene* FindScene(const char* name);

/** Makes "-name value" an argument the program takes, for a scene of another source file: `static ArgumentEntry only("only");`. */
struct ArgumentEntry {
    explicit ArgumentEntry(const char* name);
};

/** Enters a scene in the list from any source file: `static SceneEntry entry("name", "what it shows", Build);`. */
struct SceneEntry {
    SceneEntry(const char* name, const char* text, void (*build)(Script& script));
};

// What the scenes test in the client (Driver.cpp).
bool AtLogin();
bool AtCharacterList();
bool InWorld();
bool HasObject(uint64_t guid);
bool InLazyList(uint64_t guid);
uint32_t ObjectsInManager();
/** A word of an object in range, by its index from the start of the object. False when the object is not in range. */
bool ClientField(uint64_t guid, uint16_t index, uint32_t& value);
/** Where the client has a unit, a player or a game object. */
bool ClientPlace(uint64_t guid, float& x, float& y, float& z);
/** The way it faces, in radians. */
bool ClientFacing(uint64_t guid, float& facing);
/** The auras the client holds on a unit, slot by slot, the empty slots left out; the caster is always named. */
std::vector<AuraSlot> ClientAuras(uint64_t guid);
/** The state a game object is shown in (a door open or closed), -1 when it is not there. */
int32_t ClientDisplayState(uint64_t guid);
/** How many times the tool's observer of the health field was called for a unit or a player since the first world. */
uint32_t ClientHealthObserved(uint64_t guid);
/** The display the model of a unit or a player was made for, 0 when it has none. */
uint32_t ClientModelDisplay(uint64_t guid);
/// The file of the model a unit holds, as the model names it. Empty without a model.
std::string ClientModelFile(uint64_t guid);
/** Whether the model a unit holds, and what hangs on it, is read from the disk. */
bool ClientModelLoaded(uint64_t guid);
bool ClientDead(uint64_t guid);
uint32_t Entities();
/** Objects the client keeps aside after they went out of range. */
uint32_t ObjectsOutOfRange();
/** Closes the client as the close button of its window does. */
void CloseClient();
/** Writes the objects of a type that wait out of range, in the order the client will forget them. */
void TraceOutOfRange(uint32_t typeId);
uint32_t MapOfManager();
/** The steps every scene starts and ends with. */
void StepsEnterWorld(Script& script);
/** Its two halves: up to the character list, and from there. */
void StepsLogin(Script& script);
void StepsEnterWorldFromList(Script& script);
void StepsLogout(Script& script);
void StepsQuit(Script& script);
