#include "game/data/db2/Animations.h"
#include <algorithm>
#include <tuple>
#include <vector>
#include "game/data/db2/ClientTables.h"
#include "game/entities/units/Types.h"

using Formats::SourceKind;

namespace {

/// How many animations the 3.3.5 client knows: one past its last.
constexpr uint32_t STOCK_COUNT = ANIM_FLY_CARRIED_2H + 1;

struct Form {
    int32_t behavior;
    int32_t tier;
    uint32_t id;

    bool operator<(const Form& other) const {
        return std::tie(this->behavior, this->tier, this->id) < std::tie(other.behavior, other.tier, other.id);
    }
};

/// Every row by its behaviour, its form and its id.
std::vector<Form> s_forms;
bool s_newer = false;

bool IsNewer(const AnimationRow& row) {
    return g_animationTable.KindOf(row) == SourceKind::Modern;
}

bool IsNewer(const EmoteRow& row) {
    return g_emoteTable.KindOf(row) == SourceKind::Modern;
}

template <class Row>
bool HasNewer(const Formats::Table<Row>& table) {
    const std::span<const Row> rows = table.Rows();
    return std::any_of(rows.begin(), rows.end(), [&table](const Row& row) { return table.KindOf(row) == SourceKind::Modern; });
}

} // namespace

void Animations::Load() {
    s_forms.clear();
    s_forms.reserve(g_animationTable.Rows().size());

    for (const AnimationRow& row : g_animationTable.Rows()) {
        s_forms.push_back({ row.behaviorId, row.behaviorTier, row.id });
    }

    std::sort(s_forms.begin(), s_forms.end());
    s_newer = HasNewer(g_animationTable) || HasNewer(g_emoteTable);
}

const AnimationRow* Animations::Find(uint32_t id) {
    return g_animationTable.Find(id);
}

uint32_t Animations::Count() {
    return s_newer ? static_cast<uint32_t>(ANIM_COUNT) : STOCK_COUNT;
}

const char* Animations::NameOf(uint32_t id) {
    const AnimationRow* row = g_animationTable.FindOf(SourceKind::Stock, id);
    return row && row->name ? row->name : "";
}

int32_t Animations::BehaviorOf(uint32_t id) {
    const AnimationRow* row = Find(id);
    return row ? row->behaviorId : ANIM_COUNT;
}

bool Animations::FindForm(uint32_t behavior, int32_t tier, uint32_t* id) {
    const AnimationRow* row = Find(behavior);

    if (row && (row->behaviorTier || (!tier && (behavior >= STOCK_COUNT || row->behaviorId == static_cast<int32_t>(behavior))))) {
        *id = behavior;
        return true;
    }

    const auto form = std::lower_bound(s_forms.begin(), s_forms.end(), Form{ static_cast<int32_t>(behavior), tier, 0 });

    if (form != s_forms.end() && form->behavior == static_cast<int32_t>(behavior) && form->tier == tier) {
        *id = form->id;
        return true;
    }

    if (!row && !tier && behavior >= STOCK_COUNT && behavior < static_cast<uint32_t>(ANIM_COUNT)) {
        *id = behavior;
        return true;
    }

    return false;
}

bool Animations::IsNewerOfKind(uint32_t id, Kind kind) {
    const AnimationRow* row = Find(id);

    if (!row || !IsNewer(*row) || row->behaviorId < static_cast<int32_t>(STOCK_COUNT)) {
        return false;
    }

    const uint32_t flags = row->flags[0];
    const bool ready = flags & AnimationRow::READY;

    switch (kind) {
        case Kind::UpperBody:
            return flags & AnimationRow::UPPER_BODY;
        case Kind::MeleeAttack:
            return flags & AnimationRow::MELEE_ATTACK;
        case Kind::WeaponSpecial:
            return flags & AnimationRow::WEAPON_SPECIAL;
        case Kind::Wound:
            return flags & AnimationRow::WOUND;
        case Kind::Unarmed:
            return flags & AnimationRow::UNARMED;
        case Kind::DeadOrDying:
            return flags & AnimationRow::DEAD_OR_DYING;
        case Kind::Bow:
            return !ready && (flags & AnimationRow::BOW);
        case Kind::Rifle:
            return !ready && (flags & AnimationRow::RIFLE);
        case Kind::Thrown:
            return !ready && (flags & AnimationRow::THROWN);
    }

    return false;
}

