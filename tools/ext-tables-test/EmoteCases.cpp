// The rows of the animations and of the emotes, from files of both kinds made in code, and the answers of Animations.h:
// which row an id means, what each kind of row says, chains of fallbacks that come back, files that are not there or
// are damaged.
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>
#include "game/data/db2/Animations.h"
#include "game/data/db2/ClientTables.h"
#include "game/data/db2/TableRules.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitAnimationKinds.h"
#include "tools/ext-tables-test/Checks.h"
#include "tools/formats-test/Built.h"

using Bytes = std::vector<std::byte>;

/// A 3.3.5 file of numbers: rows of `columns` numbers, and its texts.
static Bytes StockFile(const std::vector<std::vector<uint32_t>>& rows, uint32_t columns, std::string_view texts) {
    Built::Writer w;

    for (const uint32_t number : { 0x43424457u, static_cast<uint32_t>(rows.size()), columns, columns * 4, static_cast<uint32_t>(texts.size()) }) {
        w.U32(number);
    }

    for (const std::vector<uint32_t>& row : rows) {
        for (const uint32_t value : row) {
            w.U32(value);
        }
    }

    w.Text(texts);
    return w.bytes;
}

struct Newer {
    uint32_t id, fallback;
    int32_t tier, behavior;
    uint32_t flags;
};

static Bytes NewerAnimations(const std::vector<Newer>& rows) {
    Built::Table table;
    table.layoutHash = AnimationRow::LAYOUT.hash;
    table.fields = { { Built::Store::Bits, 11 }, { Built::Store::SignedBits, 3, 1, false, true }, { Built::Store::SignedBits, 12, 1, false, true }, { Built::Store::Plain, 32, 2 } };
    Built::Section section;

    for (const Newer& row : rows) {
        section.rows.push_back({ row.id, { { row.fallback }, { static_cast<uint32_t>(row.tier) }, { static_cast<uint32_t>(row.behavior) }, { row.flags, 0 } }, { "", "", "", "" } });
    }

    table.sections = { section };
    return Built::Make(table);
}

struct NewerEmote {
    uint32_t id;
    int32_t anim;
    uint32_t flags, procedure, sound, kit;
};

static Bytes NewerEmotes(const std::vector<NewerEmote>& rows) {
    Built::Table table;
    table.layoutHash = EmoteRow::LAYOUT.hash;
    table.fields.assign(9, {});
    table.fields[0].text = true;
    table.fields[8].elements = 2;
    Built::Section section;

    for (const NewerEmote& row : rows) {
        section.rows.push_back({ row.id, { {}, { static_cast<uint32_t>(row.anim) }, { row.flags }, { row.procedure }, { 0 }, { row.sound }, { row.kit }, { 0xFFFFFFFF }, { 1, 2 } }, { "NEWER", "", "", "", "", "", "", "", "" } });
    }

    table.sections = { section };
    return Built::Make(table);
}

/// The animations of the 3.3.5 file: id, name, weapon flags, body flags, flags, fallback, behaviour, tier.
static Bytes StockAnimations() {
    const auto row = [](uint32_t id, uint32_t weapon, uint32_t body, uint32_t flags, uint32_t fallback, uint32_t behavior, uint32_t tier) { return std::vector<uint32_t>{ id, 1, weapon, body, flags, fallback, behavior, tier }; };
    return StockFile({ row(ANIM_STAND, 0, 0, 0, 0, 0, 0), row(ANIM_DEATH, 0x4, 0x80, 0x10, 2, 1, 0), row(2, 0x10, 0, 0x20, 1, 2, 0), row(ANIM_WALK, 0x20, 0x80, 0, 2, 4, 0), row(230, 0, 0, 0, 0, 4, 3), row(ANIM_ATTACK_BOW, 0, 0, 0, 0, ANIM_ATTACK_BOW, 0) }, 8, std::string_view("\0Stock\0", 7));
}

static Bytes StockEmotes() {
    return StockFile({ { 1, 1, 60, EMOTE_FLAG_TALK, 0, 0, 0 }, { 3, 1, 70, EMOTE_FLAG_QUESTION | EMOTE_FLAG_REQUIRES_STANDING, 2, 0, 3202 }, { 5, 1, 5, 0, 1, 4, 11 } }, 7, std::string_view("\0Stock\0", 7));
}

