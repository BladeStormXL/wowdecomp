// The table "looks" over the lists the client keeps: the rows of the choices are made here, and the character is a
// component without a model, which has all the lists are judged on and nothing to draw.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>
// The test fills tables and a component by hand, which only their own code does otherwise.
#define private public
#include "engine/formats/tables/Table.h"
#include "game/entities/appearance/CharacterComponent.h"
#undef private
#include "game/data/tables/ClientTables.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/entities/appearance/NewerCharacter.h"
#include "game/extensions/Common.h"
#include "tools/ext-tables-test/Checks.h"

static const ext_looks_api& s_api = ExtensionTables::g_looks;

using Choices = std::vector<ext_look_choice>;
using Numbers = std::vector<uint32_t>;

constexpr uint64_t PLAYER = 0x1234;
constexpr uint64_t OTHER = 0x5678;

/// The model of the character, with two options, and another model with one.
constexpr uint32_t MODEL = 1, OTHER_MODEL = 2;
constexpr uint32_t SKIN = 10, FACE = 11, OTHER_SKIN = 20;
constexpr uint32_t PALE = 100, DARK = 101, PLAIN_FACE = 110, FACE_OF_DARK = 111, PALE_OF_OTHER = 200;

template <class Row>
static void Fill(Formats::Table<Row>& table, std::vector<Row> rows) {
    std::vector<uint32_t> ids;

    for (const Row& row : rows) {
        ids.push_back(row.id);
    }

    table.m_kinds.assign(rows.size(), Formats::SourceKind::Modern);
    table.m_rows = std::move(rows);
    table.m_index.Build(ids);
}

static CharacterModelRow Model(uint32_t id) {
    CharacterModelRow row;
    row.id = id;
    return row;
}

static void FillTables() {
    constexpr uint32_t NEEDS_DARK = 5;
    CharacterRequirementRow needsDark;
    needsDark.id = NEEDS_DARK;
    needsDark.type = CharacterRequirementRow::TYPE::PLAYER;
    Fill<CharacterModelRow>(g_characterModelTable, { Model(MODEL), Model(OTHER_MODEL) });
    Fill<CharacterOptionRow>(g_characterOptionTable, { { SKIN, MODEL, 1 }, { FACE, MODEL, 2 }, { OTHER_SKIN, OTHER_MODEL, 1 } });
    Fill<CharacterChoiceRow>(g_characterChoiceTable, { { PALE, SKIN, 0, 1 }, { DARK, SKIN, 0, 2 }, { PLAIN_FACE, FACE, 0, 1 }, { FACE_OF_DARK, FACE, NEEDS_DARK, 2 }, { PALE_OF_OTHER, OTHER_SKIN, 0, 1 } });
    Fill<CharacterRequirementRow>(g_characterRequirementTable, { needsDark });
    Fill<CharacterRequiredChoiceRow>(g_characterRequiredChoiceTable, { { 1, NEEDS_DARK, DARK } });
    CharacterLooks::Load();
}

namespace {

/// A character of a subject. Its memory is zero before the constructor, as that of the client's is.
struct TestCharacter {
    static void operator delete(void* memory) {
        free(memory);
    }

    static void* operator new(size_t size) {
        return calloc(1, size);
    }

    CCharacterComponent component;

    TestCharacter(uint64_t subject, bool isNewer) {
        CharacterPreferences& preferences = this->component.m_data.preferences;
        preferences.m_raceID = 2;
        preferences.m_sexID = 1;
        preferences.m_classId = 7;

        if (isNewer) {
            this->component.m_newer = std::make_unique<NewerCharacter>();
            this->component.m_newer->model = g_characterModelTable.Find(MODEL);
            // Nobody asks the file of its model whether it is whole.
            this->component.m_newer->damaged = true;
        }

        this->component.Follow({ CharacterSubject::Kind::Itself, subject });
    }

    /// The look asked for is there, whole, as the drawing says it.
    void Show() {
        NewerCharacter& newer = *this->component.m_newer;
        const uint32_t revision = CharacterChoices::RevisionOf(this->component.m_data.subject.guid);
        const bool first = !std::exchange(newer.shown, true);
        const bool otherList = std::exchange(newer.shownRevision, revision) != revision;
        CharacterChoices::Shown(this->component, first, otherList);
    }
};

} // namespace

