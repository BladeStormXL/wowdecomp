#include <chrono>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>
#include "engine/graphics/textures/LevelsChoice.h"

namespace {

int s_failed = 0;

void Check(bool passed, const char* what, int line) {
    if (!passed) {
        s_failed++;
        printf("line %d failed: %s\n", line, what);
    }
}

#define CHECK(condition) Check((condition), #condition, __LINE__)

constexpr uint32_t LOOK = 250;
constexpr uint64_t PLENTY = 1ull << 40;

/// A square texture of one byte a texel.
LevelsCandidate Texture(uint32_t side, uint32_t idle = 0, uint8_t lacks = 0) {
    LevelsCandidate texture;
    texture.side = side;
    texture.idle = idle;
    texture.unused = LevelsChoice::IsUnused(idle, 0, false);
    texture.lacks = lacks;

    for (uint32_t dropped = 0; dropped < texture.bytes.size(); dropped++) {
        for (uint32_t level = side >> dropped; level; level /= 2) {
            texture.bytes[dropped] += level * level;
        }
    }

    return texture;
}

uint64_t Bytes(const LevelsChoice& choice) {
    uint64_t bytes = 0;

    for (const LevelsCandidate& texture : choice.Candidates()) {
        bytes += texture.bytes[texture.wanted];
    }

    return bytes;
}

/// The textures of a scene, which keep what they lack from one look to the next.
struct Scene {
    LevelsChoice choice;
    std::vector<LevelsCandidate> textures;
    uint32_t clock = 0;
    bool hasFocus = true;

    void Look(uint64_t room) {
        this->choice.Begin();

        for (const LevelsCandidate& texture : this->textures) {
            this->choice.Add(texture);
        }

        this->choice.Choose(room, this->clock, this->hasFocus);

        for (size_t i = 0; i < this->textures.size(); i++) {
            this->textures[i].lacks = this->choice.Candidates()[i].wanted;
        }

        this->clock += LOOK;
    }

