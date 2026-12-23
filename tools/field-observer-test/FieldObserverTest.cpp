// Checks the sorted tables of field observers against the lists of handlers they replace: one list for each word of an
// object's fields, walked word by word with a list of the handlers whose range is still open. Both sides get the same
// observers and the same two update packets; the functions called add, remove and clear observers and write fields, the
// same way on both sides. The calls, their order, the bytes they see and the saved bytes must be the same.
//
//   FieldObserverTest fuzz <rounds> <seed>    random observers, ranges of 1 to 130 words
//   FieldObserverTest time                    cost of both passes for an object with a thousand observers
//
// Returns 0 when nothing differs, 1 at the first difference, with the seed and the round on the output.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "game/entities/manager/FieldObservers.h"

namespace {

// The fields of a player: the words of an object, then those of a unit, then its own.
const uint32_t NUM_WORDS = 1326;
const uint32_t UNIT_FIRST_WORD = 6;
const uint32_t PLAYER_FIRST_WORD = 148;
const uint32_t NUM_TYPES = 3;

uint32_t TypeOfWord(uint32_t word) {
    if (word < UNIT_FIRST_WORD) {
        return 0;
    }

    return word < PLAYER_FIRST_WORD ? 1 : 2;
}

uint32_t TypeByteOffset(uint32_t type) {
    switch (type) {
        case 0: {
            return 0;
        }

        case 1: {
            return UNIT_FIRST_WORD * 4;
        }

        default: {
            return PLAYER_FIRST_WORD * 4;
        }
    }
}

struct Registration {
    int32_t func;
    uint32_t offset;
    uint32_t size;
    bool high;
    bool always;
    bool type; // for the type, or for the object alone
};

struct Call {
    int32_t func;
    uint32_t offset;
    uint32_t size;
    uint64_t oldHash;
    uint64_t nowHash;

    bool operator==(const Call& other) const {
        return this->func == other.func && this->offset == other.offset && this->size == other.size && this->oldHash == other.oldHash && this->nowHash == other.nowHash;
    }
};

uint64_t Hash(const void* data, size_t size) {
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    uint64_t hash = 1469598103934665603ull;

    while (size--) {
        hash = (hash ^ *bytes++) * 1099511628211ull;
    }

    return hash;
}

uint64_t Mix(uint64_t value) {
    value ^= value >> 31;
    value *= 0x9E3779B97F4A7C15ull;
    value ^= value >> 29;
    value *= 0xBF58476D1CE4E5B9ull;
    return value ^ (value >> 32);
}

std::vector<Registration> s_known;
bool s_mutate;

// One object with its observers, kept the old way or the new one.
class Side {
    public:
    uint32_t m_now[NUM_WORDS];
    uint32_t m_saved[NUM_WORDS];
    std::vector<Call> m_log;
    uint64_t m_script = 0;

    virtual ~Side() = default;
    virtual void Add(const Registration& registration) = 0;
    virtual void Remove(int32_t func, uint32_t offset, bool type) = 0;
    virtual void Clear() = 0;
    virtual void Save(const std::vector<uint8_t>& dirty, const uint32_t* values, uint32_t numBlocks) = 0;
    virtual void CallAll(const std::vector<uint8_t>& dirty, bool everyWord, uint32_t numBlocks) = 0;

    void Handler(int32_t func, uint32_t offset, uint32_t size);
};

// What a function does depends only on the script value and on the number of calls so far: the same on both sides.
void Side::Handler(int32_t func, uint32_t offset, uint32_t size) {
    const uint8_t* saved = reinterpret_cast<const uint8_t*>(this->m_saved);
    const uint8_t* now = reinterpret_cast<const uint8_t*>(this->m_now);
    this->m_log.push_back({ func, offset, size, Hash(saved + offset, size), Hash(now + offset, size) });

    if (!s_mutate) {
        return;
    }

    uint64_t random = Mix(this->m_script + this->m_log.size() * 77);

    switch (random % 12) {
        case 0: {
            Registration added = {};
            added.func = static_cast<int32_t>(1000000 + this->m_log.size() + (this->m_script & 0xFFFF) * 1000);
            added.offset = static_cast<uint32_t>((random >> 8) % (NUM_WORDS - 4)) * 4;
            added.size = 4;
            added.high = (random >> 40 & 7) == 0;
            added.always = (random >> 44 & 7) == 0;
            this->Add(added);
            break;
        }

        case 1: {
            if (!s_known.empty()) {
                const Registration& known = s_known[(random >> 8) % s_known.size()];
                this->Remove(known.func, known.offset, known.type);
            }

            break;
        }

        case 2: {
            // Itself, when it was added for the object.
            this->Remove(func, offset, false);
            break;
        }

        case 3: {
            this->m_now[(offset / 4 + (random >> 8) % 40) % NUM_WORDS] ^= static_cast<uint32_t>(random >> 16) & 1;
            break;
        }

        case 4: {
            if ((random >> 8) % 40 == 0) {
                this->Clear();
            }

            break;
        }

        default: {
            break;
        }
    }
}

// A handler of the lists: linked in the list of its first word and, during a walk, in the list of the open ranges.
struct Node {
    Node* listPrev;
    Node* listNext;
    Node* pendingPrev;
    Node* pendingNext;
    int32_t func;
    uint32_t offset;
    uint32_t size;
    uint32_t count;
    bool high;
    bool always;
    bool dispatching;
    bool deletePending;
};

struct List {
    Node m_terminator;