template <class Row>
static bool Load(Formats::Table<Row>& table, std::vector<Bytes> files, size_t* refusedCount = nullptr) {
    std::vector<Formats::TableSource> sources;
    std::vector<Formats::ReadReport> refused;

    for (Bytes& file : files) {
        sources.push_back({ "file " + std::to_string(sources.size()), std::move(file) });
    }

    table = Formats::Table<Row>();
    const bool read = table.Load(std::move(sources), TableRules::NewerWins<Row>(), refused);

    if (refusedCount) {
        *refusedCount = refused.size();
    }

    Animations::Load();
    return read;
}

/// How many steps a walk makes before it ends; more than `most`: it does not end.
static uint32_t Steps(uint32_t id, uint32_t most) {
    Animations::Fallbacks fallbacks(id);
    uint32_t steps = 0;

    while (steps <= most && fallbacks.Next()) {
        steps++;
    }

    return steps;
}

static void StockAlone() {
    Case("emotes: the 3.3.5 files alone");
    CHECK(Load(g_animationTable, { StockAnimations() }) && Load(g_emoteTable, { StockEmotes() }));
    CHECK(Animations::Count() == 506 && !strcmp(Animations::NameOf(ANIM_WALK), "Stock"));
    CHECK(Animations::BehaviorOf(230) == ANIM_WALK && Animations::BehaviorOf(3) == ANIM_COUNT && Animations::BehaviorOf(static_cast<uint32_t>(INVALID_ANIMATION)) == ANIM_COUNT);
    CHECK(Animations::StopsMovement(ANIM_DEATH) && Animations::StopsMovement(ANIM_WALK) && !Animations::StopsMovement(ANIM_STAND) && !Animations::StopsMovement(3));
    CHECK(Animations::WeaponsOf(ANIM_DEATH).awayAtOnce && Animations::WeaponsOf(2).away && Animations::WeaponsOf(ANIM_WALK).drawn && !Animations::WeaponsOf(ANIM_STAND).away);
    CHECK(Animations::FallbackPlaysBackwards(*Animations::Find(ANIM_DEATH)) && !Animations::FallbackHoldsLastFrame(*Animations::Find(ANIM_DEATH)) && Animations::FallbackHoldsLastFrame(*Animations::Find(2)));
    uint32_t id = 0;
    CHECK(Animations::FindForm(ANIM_WALK, 0, &id) && id == ANIM_WALK);
    CHECK(Animations::FindForm(ANIM_WALK, 3, &id) && id == 230);
    CHECK(Animations::FindForm(230, 0, &id) && id == 230);
    CHECK(!Animations::FindForm(ANIM_WALK, 1, &id) && !Animations::FindForm(3, 0, &id) && !Animations::FindForm(ANIM_COUNT, 0, &id));
    CHECK(IsBowAnim(ANIM_ATTACK_BOW) && !IsBowAnim(ANIM_STAND) && IsUpperBodyAnim(ANIM_ATTACK_BOW));
    // 1 and 2 are each the fallback of the other: the walk ends.
    CHECK(Steps(ANIM_DEATH, 10) <= 4 && Steps(ANIM_STAND, 10) == 0 && Steps(230, 10) == 1);
    const EmoteRow* question = Emotes::Find(3);
    CHECK(question && Emotes::AnimationOf(*question) == 70 && Emotes::Has(*question, EMOTE_FLAG_QUESTION) && !Emotes::Has(*question, EMOTE_FLAG_TALK));
    CHECK(question && Emotes::ProcedureOf(*question) == EMOTESPECPROC_EMOTESTATEHANDLER && Emotes::SoundOf(*question) == 3202 && Emotes::StockSoundOf(*question) == 3202 && !question->visualKitId);
    CHECK(Emotes::FirstTalk(EMOTE_FLAG_TALK) == Emotes::Find(1) && Emotes::FirstTalk(EMOTE_FLAG_QUESTION) == question && !Emotes::FirstTalk(EMOTE_FLAG_LAUGH));
    CHECK(!Emotes::Find(2) && Emotes::Find(5)->specProcParam == 4);
}

