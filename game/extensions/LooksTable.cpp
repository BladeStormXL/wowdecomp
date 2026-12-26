#include "game/extensions/Common.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>
#include "game/entities/appearance/CharacterChoices.h"

// The table "looks": the lists of choices of the characters of players, which CharacterChoices keeps and has drawn.

namespace ExtensionTables {
    static_assert(EXT_LOOK_CREATION == CharacterChoices::CREATION && EXT_LOOK_CHOICES_MAX == CharacterChoices::LONGEST);

    static constexpr bool IsFate(uint32_t number, ChoiceFate fate) {
        return static_cast<uint32_t>(fate) == number;
    }

    static_assert(IsFate(EXT_LOOK_KEPT, ChoiceFate::Kept) && IsFate(EXT_LOOK_UNKNOWN_CHOICE, ChoiceFate::UnknownChoice) && IsFate(EXT_LOOK_OTHER_MODEL, ChoiceFate::OtherModel) && IsFate(EXT_LOOK_OPTION_MISMATCH, ChoiceFate::OptionMismatch));
    static_assert(IsFate(EXT_LOOK_DUPLICATE_OPTION, ChoiceFate::DuplicateOption) && IsFate(EXT_LOOK_NEEDS_CHOICE, ChoiceFate::NeedsChoice) && IsFate(EXT_LOOK_NOT_JUDGED, ChoiceFate::NotJudged));

    static void (*s_shown)(uint64_t subject, uint32_t revision);

    static ext_look_choice ForTheDll(const GivenChoice& one) {
        return { one.option, one.choice };
    }

    static uint32_t ApiSet(uint64_t subject, const ext_look_choice* choices, uint32_t count) {
        if (!OnMainThread() || (!choices && count) || count > EXT_LOOK_CHOICES_MAX) {
            return 0;
        }

        std::array<GivenChoice, EXT_LOOK_CHOICES_MAX> given;
        std::transform(choices, choices + count, given.begin(), [](const ext_look_choice& one) { return GivenChoice { one.option, one.choice }; });
        return CharacterChoices::Set(subject, given.data(), count);
    }

    static uint32_t ApiClear(uint64_t subject) {
        return OnMainThread() ? CharacterChoices::Clear(subject) : 0;
    }

    static int ApiState(uint64_t subject, ext_look_state* out, uint32_t size) {
        if (!OnMainThread() || !out) {
            return 0;
        }

        const CharacterChoices::State now = CharacterChoices::Read(subject);
        ext_look_state state = {};
        state.revision = now.revision;
        state.shown_revision = now.shownRevision;
        state.drawn = now.isDrawn;
        state.newer = now.isNewer;
        state.model = now.modelId;
        state.race = now.raceId;
        state.sex = now.sexId;
        state.class_id = now.classId;
        state.set_count = now.setCount;
        state.kept_count = now.keptCount;
        memcpy(out, &state, std::min<size_t>(size, sizeof(state)));
        return 1;
    }

    static uint32_t ApiList(uint64_t subject, ext_look_choice* out, uint32_t* fates, uint32_t capacity) {
        if (!OnMainThread()) {
            return 0;
        }

        std::array<GivenChoice, EXT_LOOK_CHOICES_MAX> list;
        std::array<ChoiceFate, EXT_LOOK_CHOICES_MAX> judged;
        const uint32_t count = CharacterChoices::List(subject, list.data(), fates ? judged.data() : nullptr, EXT_LOOK_CHOICES_MAX);
        const uint32_t written = std::min(count, capacity);

        if (out) {
            std::transform(list.begin(), list.begin() + written, out, ForTheDll);
        }

        if (fates) {
            std::transform(judged.begin(), judged.begin() + written, fates, [](ChoiceFate fate) { return static_cast<uint32_t>(fate); });
        }

        return count;
    }

    static uint32_t ApiShown(uint64_t subject, ext_look_choice* out, uint32_t capacity) {
        if (!OnMainThread()) {
            return 0;
        }

        const uint32_t count = CharacterChoices::Look(subject, nullptr, 0);

        if (out) {
            std::vector<GivenChoice> look(std::min(count, capacity));
            CharacterChoices::Look(subject, look.data(), static_cast<uint32_t>(look.size()));
            std::transform(look.begin(), look.end(), out, ForTheDll);
        }

        return count;
    }

    // A frame may start while a script runs, as when one enters the world: its taint is not the one of the function of the
    // DLL.
    static void Told(uint64_t subject, uint32_t revision) {
        const Taint found = TaintSetAside();
        s_shown(subject, revision);
        TaintSet(found);
    }

    static void ApiSetShown(void (*fn)(uint64_t subject, uint32_t revision)) {
        if (OnMainThread()) {
            s_shown = fn;
            CharacterChoices::SetShown(fn ? Told : nullptr);
        }
    }

    void LooksForget() {
        StopServing();
        CharacterChoices::Forget();
        s_shown = nullptr;
    }

    const ext_looks_api g_looks = {
        sizeof(ext_looks_api),
        EXT_LOOKS_VERSION,
        ApiSet,
        ApiClear,
        ApiState,
        ApiList,
        ApiShown,
        ApiSetShown,
    };
}