    void LookFor(uint64_t room, uint32_t ms) {
        for (uint32_t past = 0; past < ms; past += LOOK) {
            this->Look(room);
        }
    }
};

void TestSizes() {
    CHECK(LevelsChoice::LevelsAbove(64, 64) == 0);
    CHECK(LevelsChoice::LevelsAbove(65, 64) == 1);
    CHECK(LevelsChoice::LevelsAbove(1024, 256) == 2);
    CHECK(LevelsChoice::LevelsAbove(8192, 64) == 7);
    CHECK(LevelsChoice::LevelsAbove(1u << 20, 64) == LevelsCandidate::MOST_DROPPED);
    CHECK(LevelsChoice::LevelsAbove(0, 64) == 0);

    CHECK(!LevelsChoice::IsUnused(10000, 0, false));
    CHECK(LevelsChoice::IsUnused(10001, 0, false));
    CHECK(!LevelsChoice::IsUnused(10001, 1, false));
    CHECK(LevelsChoice::IsUnused(160001, LevelsChoice::MOST_PATIENCE, false));
    // Sooner while more is in use than the budget.
    CHECK(!LevelsChoice::IsUnused(2500, 0, true));
    CHECK(LevelsChoice::IsUnused(2501, 0, true));
    CHECK(!LevelsChoice::IsUnused(40000, LevelsChoice::MOST_PATIENCE, true));
}

/// Those in use lose levels after two seconds, no smaller than 256, whatever the room.
void TestFloor() {
    for (const uint64_t room : { uint64_t(0), uint64_t(1), uint64_t(200000) }) {
        Scene scene;
        scene.textures = { Texture(2048), Texture(1024), Texture(512), Texture(256), Texture(128), Texture(16), Texture(4096, 20000) };
        scene.Look(room);
        CHECK(scene.textures[0].lacks == 0 && scene.textures[2].lacks == 0);
        // The one not in use leaves at once.
        CHECK(scene.textures[6].lacks == 6);
        CHECK(!scene.choice.IsLimited());
        scene.LookFor(room, 1750);
        CHECK(scene.textures[0].lacks == 0);
        scene.Look(room);
        CHECK(scene.textures[0].lacks == 3 && scene.textures[1].lacks == 2 && scene.textures[2].lacks == 1);
        CHECK(scene.textures[3].lacks == 0 && scene.textures[4].lacks == 0 && scene.textures[5].lacks == 0);
        CHECK(scene.choice.LevelsOf(4096) == 4 && scene.choice.LevelsOf(256) == 0);
        // It stays so, without a wait that ends.
        scene.LookFor(room, 200000);
        CHECK(scene.textures[0].lacks == 3 && scene.textures[6].lacks == 6);
    }
}

/// A shortage of one look, or one that ends before two seconds, takes nothing from those in use.
void TestShortShortage() {
    Scene scene;
    scene.textures = { Texture(1024), Texture(1024) };

    for (int i = 0; i < 20; i++) {
        scene.Look(1000);
        scene.LookFor(PLENTY, 500);
        scene.LookFor(1000, 1750);
        scene.Look(PLENTY);
    }

    CHECK(scene.textures[0].lacks == 0 && !scene.choice.IsLimited());

    // A minute without a frame between two looks is one look.
    scene.Look(1000);
    scene.clock += 60000;
    scene.Look(1000);
    CHECK(scene.textures[0].lacks == 0);
}

void TestFocus() {
    Scene scene;
    scene.textures = { Texture(1024), Texture(1024, 30000) };
    scene.hasFocus = false;
    scene.LookFor(1000, 60000);
    CHECK(scene.textures[0].lacks == 0 && scene.textures[1].lacks == 4);

    // The two seconds start with the focus.
    scene.hasFocus = true;
    scene.LookFor(1000, 2000);
    CHECK(scene.textures[0].lacks == 0);
    scene.Look(1000);
    CHECK(scene.textures[0].lacks == 2);

    // There is room again: they need no focus to come back.
    scene.hasFocus = false;
    scene.LookFor(PLENTY, 61000);
    CHECK(scene.textures[0].lacks == 0 && scene.textures[1].lacks == 0);
}

/// From a moment of the clock: the limit goes down, up at once when there is room, and after a wait that doubles when that was too early.
void TestWaits(uint32_t clock) {
    Scene scene;
    scene.clock = clock;
    scene.textures = { Texture(1024) };
    // Between the bytes at 512 and those at 1024.
    const uint64_t tight = 1000000;

    scene.LookFor(tight, 2000);
    CHECK(scene.textures[0].lacks == 0);
    scene.Look(tight);
    CHECK(scene.textures[0].lacks == 1);
    scene.LookFor(tight, 30000);
    CHECK(scene.textures[0].lacks == 1);

    for (const uint32_t wait : { 0u, 10000u, 20000u, 40000u, 60000u, 60000u }) {
        const uint32_t lowered = scene.clock;
        uint32_t looks = 0;

        // A limit lowered again soon after it went up; the first one never had.
        while (scene.textures[0].lacks && looks++ < 1000) {
            scene.Look(PLENTY / 1024 / 1024 + 600000);
        }

        const uint32_t waited = scene.clock - lowered;
        CHECK(waited >= wait - std::min(wait, 500u) && waited <= wait + 1000);
        scene.LookFor(tight, 2250);
        CHECK(scene.textures[0].lacks == 1);
    }

    // Up for more than a minute: it was not too early.
    scene.LookFor(PLENTY, 200000);
    CHECK(scene.textures[0].lacks == 0);
    scene.LookFor(tight, 2250);
    CHECK(scene.textures[0].lacks == 1);
    scene.Look(1600000);
    CHECK(scene.textures[0].lacks == 0);
}

/// Without room to spare the limit does not go up: it would be lowered again.
void TestSpare() {
    Scene scene;
    scene.textures = { Texture(1024) };
    const uint64_t whole = scene.textures[0].bytes[0];
    scene.LookFor(whole - 1, 2250);
    CHECK(scene.textures[0].lacks == 1);
    scene.LookFor(whole, 100000);
    CHECK(scene.textures[0].lacks == 1);
    scene.LookFor(whole * 10 / 9 + 10, 1000);
    CHECK(scene.textures[0].lacks == 0);
}

/// The longest unused leave first, as many as it takes; none comes back before it is used, or before there is room for all.
void TestUnused() {
    Scene scene;

    for (uint32_t i = 0; i < 20; i++) {
        scene.textures.push_back(Texture(512, 11000 + (i * 7 % 20) * 1000));
    }

    const uint64_t one = Texture(512).bytes[0];
    const uint64_t kept = Texture(512).bytes[3];
    const uint64_t room = 8 * one + 12 * kept + 1000;
    scene.Look(room);
    uint32_t whole = 0;

    for (const LevelsCandidate& texture : scene.textures) {
        CHECK(texture.lacks == (texture.idle < 19000 ? 0 : 3));
        whole += texture.lacks == 0;
    }

    CHECK(whole == 8 && Bytes(scene.choice) <= room);
    scene.LookFor(room + 4 * one, 20000);
    CHECK(Bytes(scene.choice) == 8 * one + 12 * kept);

    // One of them is used again.
    size_t back = 0;

    while (!scene.textures[back].lacks) {
        back++;
    }

    scene.textures[back].idle = 0;
    scene.textures[back].unused = false;
    scene.Look(room + 4 * one);
    CHECK(scene.textures[back].lacks == 0);
    scene.Look(PLENTY);
    CHECK(Bytes(scene.choice) == 20 * one);
}

/// Of the same age, those that fit stay; of ages no counter tells apart too.
void TestSameAge() {
    Scene scene;
    scene.textures.assign(10, Texture(512, 4000000000u));
    const uint64_t one = Texture(512).bytes[0];
    const uint64_t kept = Texture(512).bytes[3];
    scene.Look(3 * one + 7 * kept + 5);
    CHECK(Bytes(scene.choice) == 3 * one + 7 * kept);
    scene.Look(0);
    CHECK(Bytes(scene.choice) == 10 * kept);
}

/// A texture the limit had lowered, and that is not used any more, keeps what it has when the limit goes up.
void TestKeepsWhatItHas() {
    Scene scene;
    scene.textures = { Texture(1024), Texture(1024), Texture(1024) };
    const uint64_t half = Texture(1024).bytes[1];
    const uint64_t whole = Texture(1024).bytes[0];
    scene.LookFor(3 * half + 100, 2250);
    CHECK(scene.textures[0].lacks == 1 && scene.textures[2].lacks == 1);
    scene.textures[2].idle = 11000;
    scene.textures[2].unused = true;
    // Room for the two in use, whole, and for the third as it is, but not for all three.
    scene.LookFor((2 * whole + half) * 10 / 9 + 1000, 1000);
    CHECK(scene.textures[0].lacks == 0 && scene.textures[1].lacks == 0 && scene.textures[2].lacks == 1);
    // And it leaves when that does not fit.
    scene.LookFor(2 * whole + half / 2, 1000);
    CHECK(scene.textures[0].lacks == 0 && scene.textures[2].lacks == 4);
}

/// Scenes at random, a card that gives more and less: the room is kept whenever it can be, and nothing goes under its floor.
void TestAnyCard() {
    std::mt19937 random(12340);

    for (int run = 0; run < 200; run++) {
        Scene scene;
        scene.clock = random();
        const uint32_t count = random() % 200;

        for (uint32_t i = 0; i < count; i++) {
            scene.textures.push_back(Texture(1u << (random() % 14), random() % 40000));
        }

        const uint64_t room = random() % 200000000;
        scene.LookFor(room, 3000);
        uint64_t least = 0;

        for (const LevelsCandidate& texture : scene.textures) {
            const uint32_t floor = texture.unused ? LevelsChoice::KEPT_SIDE : LevelsChoice::USED_SIDE;
            const uint32_t most = LevelsChoice::LevelsAbove(texture.side, floor);
            CHECK(texture.lacks <= most);
            least += texture.bytes[most];
        }

        CHECK(Bytes(scene.choice) <= std::max(room, least));
        const uint64_t bytes = Bytes(scene.choice);
        scene.LookFor(room, 5000);
        CHECK(Bytes(scene.choice) == bytes);
    }
}

/// Prints what a look at many textures takes; it is made in one frame, once all of them are gathered.
void TestCost() {
    using Clock = std::chrono::steady_clock;
    std::mt19937 random(1);

    for (const uint32_t count : { 3000u, 10000u, 30000u }) {
        std::vector<LevelsCandidate> textures;
        uint64_t whole = 0;

        for (uint32_t i = 0; i < count; i++) {
            textures.push_back(Texture(256u << (random() % 3), random() % 20000));
            whole += textures.back().bytes[0];
        }

        LevelsChoice choice;
        double add = 1e9;
        double choose = 1e9;

        for (uint32_t run = 0; run < 20; run++) {
            const Clock::time_point start = Clock::now();
            choice.Begin();

            for (const LevelsCandidate& texture : textures) {
                choice.Add(texture);
            }

            const Clock::time_point added = Clock::now();
            choice.Choose(whole / 8, run * LOOK, true);
            add = std::min(add, std::chrono::duration<double, std::milli>(added - start).count());
            choose = std::min(choose, std::chrono::duration<double, std::milli>(Clock::now() - added).count());
        }

        printf("%u textures: added in %.3f ms, chosen in %.3f ms\n", count, add, choose);
    }
}

} // namespace

int main() {
    TestSizes();
    TestFloor();
    TestShortShortage();
    TestFocus();
    TestWaits(0);
    TestWaits(5000);
    TestWaits(0xFFFFFFFFu - 40000);
    TestWaits(0xFFFFFFFFu - 1000);
    TestSpare();
    TestUnused();
    TestSameAge();
    TestKeepsWhatItHas();
    TestAnyCard();
    TestCost();
    printf("%s: %d failures\n", s_failed ? "FAILED" : "PASSED", s_failed);
    return s_failed;
}