static void Both() {
    Case("emotes: rows of both files");
    CHECK(Load(g_animationTable, { StockAnimations(), NewerAnimations({
        { ANIM_DEATH, 600, 0, 1, AnimationRow::FALLBACK_HOLDS_END | AnimationRow::READY },
        { 600, 700, 0, 600, AnimationRow::UPPER_BODY | AnimationRow::BOW | AnimationRow::WEAPONS_DRAWN },
        { 700, 800, 0, 700, AnimationRow::UPPER_BODY | AnimationRow::BOW | AnimationRow::READY },
        { 800, 600, 0, 800, AnimationRow::DEAD_OR_DYING | AnimationRow::MELEE_ATTACK },
        { ANIM_ATTACK_BOW, 0, 0, ANIM_ATTACK_BOW, 0 },
    }) }));
    CHECK(Load(g_emoteTable, { StockEmotes(), NewerEmotes({ { 3, 1014, 0x2000, 2, 45174, 0 }, { 9, -1, EMOTE_FLAG_TALK, 2, 0, 77 } }) }));
    CHECK(Animations::Count() == 0x10000);

    // The newer row is the row; what it does not say, the movement, is asked of the other. A name is of the 3.3.5 file.
    const AnimationRow* death = Animations::Find(ANIM_DEATH);
    CHECK(death && death->fallback == 600 && death->flags[0] && !death->stockBodyFlags && !death->stockFallbackFlags && !*death->name);
    CHECK(Animations::StopsMovement(ANIM_DEATH) && !strcmp(Animations::NameOf(ANIM_DEATH), "Stock") && !*Animations::NameOf(600));
    CHECK(death && !Animations::FallbackPlaysBackwards(*death) && Animations::FallbackHoldsLastFrame(*death) && !Animations::WeaponsOf(ANIM_DEATH).awayAtOnce);
    // An id of the 3.3.5 file alone is wholly its row.
    CHECK(Animations::WeaponsOf(ANIM_WALK).drawn && Animations::StopsMovement(ANIM_WALK) && Animations::Find(2)->stockFallbackFlags == 0x20);
    CHECK(Animations::WeaponsOf(600).drawn && Animations::BehaviorOf(600) == 600);

    // The kinds of behaviours the client has no list for.
    CHECK(IsUpperBodyAnim(600) && IsBowAnim(600) && IsRangedWeaponAnim(600) && !IsRifleAnim(600) && !IsMeleeAttackAnim(600));
    CHECK(IsUpperBodyAnim(700) && !IsBowAnim(700) && IsDeadOrDyingAnim(800) && IsMeleeAttackAnim(800) && !IsDeadOrDyingAnim(600));
    CHECK(IsBowAnim(ANIM_ATTACK_BOW) && IsUpperBodyAnim(ANIM_ATTACK_BOW) && !IsUpperBodyAnim(ANIM_DEATH));

    // 1, 600, 700, 800, 600...: the walk goes through each, and ends.
    bool seen[3] = {};
    Animations::Fallbacks fallbacks(ANIM_DEATH);

    for (uint32_t steps = 0; steps < 20 && fallbacks.Next(); steps++) {
        seen[0] |= fallbacks.Id() == 600;
        seen[1] |= fallbacks.Id() == 700;
        seen[2] |= fallbacks.Id() == 800;
    }

    CHECK(seen[0] && seen[1] && seen[2] && Steps(ANIM_DEATH, 20) <= 12);
    // An animation no table describes is itself.
    uint32_t id = 0;
    CHECK(Animations::FindForm(1240, 0, &id) && id == 1240 && !Animations::FindForm(1240, 3, &id) && Steps(1240, 5) == 0 && !IsUpperBodyAnim(1240));

    const EmoteRow* three = Emotes::Find(3);
    const EmoteRow* nine = Emotes::Find(9);
    CHECK(three && Emotes::AnimationOf(*three) == 1014 && Emotes::Has(*three, EMOTE_FLAG_SUPPRESS_STATE_ON_INTERACTION) && !Emotes::Has(*three, EMOTE_FLAG_QUESTION));
    CHECK(three && Emotes::SoundOf(*three) == 45174 && Emotes::StockSoundOf(*three) == 3202 && !three->soundId && three->classMask == -1 && three->raceMasks[1] == 2);
    CHECK(nine && Emotes::AnimationOf(*nine) == ANIM_STAND && nine->animId == -1 && nine->visualKitId == 77 && !Emotes::StockSoundOf(*nine));
    CHECK(Emotes::FirstTalk(EMOTE_FLAG_TALK) == Emotes::Find(1) && !Emotes::FirstTalk(EMOTE_FLAG_QUESTION));
}