    List() {
        this->m_terminator.listPrev = &this->m_terminator;
        this->m_terminator.listNext = &this->m_terminator;
    }
};

class ListSide : public Side {
    public:
    std::vector<List> m_type;
    std::vector<List> m_object;
    Node m_pending;

    ListSide()
        : m_type(NUM_WORDS)
        , m_object(NUM_WORDS) {
        this->m_pending.pendingPrev = &this->m_pending;
        this->m_pending.pendingNext = &this->m_pending;
    }

    ~ListSide() override {
        for (std::vector<List>* lists : { &this->m_type, &this->m_object }) {
            for (List& list : *lists) {
                while (list.m_terminator.listNext != &list.m_terminator) {
                    Delete(list.m_terminator.listNext);
                }
            }
        }
    }

    static void UnlinkPending(Node* node) {
        if (node->pendingNext) {
            node->pendingPrev->pendingNext = node->pendingNext;
            node->pendingNext->pendingPrev = node->pendingPrev;
            node->pendingPrev = nullptr;
            node->pendingNext = nullptr;
        }
    }

    static void Delete(Node* node) {
        UnlinkPending(node);
        node->listPrev->listNext = node->listNext;
        node->listNext->listPrev = node->listPrev;
        delete node;
    }

    void Add(const Registration& registration) override {
        List& list = (registration.type ? this->m_type : this->m_object)[registration.offset >> 2];
        Node* node = new Node {};
        node->func = registration.func;
        node->offset = registration.offset;
        node->size = registration.size;
        node->high = registration.high;
        node->always = registration.always;
        node->listPrev = list.m_terminator.listPrev;
        node->listNext = &list.m_terminator;
        list.m_terminator.listPrev->listNext = node;
        list.m_terminator.listPrev = node;
    }

    void Remove(int32_t func, uint32_t offset, bool type) override {
        List& list = (type ? this->m_type : this->m_object)[offset >> 2];

        for (Node* node = list.m_terminator.listNext; node != &list.m_terminator; node = node->listNext) {
            if (node->func == func) {
                if (node->dispatching) {
                    node->deletePending = true;
                } else {
                    Delete(node);
                }

                return;
            }
        }
    }

    // The handler being called is freed when its call returns: the lists read it after the call.
    void Clear() override {
        for (List& list : this->m_object) {
            for (Node* node = list.m_terminator.listNext; node != &list.m_terminator;) {
                Node* next = node->listNext;

                if (node->dispatching) {
                    node->deletePending = true;
                } else {
                    Delete(node);
                }

                node = next;
            }
        }
    }

    void Expire() {
        for (Node* node = this->m_pending.pendingNext; node != &this->m_pending;) {
            Node* next = node->pendingNext;

            if (node->count-- == 1) {
                UnlinkPending(node);
            }

            node = next;
        }
    }

    bool Link(List& list) {
        if (list.m_terminator.listNext == &list.m_terminator) {
            return false;
        }

        for (Node* node = list.m_terminator.listNext; node != &list.m_terminator; node = node->listNext) {
            UnlinkPending(node);

            // High priority at the head, the others at the tail.
            Node* after = node->high ? &this->m_pending : this->m_pending.pendingPrev;
            node->pendingPrev = after;
            node->pendingNext = after->pendingNext;
            after->pendingNext->pendingPrev = node;
            after->pendingNext = node;
            node->count = (node->size + (node->offset & 3) + 3) >> 2;
        }

        return true;
    }

    void Copy(List& list) {
        for (Node* node = list.m_terminator.listNext; node != &list.m_terminator; node = node->listNext) {
            memcpy(reinterpret_cast<uint8_t*>(this->m_saved) + node->offset, reinterpret_cast<uint8_t*>(this->m_now) + node->offset, node->size);
        }
    }

