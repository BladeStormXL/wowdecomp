#include "game/entities/appearance/CharacterChoices.h"
#include <algorithm>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>
#include "game/data/tables/CreatureLooks.h"
#include "game/entities/appearance/CharacterComponent.h"

// See CharacterChoices.h.

namespace {

struct Given {
    std::vector<GivenChoice> choices;
    uint32_t revision = 0;
};

/// What was shown and is still to be told.
struct News {
    CCharacterComponent* component;
    uint64_t subject;
    uint32_t revision;
    /// Whether the function of SetShown is told, and the owner of the component, which may have copies of the old look.
    bool toFunction;
    bool toOwner;
};

std::unordered_map<uint64_t, Given> s_lists;
uint32_t s_revision = 0;
/// The characters that follow a subject, in the order they came.
std::vector<CCharacterComponent*> s_characters;
std::vector<News> s_news;
/// Those being told.
std::vector<News> s_told;
void (*s_shown)(uint64_t subject, uint32_t revision) = nullptr;

/// What a list asks for: the last choice named for each option, apart from the entries that name none or a wrong one.
std::map<std::pair<uint32_t, bool>, uint32_t> MeaningOf(std::span<const GivenChoice> choices) {
    std::map<std::pair<uint32_t, bool>, uint32_t> meaning;

    for (const GivenChoice& one : choices) {
        const uint32_t option = CharacterLooks::OptionOf(one.choice);
        const bool isRight = option && (!one.option || one.option == option);
        meaning[{ isRight ? option : one.option, isRight }] = one.choice;
    }

    return meaning;
}

/// The character itself: of several, the last one that came.
CCharacterComponent* CharacterOf(uint64_t subject) {
    const auto found = std::find_if(s_characters.rbegin(), s_characters.rend(), [subject](const CCharacterComponent* one) { return one->m_data.subject.kind == CharacterSubject::Kind::Itself && one->m_data.subject.guid == subject; });
    return found == s_characters.rend() ? nullptr : *found;
}

/// Puts a list in place of the one of the subject, and has its characters follow it.
uint32_t Change(uint64_t subject, std::span<const GivenChoice> choices) {
    Given& given = s_lists[subject];
    // A new vector: an empty one gives the memory back.
    given.choices = std::vector<GivenChoice>(choices.begin(), choices.end());
    given.revision = ++s_revision;

    for (CCharacterComponent* character : s_characters) {
        if (character->m_data.subject.guid == subject) {
            character->FollowChoices();
        }
    }

    return given.revision;
}

} // namespace

uint32_t CharacterChoices::Set(uint64_t subject, const GivenChoice* choices, uint32_t count) {
    if ((!choices && count) || count > LONGEST || !CharacterLooks::HasChoices()) {
        return 0;
    }

    if (!count) {
        return Clear(subject);
    }

    const std::span<const GivenChoice> list(choices, count);
    const auto present = s_lists.find(subject);

    if (present != s_lists.end() && !present->second.choices.empty() && MeaningOf(present->second.choices) == MeaningOf(list)) {
        return present->second.revision;
    }

    return Change(subject, list);
}

uint32_t CharacterChoices::Clear(uint64_t subject) {
    const auto present = s_lists.find(subject);

    if (present == s_lists.end()) {
        return 0;
    }

    return present->second.choices.empty() ? present->second.revision : Change(subject, {});
}

CharacterChoices::State CharacterChoices::Read(uint64_t subject) {
    State state;
    state.revision = RevisionOf(subject);
    const CCharacterComponent* character = CharacterOf(subject);

    if (!character) {
        return state;
    }

    const CharacterModelRow* model = character->GetNewerModel();
    const CharacterPreferences& preferences = character->m_data.preferences;
    state.shownRevision = character->GetShownRevision();
    state.isDrawn = true;
    state.isNewer = model != nullptr;
    state.modelId = model ? model->id : 0;
    state.raceId = preferences.m_raceID;
    state.sexId = preferences.m_sexID;
    state.classId = preferences.m_classId;
    ChoiceFate fates[LONGEST];
    state.setCount = List(subject, nullptr, fates, LONGEST);
    state.keptCount = static_cast<uint32_t>(std::count(fates, fates + state.setCount, ChoiceFate::Kept));
    return state;
}