static uint32_t Set(uint64_t subject, const Choices& choices) {
    return s_api.set(subject, choices.data(), static_cast<uint32_t>(choices.size()));
}

static ext_look_state StateOf(uint64_t subject) {
    ext_look_state state;
    memset(&state, 0xCD, sizeof(state));
    CHECK(s_api.state(subject, &state, sizeof(state)) == 1);
    return state;
}

static bool IsAll(const ext_look_state& state, const std::array<uint32_t, 10>& expected) {
    return !memcmp(&state, expected.data(), sizeof(state));
}

static Numbers FatesOf(uint64_t subject) {
    Numbers fates(EXT_LOOK_CHOICES_MAX, 0xCDCDCDCD);
    fates.resize(s_api.list(subject, nullptr, fates.data(), EXT_LOOK_CHOICES_MAX));
    return fates;
}

/// The choices of an answer, `count` as the function gave it.
static Numbers ChoicesOf(const Choices& answer, uint32_t count) {
    Numbers choices;

    for (const ext_look_choice& one : std::span(answer).first(std::min<size_t>(count, answer.size()))) {
        choices.push_back(one.choice);
    }

    return choices;
}

static Numbers ShownOf(uint64_t subject) {
    Choices look(8);
    const uint32_t count = s_api.shown(subject, look.data(), static_cast<uint32_t>(look.size()));
    return ChoicesOf(look, count);
}

namespace {

struct News {
    uint64_t subject;
    uint32_t revision;
    std::string taint;

    bool operator==(const News&) const = default;
};

} // namespace

static std::vector<News> s_news;
static uint32_t s_setWhileTold;

static void OnShown(uint64_t subject, uint32_t revision) {
    // What a script leaves behind in here is not for the code that was interrupted.
    s_news.push_back({ subject, revision, lua_tainted ? lua_tainted : "" });

    if (s_setWhileTold) {
        const ext_look_choice choice = { 0, std::exchange(s_setWhileTold, 0) };
        const size_t told = s_news.size();
        CHECK(s_api.set(subject, &choice, 1) > revision && s_news.size() == told);
    }
}

void ShowLook() {
    const std::unique_ptr<TestCharacter> character(new TestCharacter(PLAYER, true));
    character->Show();
    CharacterChoices::GoOn();
}