    void UnlinkAllPending() {
        while (this->m_pending.pendingNext != &this->m_pending) {
            UnlinkPending(this->m_pending.pendingNext);
        }
    }

    void Save(const std::vector<uint8_t>& dirty, const uint32_t* values, uint32_t numBlocks) override {
        for (uint32_t i = 0; i < numBlocks; i++) {
            this->Expire();

            if (this->Link(this->m_type[i])) {
                this->Copy(this->m_type[i]);
            }

            if (this->Link(this->m_object[i])) {
                this->Copy(this->m_object[i]);
            }

            if (dirty[i]) {
                this->m_now[i] = values[i];
            }
        }

        this->UnlinkAllPending();
    }

    void CallAll(const std::vector<uint8_t>& dirty, bool everyWord, uint32_t numBlocks) override {
        for (uint32_t i = 0; i < numBlocks; i++) {
            this->Expire();
            this->Link(this->m_type[i]);
            this->Link(this->m_object[i]);

            if (!dirty[i] && !everyWord) {
                continue;
            }

            for (Node* node = this->m_pending.pendingNext; node != &this->m_pending;) {
                node->dispatching = true;
                node->count = 1;

                const uint8_t* now = reinterpret_cast<const uint8_t*>(this->m_now) + node->offset;
                const uint8_t* saved = reinterpret_cast<const uint8_t*>(this->m_saved) + node->offset;

                if (node->always || memcmp(now, saved, node->size)) {
                    this->Handler(node->func, node->offset, node->size);
                }

                Node* current = node;
                node = node->pendingNext;

                if (current->deletePending) {
                    Delete(current);
                } else {
                    current->dispatching = false;
                }
            }
        }

        this->UnlinkAllPending();
    }
};

class TableSide;
TableSide* s_tableSide;
int32_t TableSideHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param);

class TableSide : public Side {
    public:
    CFieldObserverTable m_types[NUM_TYPES];
    CFieldObserverTable* m_object = nullptr;

    ~TableSide() override {
        delete this->m_object;
    }

    void Add(const Registration& registration) override {
        uint32_t type = TypeOfWord(registration.offset >> 2);
        FieldObserver observer = {};
        observer.func = TableSideHandler;
        observer.param = reinterpret_cast<void*>(static_cast<intptr_t>(registration.func));
        observer.byteOffset = static_cast<uint16_t>(registration.offset);
        observer.savedOffset = static_cast<uint16_t>(registration.offset);
        observer.byteSize = static_cast<uint16_t>(registration.size);
        observer.typeOffset = static_cast<uint16_t>(TypeByteOffset(type));
        observer.flags = (registration.high ? FIELD_OBSERVER_HIGH : 0) | (registration.always ? FIELD_OBSERVER_ALWAYS : 0);

        if (registration.type) {
            this->m_types[type].Add(observer);
            return;
        }

        if (!this->m_object) {
            this->m_object = new CFieldObserverTable;
        }

        this->m_object->Add(observer);
    }

    void Remove(int32_t func, uint32_t offset, bool type) override {
        CFieldObserverTable* table = type ? &this->m_types[TypeOfWord(offset >> 2)] : this->m_object;

        if (table) {
            table->Remove(offset >> 2, TableSideHandler, reinterpret_cast<void*>(static_cast<intptr_t>(func)));
        }
    }

    void Clear() override {
        delete this->m_object;
        this->m_object = nullptr;
    }

    FieldObserverTarget Target(uint32_t numBlocks) {
        FieldObserverTarget target = {};
        target.guid = WOWGUID { 1 };
        target.fields = reinterpret_cast<const uint8_t*>(this->m_now);
        target.saved = reinterpret_cast<uint8_t*>(this->m_saved);
        target.numBlocks = numBlocks;
        target.types[0] = &this->m_types[0];
        target.types[1] = &this->m_types[1];
        target.types[2] = numBlocks > PLAYER_FIRST_WORD ? &this->m_types[2] : nullptr;
        target.object = &this->m_object;
        return target;
    }

    void Save(const std::vector<uint8_t>& dirty, const uint32_t* values, uint32_t numBlocks) override {
        FieldObserversSave(this->Target(numBlocks));

        for (uint32_t i = 0; i < numBlocks; i++) {
            if (dirty[i]) {
                this->m_now[i] = values[i];
            }
        }
    }