uint32_t CharacterChoices::List(uint64_t subject, GivenChoice* out, ChoiceFate* fates, uint32_t capacity) {
    const std::span<const GivenChoice> list = Of(subject);
    const size_t written = std::min<size_t>(list.size(), capacity);

    if (out) {
        std::copy_n(list.begin(), written, out);
    }

    if (fates) {
        std::vector<ChoiceFate> judged(list.size(), ChoiceFate::NotJudged);
        const CCharacterComponent* character = CharacterOf(subject);

        if (const CharacterModelRow* model = character ? character->GetNewerModel() : nullptr) {
            CharacterLooks::Judge(*model, ValuesOf(character->m_data.preferences), list, judged);
        }

        std::copy_n(judged.begin(), written, fates);
    }

    return static_cast<uint32_t>(list.size());
}

uint32_t CharacterChoices::Look(uint64_t subject, GivenChoice* out, uint32_t capacity) {
    const CCharacterComponent* character = CharacterOf(subject);
    const CharacterModelRow* model = character ? character->GetNewerModel() : nullptr;

    if (!model) {
        return 0;
    }

    const std::vector<GivenChoice> look = CharacterLooks::Judge(*model, ValuesOf(character->m_data.preferences), Of(subject), {});

    if (out) {
        std::copy_n(look.begin(), std::min<size_t>(look.size(), capacity), out);
    }

    return static_cast<uint32_t>(look.size());
}

void CharacterChoices::SetShown(void (*function)(uint64_t subject, uint32_t revision)) {
    s_shown = function;
}

void CharacterChoices::Forget() {
    s_lists.clear();
    s_shown = nullptr;
}

std::span<const GivenChoice> CharacterChoices::Of(uint64_t subject) {
    const auto present = s_lists.find(subject);
    return present == s_lists.end() ? std::span<const GivenChoice>() : present->second.choices;
}

uint32_t CharacterChoices::RevisionOf(uint64_t subject) {
    const auto present = s_lists.find(subject);
    return present == s_lists.end() ? 0 : present->second.revision;
}

CharacterValues CharacterChoices::ValuesOf(const CharacterPreferences& preferences) {
    CharacterValues values;
    values.raceId = preferences.m_raceID;
    values.sexId = preferences.m_sexID;
    values.classId = preferences.m_classId;
    values.skin = preferences.m_skinID;
    values.face = preferences.m_faceId;
    values.hairStyle = preferences.m_hairStyleId;
    values.hairColor = preferences.m_hairColorId;
    values.facialHair = preferences.m_facialHairId;
    return values;
}

const CreatureModelRow* CharacterChoices::BodyOf(uint64_t subject, const CharacterPreferences& preferences, const CreatureModelRow* usual) {
    const CharacterModelRow* model = CharacterLooks::OfBody(usual);
    const CreatureModelRow* body = model ? CharacterLooks::BodyOf(*model, ValuesOf(preferences), Of(subject)) : nullptr;
    return body ? body : usual;
}

void CharacterChoices::Come(CCharacterComponent& component) {
    Leave(component);

    if (component.m_data.subject.kind != CharacterSubject::Kind::Nobody) {
        s_characters.push_back(&component);
    }
}

void CharacterChoices::Leave(CCharacterComponent& component) {
    std::erase(s_characters, &component);

    // What it showed is told all the same.
    for (std::vector<News>* list : { &s_news, &s_told }) {
        for (News& news : *list) {
            news.component = news.component == &component ? nullptr : news.component;
        }
    }
}

void CharacterChoices::Shown(CCharacterComponent& component, bool first, bool otherList) {
    if (component.m_data.subject.kind == CharacterSubject::Kind::Itself) {
        const uint32_t revision = component.GetShownRevision();
        // The first look of a character that has a list may take the place of another body.
        s_news.push_back({ &component, component.m_data.subject.guid, revision, first || otherList, !first || revision });
    }
}

void CharacterChoices::GoOn() {
    std::vector<CCharacterComponent*> toMake;

    for (CCharacterComponent* one : s_characters) {
        one->LeaveDamagedBody();

        if (one->IsNextBodyRead() || (one->FindsBodyDamaged() && one->m_data.subject.remake)) {
            toMake.push_back(one);
        }
    }

    for (CCharacterComponent* one : toMake) {
        // One that is made again may take others with it.
        if (std::find(s_characters.begin(), s_characters.end(), one) != s_characters.end()) {
            one->m_data.subject.remake(*one);
        }
    }

    // What is shown because of the functions told here is told at the next frame.
    s_told.clear();
    s_told.swap(s_news);

    for (size_t i = 0; i < s_told.size(); i++) {
        const News& news = s_told[i];

        if (news.toOwner && news.component && news.component->m_data.subject.shown) {
            news.component->m_data.subject.shown(*news.component);
        }

        if (news.toFunction && s_shown) {
            s_shown(news.subject, news.revision);
        }
    }
}