/// An id past those of the 3.3.5 file whose row names another behaviour is still itself in its own form; an older id is not.
static void NewerForms() {
    Case("emotes: newer rows of a behaviour that is another id");
    CHECK(Load(g_animationTable, { StockAnimations(), NewerAnimations({ { 1861, 0, 0, 1860, 0 }, { 1863, 0, 3, 1860, 0 }, { 3, 0, 0, ANIM_WALK, 0 } }) }));
    uint32_t id = 0;
    CHECK(Animations::FindForm(1861, 0, &id) && id == 1861 && !Animations::FindForm(1861, 3, &id));
    CHECK(Animations::FindForm(1863, 3, &id) && id == 1863);
    CHECK(Animations::FindForm(1860, 0, &id) && id == 1861 && Animations::FindForm(1860, 3, &id) && id == 1863);
    CHECK(!Animations::FindForm(3, 0, &id) && Animations::FindForm(ANIM_WALK, 0, &id) && id == ANIM_WALK);
}

static void LongChains() {
    Case("emotes: a chain through every id, and one that comes back at its end");
    std::vector<Newer> rows;

    for (uint32_t id = 1; id < 2000; id++) {
        rows.push_back({ id, id + 1, 0, static_cast<int32_t>(id), 0 });
    }

    rows.push_back({ 2000, 2000, 0, 2000, 0 });
    CHECK(Load(g_animationTable, { NewerAnimations(rows) }) && Steps(1, 5000) == 1999);
    rows.back().fallback = 1;
    CHECK(Load(g_animationTable, { NewerAnimations(rows) }));
    const uint32_t steps = Steps(1, 10000);
    CHECK(steps >= 1999 && steps < 10000);
}

/// Everything the game asks, of every id: nothing is outside of its rows, and every walk ends.
static void AskAll() {
    for (uint32_t id = 0; id < 2100; id++) {
        uint32_t form = 0;
        CHECK(!Animations::FindForm(id, 0, &form) || form < static_cast<uint32_t>(ANIM_COUNT) || Animations::Find(form));
        CHECK(Steps(id, 100000) <= 100000);
        Animations::WeaponsOf(id);
        Animations::StopsMovement(id);
        Animations::NameOf(id);
        IsUpperBodyAnim(id);

        if (const EmoteRow* emote = Emotes::Find(id)) {
            CHECK(strlen(emote->slashCommand) < 100000);
            Emotes::SoundOf(*emote);
            Emotes::StockSoundOf(*emote);
        }
    }

    Emotes::FirstTalk(EMOTE_FLAG_TALK);
}

static void Damaged() {
    Case("emotes: files that are not there, and damaged files");
    CHECK(!Load(g_animationTable, {}) && !Load(g_emoteTable, {}));
    CHECK(!Animations::Find(0) && !Emotes::Find(1) && Animations::Count() == 506 && Animations::BehaviorOf(0) == ANIM_COUNT);
    AskAll();

    const Bytes animations = NewerAnimations({ { 1, 600, 0, 1, 0 }, { 600, 1, 0, 600, 1u << 16 } });
    const Bytes emotes = NewerEmotes({ { 3, 1014, 0x2000, 2, 45174, 5 }, { 9, -1, 8, 2, 0, 77 } });

    // A cut file is refused, and the rows of the 3.3.5 file are the ones the game has.
    for (size_t size = 0; size < animations.size(); size += 7) {
        size_t refused = 0;
        CHECK(Load(g_animationTable, { StockAnimations(), Bytes(animations.begin(), animations.begin() + static_cast<ptrdiff_t>(size)) }, &refused));
        CHECK(refused == 1 && Animations::Find(ANIM_WALK) && Animations::Find(ANIM_DEATH)->fallback == 2);
    }

    // Any number of the file made large, or changed by one bit: it is refused or read, and every question has an answer.
    for (int which = 0; which < 2; which++) {
        const Bytes& whole = which ? emotes : animations;

        for (size_t at = 0; at + 4 <= whole.size(); at += 4) {
            for (const uint32_t value : { 0xFFFFFFFFu, 0x7FFFFFFFu, 0x00010000u }) {
                Bytes damaged = whole;
                Built::Set32(damaged, at, value);

                if (which) {
                    Load(g_emoteTable, { StockEmotes(), damaged });
                    CHECK(Emotes::Find(1) != nullptr);
                } else {
                    Load(g_animationTable, { StockAnimations(), damaged });
                    CHECK(Animations::Find(ANIM_WALK) != nullptr);
                }

                if (at % 16 == 0) {
                    AskAll();
                }
            }
        }
    }
}

void EmoteCases() {
    StockAlone();
    Both();
    NewerForms();
    LongChains();
    Damaged();
    Load(g_animationTable, {});
    Load(g_emoteTable, {});
}