bool Animations::StopsMovement(uint32_t id) {
    const AnimationRow* row = g_animationTable.FindOf(SourceKind::Stock, id);
    return row && (row->stockBodyFlags & AnimationRow::STOCK_STOPS_MOVEMENT);
}

Animations::Weapons Animations::WeaponsOf(uint32_t id) {
    Weapons weapons;
    const AnimationRow* row = Find(id);

    if (!row) {
        return weapons;
    }

    if (IsNewer(*row)) {
        weapons.awayAtOnce = row->flags[0] & AnimationRow::WEAPONS_AWAY_AT_ONCE;
        weapons.away = row->flags[0] & AnimationRow::WEAPONS_AWAY;
        weapons.drawn = row->flags[0] & AnimationRow::WEAPONS_DRAWN;
    } else {
        weapons.awayAtOnce = row->stockWeaponFlags & AnimationRow::STOCK_WEAPONS_AWAY_AT_ONCE;
        weapons.away = row->stockWeaponFlags & AnimationRow::STOCK_WEAPONS_AWAY;
        weapons.drawn = row->stockWeaponFlags & AnimationRow::STOCK_WEAPONS_DRAWN;
    }

    return weapons;
}

bool Animations::FallbackPlaysBackwards(const AnimationRow& row) {
    return IsNewer(row) ? (row.flags[0] & AnimationRow::FALLBACK_BACKWARDS) != 0 : (row.stockFallbackFlags & AnimationRow::STOCK_FALLBACK_BACKWARDS) != 0;
}

bool Animations::FallbackHoldsLastFrame(const AnimationRow& row) {
    return IsNewer(row) ? (row.flags[0] & AnimationRow::FALLBACK_HOLDS_END) != 0 : (row.stockFallbackFlags & AnimationRow::STOCK_FALLBACK_HOLDS_END) != 0;
}

const AnimationRow* Animations::Fallbacks::Next() {
    const AnimationRow* row = Find(this->m_id);

    if (!row || row->fallback == this->m_id || row->fallback == this->m_mark) {
        return nullptr;
    }

    this->m_id = row->fallback;

    if (++this->m_taken == this->m_limit) {
        this->m_mark = this->m_id;
        this->m_taken = 0;
        this->m_limit *= 2;
    }

    return row;
}

const EmoteRow* Emotes::Find(uint32_t id) {
    return g_emoteTable.Find(id);
}

int32_t Emotes::AnimationOf(const EmoteRow& emote) {
    return emote.animId < 0 && IsNewer(emote) ? ANIM_STAND : emote.animId;
}

bool Emotes::Has(const EmoteRow& emote, EMOTE_FLAGS flag) {
    return emote.flags & static_cast<uint32_t>(flag);
}

EMOTESPECPROCS Emotes::ProcedureOf(const EmoteRow& emote) {
    return static_cast<EMOTESPECPROCS>(emote.specProc);
}

const EmoteRow* Emotes::FirstTalk(EMOTE_FLAGS flag) {
    static constexpr EMOTE_FLAGS ORDER[] = { EMOTE_FLAG_TALK, EMOTE_FLAG_QUESTION, EMOTE_FLAG_EXCLAMATION, EMOTE_FLAG_SHOUT, EMOTE_FLAG_LAUGH };
    const EmoteRow* first = nullptr;

    for (const EmoteRow& row : g_emoteTable.Rows()) {
        for (const EMOTE_FLAGS talk : ORDER) {
            if (Has(row, talk)) {
                if (talk == flag && (!first || row.id < first->id)) {
                    first = &row;
                }

                break;
            }
        }
    }

    return first;
}

int32_t Emotes::SoundOf(const EmoteRow& emote) {
    return IsNewer(emote) ? static_cast<int32_t>(emote.newerSoundId) : emote.soundId;
}

int32_t Emotes::StockSoundOf(const EmoteRow& emote) {
    const EmoteRow* stock = g_emoteTable.FindOf(SourceKind::Stock, emote.id);
    return stock ? stock->soundId : 0;
}