    void CallAll(const std::vector<uint8_t>& dirty, bool everyWord, uint32_t numBlocks) override {
        uint32_t masks[(NUM_WORDS + 31) / 32] = {};

        for (uint32_t i = 0; i < numBlocks; i++) {
            if (dirty[i]) {
                masks[i >> 5] |= 1u << (i & 31);
            }
        }

        s_tableSide = this;
        FieldObserversCall(this->Target(numBlocks), masks, everyWord);
    }
};

int32_t TableSideHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    (void)guid;

    uint32_t offset = static_cast<uint32_t>(static_cast<const uint8_t*>(oldValue) - reinterpret_cast<const uint8_t*>(s_tableSide->m_saved));

    // The offset a function gets counts from the start of its type.
    if (offset - TypeByteOffset(TypeOfWord(offset >> 2)) != fieldOffset) {
        printf("wrong offset given to a function: %u for the byte %u\n", fieldOffset, offset);
        exit(1);
    }

    s_tableSide->Handler(static_cast<int32_t>(reinterpret_cast<intptr_t>(param)), offset, fieldSize);
    return 1;
}

std::vector<Registration> RandomRegistrations(uint64_t seed, uint32_t numBlocks) {
    std::vector<Registration> registrations;
    uint32_t count = static_cast<uint32_t>(Mix(seed) % 60);

    for (uint32_t i = 0; i < count; i++) {
        uint64_t random = Mix(seed + i * 31 + 5);
        uint32_t first = static_cast<uint32_t>(random % numBlocks);

        // One range in four is a long one.
        uint32_t span = (random >> 50) & 3 ? static_cast<uint32_t>((random >> 20) % 6) + 1 : static_cast<uint32_t>((random >> 20) % 130) + 1;
        span = std::min(span, numBlocks - first);

        uint32_t misalign = (random >> 12) & 3;
        int32_t wanted = static_cast<int32_t>(span * 4) - static_cast<int32_t>(misalign) - static_cast<int32_t>((random >> 30) & 3);
        uint32_t size = static_cast<uint32_t>(std::max(1, wanted));

        // A range stays inside the fields of its type.
        if (first < UNIT_FIRST_WORD) {
            size = std::min(size, UNIT_FIRST_WORD * 4 - first * 4 - misalign);
        } else if (first < PLAYER_FIRST_WORD) {
            size = std::min(size, PLAYER_FIRST_WORD * 4 - first * 4 - misalign);
        }

        Registration registration = {};
        registration.func = static_cast<int32_t>(i + 1);
        registration.offset = first * 4 + misalign;
        registration.size = size;
        registration.high = (random >> 40 & 3) == 0;
        registration.always = (random >> 44 & 7) == 0;
        registration.type = (random >> 48 & 1) != 0;
        registrations.push_back(registration);
    }

    return registrations;
}

// Returns false at the first difference.
bool FuzzRound(uint64_t seed, uint32_t round, uint64_t* calls, uint32_t* widest) {
    static const uint32_t s_dirtyOneIn[5] = { 1, 2, 5, 20, 100 };

    uint64_t roundSeed = Mix(seed + round * 0x1234567ull);
    uint32_t numBlocks = static_cast<uint32_t>(roundSeed % 200) + 7;
    s_mutate = (round & 1) != 0;
    s_known = RandomRegistrations(roundSeed, numBlocks);

    ListSide lists;
    TableSide tables;

    for (uint32_t i = 0; i < NUM_WORDS; i++) {
        lists.m_now[i] = tables.m_now[i] = static_cast<uint32_t>(Mix(roundSeed + i) & 3);
        lists.m_saved[i] = tables.m_saved[i] = 0;
    }

    for (const Registration& registration : s_known) {
        lists.Add(registration);
        tables.Add(registration);
        *widest = std::max(*widest, ((registration.offset & 3) + registration.size + 3) / 4);
    }

    for (uint32_t packet = 0; packet < 2; packet++) {
        uint64_t packetSeed = Mix(roundSeed + 999 + packet);
        uint32_t oneIn = s_dirtyOneIn[packetSeed % 5];
        std::vector<uint8_t> dirty(NUM_WORDS);
        std::vector<uint32_t> values(NUM_WORDS);

        for (uint32_t i = 0; i < numBlocks; i++) {
            dirty[i] = Mix(packetSeed + i) % oneIn == 0;
            values[i] = static_cast<uint32_t>(Mix(packetSeed + i * 3) & 3);
        }

        bool everyWord = (packetSeed >> 20) % 5 == 0;
        lists.m_script = tables.m_script = packetSeed;

        lists.Save(dirty, values.data(), numBlocks);
        tables.Save(dirty, values.data(), numBlocks);

        if (memcmp(lists.m_saved, tables.m_saved, sizeof(lists.m_saved))) {
            printf("seed %llu round %u packet %u: the saved bytes differ\n", static_cast<unsigned long long>(seed), round, packet);
            return false;
        }

        lists.CallAll(dirty, everyWord, numBlocks);
        tables.CallAll(dirty, everyWord, numBlocks);

        if (!(lists.m_log == tables.m_log) || memcmp(lists.m_now, tables.m_now, sizeof(lists.m_now))) {
            size_t first = 0;

            while (first < lists.m_log.size() && first < tables.m_log.size() && lists.m_log[first] == tables.m_log[first]) {
                first++;
            }

            printf("seed %llu round %u packet %u: %zu calls by the lists, %zu by the tables, first difference at call %zu\n", static_cast<unsigned long long>(seed), round, packet, lists.m_log.size(), tables.m_log.size(), first);
            return false;
        }
    }

    *calls += lists.m_log.size();
    return true;
}