void LooksCases() {
    Case("looks: no list while no table is read");
    {
        const ext_look_choice pale = { SKIN, PALE };
        CHECK(s_api.struct_size == 56 && s_api.version == 1);
        CHECK(s_api.set(PLAYER, &pale, 1) == 0 && s_api.set(PLAYER, nullptr, 0) == 0 && s_api.clear(PLAYER) == 0);
        CHECK(IsAll(StateOf(PLAYER), {}) && s_api.list(PLAYER, nullptr, nullptr, 0) == 0 && s_api.shown(PLAYER, nullptr, 0) == 0);
    }

    FillTables();

    Case("looks: a list for a subject nobody of is there, and wrong uses");
    {
        const Choices many(EXT_LOOK_CHOICES_MAX + 1, { SKIN, PALE });
        CHECK(s_api.set(PLAYER, nullptr, 3) == 0 && Set(PLAYER, many) == 0 && s_api.set(PLAYER, many.data(), 0xFFFFFFFF) == 0);
        // Never given a list: nothing to clear.
        CHECK(s_api.set(PLAYER, many.data(), 0) == 0 && s_api.clear(PLAYER) == 0 && IsAll(StateOf(PLAYER), {}));

        Choices given = { { SKIN, DARK }, { 0, FACE_OF_DARK } };
        const uint32_t first = Set(PLAYER, given);
        // The list was copied.
        given[0].choice = 0;
        CHECK(first > 0 && IsAll(StateOf(PLAYER), { first }));
        CHECK(FatesOf(PLAYER) == Numbers({ EXT_LOOK_NOT_JUDGED, EXT_LOOK_NOT_JUDGED }) && s_api.shown(PLAYER, nullptr, 0) == 0);
        Choices list(3, { 7, 7 });
        CHECK(s_api.list(PLAYER, list.data(), nullptr, 3) == 2);
        CHECK(list[0].option == SKIN && list[0].choice == DARK && list[1].option == 0 && list[1].choice == FACE_OF_DARK && list[2].option == 7);

        // Not more than there is room for, and still the whole count.
        list.assign(3, { 7, 7 });
        Numbers fates(3, 7);
        CHECK(s_api.list(PLAYER, list.data(), fates.data(), 1) == 2 && list[0].choice == DARK && list[1].choice == 7 && fates == Numbers({ EXT_LOOK_NOT_JUDGED, 7, 7 }));
        CHECK(s_api.list(PLAYER, list.data() + 1, fates.data() + 1, 0) == 2 && list[1].choice == 7 && fates[1] == 7);

        // Every subject has its own list, and the revisions are of all of them.
        CHECK(Set(OTHER, Choices(EXT_LOOK_CHOICES_MAX, { SKIN, PALE })) == first + 1 && s_api.list(OTHER, nullptr, nullptr, 0) == EXT_LOOK_CHOICES_MAX);
        CHECK(StateOf(PLAYER).revision == first && StateOf(~0ull).revision == 0);

        CHECK(s_api.state(PLAYER, nullptr, sizeof(ext_look_state)) == 0);
        ext_look_state state;
        memset(&state, 0xCD, sizeof(state));
        CHECK(s_api.state(PLAYER, &state, 0) == 1 && state.revision == 0xCDCDCDCD);
        CHECK(s_api.state(PLAYER, &state, 4) == 1 && state.revision == first && state.shown_revision == 0xCDCDCDCD);
        // A caller of a later header: what this client does not know stays as it was.
        std::array<ext_look_state, 2> larger;
        memset(larger.data(), 0xCD, sizeof(larger));
        CHECK(s_api.state(PLAYER, larger.data(), sizeof(larger)) == 1 && larger[0].revision == first && larger[0].kept_count == 0 && larger[1].revision == 0xCDCDCDCD);

        const uint32_t cleared = s_api.clear(PLAYER);
        CHECK(cleared == first + 2 && s_api.clear(PLAYER) == cleared && s_api.set(PLAYER, nullptr, 0) == cleared && StateOf(PLAYER).revision == cleared && s_api.list(PLAYER, nullptr, nullptr, 0) == 0);
        s_api.clear(OTHER);
    }

    Case("looks: judged on the character");
    {
        // The list is there first: the character comes with it.
        const uint32_t before = Set(PLAYER, { { SKIN, DARK }, { FACE, FACE_OF_DARK } });
        const std::unique_ptr<TestCharacter> character(new TestCharacter(PLAYER, true));
        CHECK(IsAll(StateOf(PLAYER), { before, 0, 1, 1, MODEL, 2, 1, 7, 2, 2 }));
        CHECK(FatesOf(PLAYER) == Numbers({ EXT_LOOK_KEPT, EXT_LOOK_KEPT }) && ShownOf(PLAYER) == Numbers({ DARK, FACE_OF_DARK }));
        character->Show();
        CHECK(StateOf(PLAYER).shown_revision == before);

        // The face goes with the other skin only. The old look stays for now.
        const uint32_t needs = Set(PLAYER, { { 0, PALE }, { 0, FACE_OF_DARK } });
        CHECK(IsAll(StateOf(PLAYER), { needs, before, 1, 1, MODEL, 2, 1, 7, 2, 1 }));
        CHECK(FatesOf(PLAYER) == Numbers({ EXT_LOOK_KEPT, EXT_LOOK_NEEDS_CHOICE }) && ShownOf(PLAYER) == Numbers({ PALE, PLAIN_FACE }));

        Set(PLAYER, { { SKIN, PALE }, { FACE, DARK }, { 0, 999 }, { 0, PALE_OF_OTHER }, { SKIN, DARK } });
        CHECK(FatesOf(PLAYER) == Numbers({ EXT_LOOK_DUPLICATE_OPTION, EXT_LOOK_OPTION_MISMATCH, EXT_LOOK_UNKNOWN_CHOICE, EXT_LOOK_OTHER_MODEL, EXT_LOOK_KEPT }));
        CHECK(StateOf(PLAYER).kept_count == 1 && ShownOf(PLAYER) == Numbers({ DARK, PLAIN_FACE }));
        Choices look(2, { 7, 7 });
        CHECK(s_api.shown(PLAYER, look.data(), 1) == 2 && look[0].option == SKIN && look[0].choice == DARK && look[1].option == 7);

        // The same choices, in another order, named or not: nothing changes, the entries first given stay.
        const uint32_t dark = Set(PLAYER, { { SKIN, DARK }, { FACE, PLAIN_FACE } });
        CHECK(Set(PLAYER, { { 0, PALE }, { 0, PLAIN_FACE }, { 0, DARK } }) == dark && s_api.list(PLAYER, nullptr, nullptr, 0) == 2);

        // Another one of the subject that came with a 3.3.5 model: it is the character now, and the first one again after it.
        {
            const std::unique_ptr<TestCharacter> stock(new TestCharacter(PLAYER, false));
            CHECK(IsAll(StateOf(PLAYER), { dark, 0, 1, 0, 0, 2, 1, 7, 2, 0 }));
            CHECK(FatesOf(PLAYER) == Numbers({ EXT_LOOK_NOT_JUDGED, EXT_LOOK_NOT_JUDGED }) && s_api.shown(PLAYER, nullptr, 0) == 0);
        }

        CHECK(StateOf(PLAYER).newer == 1);
        s_api.clear(PLAYER);
        CHECK(StateOf(PLAYER).set_count == 0 && ShownOf(PLAYER) == Numbers({ PALE, PLAIN_FACE }));
        CharacterChoices::GoOn();
    }

    Case("looks: what is told of a look that is shown");
    {
        s_news.clear();
        s_api.set_shown(OnShown);
        // Another thread does not take it away.
        std::thread([] { s_api.set_shown(nullptr); }).join();
        const uint32_t before = Set(EXT_LOOK_CREATION, { { 0, DARK } });
        const std::unique_ptr<TestCharacter> character(new TestCharacter(EXT_LOOK_CREATION, true));
        CharacterChoices::GoOn();
        CHECK(s_news.empty());
        // Told while the code of an addon runs: its taint is not seen, and is there again after.
        character->Show();
        CHECK(s_news.empty());
        const ExtensionTables::Taint found = ExtensionTables::TaintNow();
        ExtensionTables::TaintSet({ "Addon", 1, 1 });
        CharacterChoices::GoOn();
        const ExtensionTables::Taint after = ExtensionTables::TaintNow();
        ExtensionTables::TaintSet(found);
        CHECK(after.tainted && !strcmp(after.tainted, "Addon") && after.expected == 1 && after.closure == 1);
        CHECK(s_news == std::vector<News>({ { EXT_LOOK_CREATION, before, "" } }));

        // The same look again, as after an item is put on, is not told.
        character->Show();
        CharacterChoices::GoOn();
        CHECK(s_news.size() == 1);

        // Set from inside the function: told later.
        s_news.clear();
        const uint32_t pale = Set(EXT_LOOK_CREATION, { { 0, PALE } });
        s_setWhileTold = DARK;
        character->Show();
        CharacterChoices::GoOn();
        CHECK(s_news.size() == 1 && s_news[0].revision == pale && StateOf(EXT_LOOK_CREATION).revision > pale && StateOf(EXT_LOOK_CREATION).shown_revision == pale);
        character->Show();
        CharacterChoices::GoOn();
        CHECK(s_news.size() == 2 && s_news[1].revision == StateOf(EXT_LOOK_CREATION).revision);

        s_api.set_shown(nullptr);
        s_api.clear(EXT_LOOK_CREATION);
        character->Show();
        CharacterChoices::GoOn();
        CHECK(s_news.size() == 2);
    }
}