int32_t Fuzz(uint32_t rounds, uint64_t seed) {
    uint64_t calls = 0;
    uint32_t widest = 0;

    for (uint32_t round = 0; round < rounds; round++) {
        if (!FuzzRound(seed, round, &calls, &widest)) {
            return 1;
        }
    }

    printf("seed %llu: %u rounds of two packets, %llu calls, widest range %u words, differences: 0\n", static_cast<unsigned long long>(seed), rounds, static_cast<unsigned long long>(calls), widest);
    return 0;
}

template <class T>
double MedianMicroseconds(T function) {
    std::vector<double> times;

    for (uint32_t i = 0; i < 4001; i++) {
        auto start = std::chrono::steady_clock::now();

        for (uint32_t k = 0; k < 10; k++) {
            function();
        }

        times.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / 10);
    }

    std::nth_element(times.begin(), times.begin() + 2000, times.end());
    return times[2000];
}

// An object the size of a player: sixty observers of its types, a thousand of its own, three dirty words whose values do
// not change, so that no function is called.
int32_t Time() {
    ListSide lists;
    TableSide tables;
    s_mutate = false;

    for (uint32_t i = 0; i < NUM_WORDS; i++) {
        lists.m_now[i] = tables.m_now[i] = 1;
        lists.m_saved[i] = tables.m_saved[i] = 1;
    }

    uint32_t count = 0;

    for (uint32_t i = 0; i < 1060; i++) {
        Registration registration = {};
        registration.func = static_cast<int32_t>(i + 1);
        registration.type = i < 60;

        if (registration.type) {
            registration.offset = (UNIT_FIRST_WORD + i * 2) * 4;
            registration.size = 4;
        } else {
            uint64_t random = Mix(i);
            uint32_t first = PLAYER_FIRST_WORD + static_cast<uint32_t>(random % (NUM_WORDS - PLAYER_FIRST_WORD - 8));
            registration.offset = first * 4;
            registration.size = (random >> 32 & 7) == 0 ? 32 : 4 + static_cast<uint32_t>(random >> 40 & 1) * 4;
        }

        lists.Add(registration);
        tables.Add(registration);
        count++;
    }

    std::vector<uint8_t> dirty(NUM_WORDS);
    std::vector<uint32_t> values(NUM_WORDS, 1);

    for (uint32_t word : { 24u, 25u, 170u }) {
        dirty[word] = 1;
    }

    printf("%u observers, 3 dirty words, no function called; median of 4001 runs\n", count);
    printf("  lists, saving     %7.2f us\n", MedianMicroseconds([&] { lists.Save(dirty, values.data(), NUM_WORDS); }));
    printf("  lists, calling    %7.2f us\n", MedianMicroseconds([&] { lists.CallAll(dirty, false, NUM_WORDS); }));
    printf("  tables, saving    %7.2f us\n", MedianMicroseconds([&] { tables.Save(dirty, values.data(), NUM_WORDS); }));
    printf("  tables, calling   %7.2f us\n", MedianMicroseconds([&] { tables.CallAll(dirty, false, NUM_WORDS); }));
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && !strcmp(argv[1], "time")) {
        return Time();
    }

    if (argc == 4 && !strcmp(argv[1], "fuzz")) {
        return Fuzz(static_cast<uint32_t>(strtoul(argv[2], nullptr, 10)), strtoull(argv[3], nullptr, 10));
    }

    printf("FieldObserverTest fuzz <rounds> <seed> | time\n");
    return 2;
}
