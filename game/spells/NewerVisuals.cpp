#include "game/spells/NewerVisuals.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <new>
#include <set>
#include <span>
#include <unordered_map>
#include <vector>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/IConsole.h"
#include "engine/math/cmath.h"
#include "engine/models/M2Model.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/WorldFileNames.h"
#include "engine/storm/storm.h"
#include "game/data/db2/Animations.h"
#include "game/data/db2/ClientTables.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/SpellRec.h"
#include "game/ecs/Ecs.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/NewerVisualsBox.h"
#include "game/entities/effects/ViolenceLevels.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/spells/SpellEnums.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/framework/GameUI.h"

namespace {

using Event = SpellVisualEventRow::Event;
using Struck = RunningNewerVisuals::Struck;

// ---- The lists: the events of a visual, the effects of a kit, the missiles of a set.

struct Lists {
    const SpellVisualRow* madeFor = nullptr; // the rows the lists were made from
    std::vector<const SpellVisualEventRow*> events;      // by visual
    std::vector<const SpellVisualKitEffectRow*> effects; // by kit
    std::vector<const SpellVisualMissileRow*> missiles;  // by set
    std::unordered_map<uint32_t, std::string> files;     // the file of a model by its row; empty: it cannot be shown
    std::unordered_map<uint32_t, NewerVisuals::Reason> refused;
};

Lists s_lists;
NewerVisuals::Counts s_counts;
std::set<uint64_t> s_named;
std::vector<uint64_t> s_active; // the objects that have a box
uint32_t s_nextTag = 1;
// The event of the kit of an emote, by kit: the tables have none, and an effect points at the event that started it.
std::unordered_map<uint32_t, SpellVisualEventRow> s_emoteEvents;

template <class Row, uint32_t Row::* Parent>
void Sort(std::span<const Row> rows, std::vector<const Row*>& out) {
    out.clear();
    out.reserve(rows.size());

    for (const Row& row : rows) {
        out.push_back(&row);
    }

    std::stable_sort(out.begin(), out.end(), [](const Row* left, const Row* right) { return left->*Parent < right->*Parent; });
}

template <class Row, uint32_t Row::* Parent>
std::span<const Row* const> Of(const std::vector<const Row*>& rows, uint32_t parent) {
    const auto first = std::lower_bound(rows.begin(), rows.end(), parent, [](const Row* row, uint32_t id) { return row->*Parent < id; });
    auto last = first;

    while (last != rows.end() && (*last)->*Parent == parent) {
        ++last;
    }

    return { rows.data() + (first - rows.begin()), static_cast<size_t>(last - first) };
}

const Lists& TheLists() {
    const SpellVisualRow* rows = g_spellVisualTable.Rows().data();

    if (s_lists.madeFor != rows) {
        s_lists = Lists();
        s_lists.madeFor = rows;
        Sort<SpellVisualEventRow, &SpellVisualEventRow::visualId>(g_spellVisualEventTable.Rows(), s_lists.events);
        Sort<SpellVisualKitEffectRow, &SpellVisualKitEffectRow::kitId>(g_spellVisualKitEffectTable.Rows(), s_lists.effects);
        Sort<SpellVisualMissileRow, &SpellVisualMissileRow::setId>(g_spellVisualMissileTable.Rows(), s_lists.missiles);
    }

    return s_lists;
}

std::span<const SpellVisualEventRow* const> EventsOf(const SpellVisualRow& visual) {
    return Of<SpellVisualEventRow, &SpellVisualEventRow::visualId>(TheLists().events, visual.id);
}

std::span<const SpellVisualKitEffectRow* const> EffectsOf(uint32_t kitId) {
    return Of<SpellVisualKitEffectRow, &SpellVisualKitEffectRow::kitId>(TheLists().effects, kitId);
}

std::span<const SpellVisualMissileRow* const> MissilesOf(uint32_t setId) {
    if (!setId) {
        return {};
    }

    return Of<SpellVisualMissileRow, &SpellVisualMissileRow::setId>(TheLists().missiles, setId);
}

// ---- What is left out.

void LeftOut(NewerVisuals::Reason reason, uint32_t what, const char* said) {
    s_counts.leftOut[reason]++;

    if (s_named.insert((static_cast<uint64_t>(reason) << 32) | what).second) {
        ConsoleWriteA("Spell visuals: %s: %s %u is left out", WARNING_COLOR, NewerVisuals::ReasonName(reason), said, what);
    }
}

/// The file of the model of a row, null when it cannot be shown: then the reason is counted.
const char* FileOf(const SpellVisualEffectNameRow& name) {
    TheLists();
    auto known = s_lists.files.find(name.id);

    if (known == s_lists.files.end()) {
        std::string file;
        NewerVisuals::Reason reason = NewerVisuals::REASON_MODEL_MISSING;

        if (name.type != SpellVisualEffectNameRow::TYPE_FILE) {
            reason = NewerVisuals::REASON_MODEL_KIND;
        } else if (name.modelFile) {
            char path[MAX_PATH] = "";
            WorldFileNames::Find(name.modelFile, "m2", path, sizeof(path));
            SFileImpl* opened = nullptr;

            if (SFileOpenFile(path, &opened)) {
                SFileCloseFile(opened);
                file = path;
            }
        }

        s_lists.refused.emplace(name.id, reason);
        known = s_lists.files.emplace(name.id, std::move(file)).first;
    }

    if (known->second.empty()) {
        const NewerVisuals::Reason reason = s_lists.refused[name.id];
        LeftOut(reason, name.id, reason == NewerVisuals::REASON_MODEL_KIND ? "the model of row" : "the file of the model of row");
        return nullptr;
    }

    return known->second.c_str();
}

// ---- The rule of the end.

bool OneShot(const SpellVisualEventRow& row) {
    return row.endEvent == Event::EVENT_NONE || row.endEvent == Event::EVENT_ONE_SHOT;
}

/// The moment that closes the one an event starts at; 0 when nothing does.
uint32_t Closing(uint32_t start) {
    switch (start) {
        case Event::EVENT_PRECAST_START:
            return Event::EVENT_PRECAST_END;
        case Event::EVENT_TRAVEL_START:
            return Event::EVENT_TRAVEL_END;
        case Event::EVENT_AURA_START:
            return Event::EVENT_AURA_END;
        case Event::EVENT_AREA_START:
            return Event::EVENT_AREA_END;
        case Event::EVENT_CHANNEL_START:
            return Event::EVENT_CHANNEL_END;
        default:
            return Event::EVENT_NONE;
    }
}

/**
 * The rule of the end (NewerVisuals.h): whether what the row started ends at this moment.
 *
 * @param loopedSound   it is a sound that loops, which has no end of its own
 * @param failed        the moment is the end of a cast that failed
 */
bool Ends(const SpellVisualEventRow& row, uint32_t event, bool loopedSound, bool failed) {
    if (row.endEvent == event) {
        return true;
    }

    if (Closing(row.startEvent) != event) {
        return false;
    }

    return failed || (OneShot(row) && loopedSound);
}

// ---- The rule of whom and how often (NewerVisuals.h).

bool OfAura(uint32_t event) {
    return event == Event::EVENT_AURA_START || event == Event::EVENT_AURA_END;
}

/// Whether the kit has an effect of a type the client plays.
bool Shows(int32_t kitId) {
    const std::span<const SpellVisualKitEffectRow* const> effects = EffectsOf(static_cast<uint32_t>(kitId));
    return std::any_of(effects.begin(), effects.end(), [](const SpellVisualKitEffectRow* effect) {
        return effect->effectType == SpellVisualKitEffectRow::TYPE_MODEL_ATTACH || effect->effectType == SpellVisualKitEffectRow::TYPE_SOUND || effect->effectType == SpellVisualKitEffectRow::TYPE_ANIMATION;
    });
}

bool ForTarget(const SpellVisualEventRow& row) {
    return row.targetType == SpellVisualEventRow::TARGET_TARGET || row.targetType == SpellVisualEventRow::TARGET_TARGET_NOT_CASTER;
}

/// Whether the visual starts a row at this moment for the target, or one for the caster that shows something.
bool HasRowFor(const SpellVisualRow& visual, uint32_t event, bool target) {
    const std::span<const SpellVisualEventRow* const> rows = EventsOf(visual);
    return std::any_of(rows.begin(), rows.end(), [&](const SpellVisualEventRow* row) {
        return row->startEvent == event && (target ? ForTarget(*row) : row->targetType == SpellVisualEventRow::TARGET_CASTER && Shows(row->kitId));
    });
}

/**
 * Whom a row is for. A channel shows on the one who channels: its rows say "target", and hold the animations of a
 * channel and the models of the hands. Only a visual with a row of the channel for the caster would mean another.
 */
int32_t TargetTypeOf(const SpellVisualRow& visual, const SpellVisualEventRow& row) {
    if (row.startEvent == Event::EVENT_CHANNEL_START && row.targetType == SpellVisualEventRow::TARGET_TARGET && !HasRowFor(visual, row.startEvent, false)) {
        return SpellVisualEventRow::TARGET_CASTER;
    }

    return row.targetType;
}

bool Concerns(const NewerVisuals::Moment& moment, const SpellVisualEventRow& row) {
    if (row.targetType == SpellVisualEventRow::TARGET_AREA || row.targetType == SpellVisualEventRow::TARGET_MISSILE_DESTINATION) {
        return moment.ofCast;
    }

    if (ForTarget(row) && !moment.target && TargetTypeOf(*moment.visual, row) != SpellVisualEventRow::TARGET_CASTER) {
        return false;
    }

    if (moment.event != Event::EVENT_IMPACT && !OfAura(moment.event)) {
        return true;
    }

    const bool self = moment.target && moment.target == moment.caster;

    if (row.targetType == SpellVisualEventRow::TARGET_CASTER) {
        return OfAura(moment.event) || HasRowFor(*moment.visual, moment.event, true) ? self : moment.ofCast;
    }

    return row.targetType != SpellVisualEventRow::TARGET_TARGET || !self || !HasRowFor(*moment.visual, moment.event, false);
}

/// Who alone ends what the row starts: the caster of the spell. An aura is of its bearer, whoever gave it.
WOWGUID OwnerOf(const SpellVisualEventRow& row, WOWGUID caster) {
    return OfAura(row.startEvent) ? WOWGUID() : caster;
}

/// A time of a row or of a flight in milliseconds: 0 when it is no time, an hour at most.
uint32_t Milliseconds(float seconds) {
    return seconds > 0.0f ? static_cast<uint32_t>(std::min(seconds, 3600.0f) * 1000.0f) : 0;
}

// ---- Objects.

CGObject_C* ObjectOf(WOWGUID guid) {
    return guid ? ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__) : nullptr;
}

Unit UnitOf(CGObject_C* object) {
    return object && (object->m_obj->m_type & TYPE_UNIT) ? Unit::From(object) : nullptr;
}

/// An area: its object updates no effect, so its effects are among those no object holds.
bool IsArea(const CGObject_C* object) {
    return (object->m_obj->m_type & TYPE_DYNAMICOBJECT) != 0;
}

float FacingOf(CGObject_C* object) {
    Unit unit = UnitOf(object);
    return unit ? Units::GetSmoothFacing(unit) : object->GetFacing();
}

RunningNewerVisuals* BoxOf(CGObject_C* object, bool make) {
    if (!object || !object->m_entity) {
        return nullptr;
    }

    RunningNewerVisuals* box = static_cast<RunningNewerVisuals*>(Ecs::BoxOf(object->m_entity, Ecs::BOX_NEWER_VISUALS));

    if (!box && make) {
        box = new RunningNewerVisuals();

        if (!Ecs::BoxAttach(object->m_entity, Ecs::BOX_NEWER_VISUALS, box)) {
            delete box;
            return nullptr;
        }

        s_active.push_back(object->m_obj->m_guid.m_guid);
    }

    return box;
}

/// Where an event plays: the object that holds its effects, and the place when it is not on the body.
struct Where {
    CGObject_C* holder = nullptr;
    bool inWorld = false;
    C3Vector place;
    WOWGUID transport{};
};

bool Resolve(const NewerVisuals::Moment& moment, const SpellVisualEventRow& row, Where& where, bool count) {
    CGObject_C* caster = ObjectOf(moment.caster);
    CGObject_C* target = ObjectOf(moment.target);

    switch (TargetTypeOf(*moment.visual, row)) {
        case SpellVisualEventRow::TARGET_CASTER:
            where.holder = caster;
            break;

        case SpellVisualEventRow::TARGET_TARGET:
            where.holder = target;
            break;

        case SpellVisualEventRow::TARGET_TARGET_NOT_CASTER:
            if (target && target == caster) {
                return false;
            }

            where.holder = target;
            break;

        case SpellVisualEventRow::TARGET_AREA:
        case SpellVisualEventRow::TARGET_MISSILE_DESTINATION:
            where.holder = caster ? caster : target;
            where.inWorld = true;
            where.transport = moment.transport;

            if (moment.hasPlace) {
                where.place = moment.place;
            } else if (target) {
                where.place = target->GetPosition();
            } else if (caster) {
                where.place = caster->GetPosition();
            }

            break;

        default:
            if (count) {
                LeftOut(NewerVisuals::REASON_TARGET_KIND, static_cast<uint32_t>(row.targetType), "the kind of target");
            }

            return false;
    }

    if (!where.holder) {
        if (count) {
            s_counts.leftOut[NewerVisuals::REASON_NO_OBJECT]++;
        }

        return false;
    }

    return true;
}

/**
 * Who keeps the effect of a row on another object than itself: the caster, for what its cast, its channel or its
 * missile holds on its target until it ends them. The effect ends by itself when the caster is gone (CEffect). An area
 * keeps all it starts.
 */
WOWGUID StarterOf(const NewerVisuals::Moment& moment, const SpellVisualEventRow& row, const Where& where) {
    if (IsArea(where.holder)) {
        return where.holder->m_obj->m_guid;
    }

    const bool held = row.startEvent == Event::EVENT_PRECAST_START || row.startEvent == Event::EVENT_CHANNEL_START || row.startEvent == Event::EVENT_TRAVEL_START;

    if (!held || OneShot(row) || !moment.caster || where.holder->m_obj->m_guid == moment.caster) {
        return WOWGUID();
    }

    return moment.caster;
}

// ---- The effects of a kit.

bool Animation(int32_t id) {
    return id > 0 && Animations::Find(id);
}

void ShowModel(const NewerVisuals::Moment& moment, const SpellVisualEventRow& row, const SpellVisualKitModelAttachRow& attach, const Where& where) {
    const SpellVisualEffectNameRow* name = g_spellVisualEffectNameTable.Find(attach.effectNameId);

    if (!name) {
        LeftOut(NewerVisuals::REASON_ROW_MISSING, attach.effectNameId, "the model row");
        return;
    }

    const char* file = FileOf(*name);

    if (!file) {
        return;
    }

    NewerModel what;
    what.event = &row;
    what.attach = &attach;
    what.name = name;
    what.file = file;
    what.spellId = moment.spellId;
    what.starter = StarterOf(moment, row, where);
    what.caster = OwnerOf(row, moment.caster);
    Unit unit = UnitOf(where.holder);

    if (OneShot(row)) {
        what.callback = &CGObject_C::EffectOnceHandler;
        what.flags = CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME;
    } else if (row.startEvent == Event::EVENT_AURA_START) {
        what.callback = &CGObject_C::AuraEffectHandler;
        what.flags = CEffect::EFFECT_FLAGS::EFFECT_PERSIST_ON_PARTIAL_CLEAR;
    } else {
        what.callback = &CGObject_C::LoopEffectHandler;
        what.flags = row.startEvent == Event::EVENT_PRECAST_START ? CEffect::EFFECT_FLAGS::EFFECT_PRECAST : CEffect::EFFECT_FLAGS::EFFECT_NONE;
    }

    // The attachment is a byte in the file: 255 and -1 both say "none", the place where the object stands.
    const bool none = attach.attachmentId < 0 || attach.attachmentId == 255;

    if (!where.inWorld && !none) {
        CM2Model* model = where.holder->m_worldModel;

        if (model && model->IsLoaded(0, 0) && !model->HasAttachment(static_cast<uint32_t>(attach.attachmentId))) {
            LeftOut(NewerVisuals::REASON_ATTACHMENT, static_cast<uint32_t>(attach.attachmentId), "the attachment");
            return;
        }
    }

    if (attach.positionerId) {
        s_counts.withoutPositioner++;
    }

    CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();

    if (where.inWorld) {
        effect->AddNewerInWorld(where.holder, what, where.place, FacingOf(where.holder), where.transport);
    } else if (none) {
        C3Vector place = where.holder->GetRawPosition();
        WOWGUID transport{};
        transport.m_guid = where.holder->GetTransportGUID();
        what.flags |= CEffect::EFFECT_FLAGS::EFFECT_SCALE_TO_TARGET;

        if (unit && !OneShot(row)) {
            what.flags |= CEffect::EFFECT_FLAGS::EFFECT_FOLLOW_SOURCE_POSITION;
        }

        effect->AddNewerInWorld(where.holder, what, place, FacingOf(where.holder), transport);
    } else {
        effect->AddNewerAttached(where.holder, what, attach.attachmentId);
    }

    if (IsArea(where.holder)) {
        effect->MoveToOrphanList();
    }

    effect->Release();
    s_counts.models++;
}

void PlaySound(const NewerVisuals::Moment& moment, const SpellVisualEventRow& row, uint32_t soundId, const Where& where) {
    if (!SI2::SoundKitExists(static_cast<int32_t>(soundId))) {
        LeftOut(NewerVisuals::REASON_SOUND_MISSING, soundId, "the sound");
        return;
    }

    const bool looping = SI2::IsSoundKitLooping(static_cast<int32_t>(soundId)) != 0;

    if (looping && OneShot(row) && !Closing(row.startEvent)) {
        LeftOut(NewerVisuals::REASON_SOUND_NO_END, soundId, "the looped sound");
        return;
    }

    CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
    effect->m_newerEvent = &row;
    effect->m_newerStarter = StarterOf(moment, row, where);
    effect->m_newerCaster = OwnerOf(row, moment.caster);

    if (looping) {
        effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING;
    }

    if (row.startEvent == Event::EVENT_PRECAST_START) {
        effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_PRECAST;
    }

    effect->AddSoundEffect(static_cast<int32_t>(soundId), 0, static_cast<int32_t>(moment.spellId), where.inWorld ? &where.place : nullptr, where.holder, 0);

    if (IsArea(where.holder)) {
        effect->MoveToOrphanList();
    }

    effect->Release();
    s_counts.sounds++;
}

void PlayAnimation(const NewerVisuals::Moment& moment, const SpellVisualEventRow& row, uint32_t animId, const Where& where) {
    const SpellVisualAnimRow* anim = g_spellVisualAnimTable.Find(animId);

    if (!anim) {
        LeftOut(NewerVisuals::REASON_ROW_MISSING, animId, "the animation row");
        return;
    }

    Unit unit = where.inWorld ? nullptr : UnitOf(where.holder);

    // The one of an emote is chosen with the emote.
    if (!unit || moment.ofEmote) {
        return;
    }

    // The animation that opens another (initialAnimId) is played alone when the row has no other; before another
    // it is not played.
    const bool held = row.startEvent == Event::EVENT_PRECAST_START || row.startEvent == Event::EVENT_CHANNEL_START;

    if (!Animation(anim->loopAnimId) && (held || !Animation(anim->initialAnimId))) {
        LeftOut(NewerVisuals::REASON_ANIMATION, animId, "the animation of row");
        return;
    }

    switch (row.startEvent) {
        case Event::EVENT_PRECAST_START: {
            if (unit->m_obj->m_guid != moment.caster) {
                return;
            }

            // The unit asks CastingAnim for it while it casts. A spell without cast time goes to the animation of its
            // cast at once.
            Units::SetCastingAnim(unit, true);
            SpellRec spell;

            if (g_spellDB.GetRecord(static_cast<int32_t>(moment.spellId), &spell) && Units::GetSpellCastingTime(unit, &spell) > 0) {
                Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
            }

            break;
        }

        case Event::EVENT_CHANNEL_START:
            // The same while it channels.
            Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
            break;

        case Event::EVENT_AURA_START:
            LeftOut(NewerVisuals::REASON_ANIMATION_AURA, animId, "the animation of row");
            return;

        default:
            Units::PlayAnimationOfVisual(unit, static_cast<uint32_t>(Animation(anim->loopAnimId) ? anim->loopAnimId : anim->initialAnimId), row.startEvent == Event::EVENT_CAST);
            break;
    }

    s_counts.animations++;
}

/// The tables the data does not have, by the type of effect that names a row of them.
const char* MissingTable(uint32_t type) {
    switch (type) {
        case SpellVisualKitEffectRow::TYPE_CAMERA:
        case SpellVisualKitEffectRow::TYPE_CAMERA_2:
        case SpellVisualKitEffectRow::TYPE_SHADOWY:
        case SpellVisualKitEffectRow::TYPE_EMISSION:
        case SpellVisualKitEffectRow::TYPE_OUTLINE:
        case SpellVisualKitEffectRow::TYPE_UNIT_SOUND:
        case SpellVisualKitEffectRow::TYPE_DISSOLVE:
        case SpellVisualKitEffectRow::TYPE_EDGE_GLOW:
        case SpellVisualKitEffectRow::TYPE_BEAM:
        case SpellVisualKitEffectRow::TYPE_CLIENT_SCENE:
        case SpellVisualKitEffectRow::TYPE_CLONE:
        case SpellVisualKitEffectRow::TYPE_GRADIENT:
        case SpellVisualKitEffectRow::TYPE_BARRAGE:
        case SpellVisualKitEffectRow::TYPE_ROPE:
        case SpellVisualKitEffectRow::TYPE_SCREEN:
            return "the type of effect";
        default:
            return nullptr;
    }
}

/**
 * Plays the kit of an event on what Resolve found.
 *
 * @param only  this model of the kit alone, after its own delay; null: the whole kit, whose delayed models are put off
 */
void PlayKit(const NewerVisuals::Moment& moment, const SpellVisualEventRow& row, const SpellVisualKitModelAttachRow* only, const Where& where);

bool PutOff(const NewerVisuals::Moment& moment, const SpellVisualEventRow& row, const SpellVisualKitModelAttachRow* only, uint32_t delayMs, bool end) {
    CGObject_C* holder = OfAura(row.startEvent) ? nullptr : ObjectOf(moment.caster);

    if (!holder) {
        holder = ObjectOf(moment.target);
    }

    RunningNewerVisuals* box = BoxOf(holder, true);

    if (!box) {
        return false;
    }

    RunningNewerVisuals::Later later;
    later.due = OsGetAsyncTimeMs() + delayMs;
    later.end = end;
    later.visual = moment.visual;
    later.event = &row;
    later.attach = only;
    later.spellId = moment.spellId;
    later.caster = moment.caster;
    later.target = moment.target;
    later.hasPlace = moment.hasPlace;
    later.place = moment.place;
    later.transport = moment.transport;
    box->later.push_back(later);
    s_counts.later++;
    return true;
}

void EndEffect(CGObject_C* holder, CEffect* effect) {
    if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_SOUND_ONLY) {
        SI2::StopSound(&effect->m_soundKitObject, 0, 0.3f, 1);
        effect->MoveToDestroyList();
    } else {
        // The model plays its own end, if it has one, and goes: from here it ends by itself, and is not ended again.
        holder->OnSpellEffectClear(effect);
        effect->m_newerEvent = nullptr;
        effect->m_newerStarter = WOWGUID();
        effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME;
    }

    s_counts.ended++;
}

/// Ends at once what this row started for the spell of this caster on the object: before the row starts again.
void Drop(CGObject_C* holder, const SpellVisualEventRow& row, uint32_t spellId, WOWGUID caster) {
    for (CEffect* effect = holder->m_effectList; effect;) {
        CEffect* next = effect->m_next;

        if (effect->m_newerEvent == &row && effect->m_spellId == spellId && effect->m_newerCaster == OwnerOf(row, caster) && !(effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_DESTROY_PENDING)) {
            if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_SOUND_ONLY) {
                SI2::StopSound(&effect->m_soundKitObject, 1, 0.0f, 1);
            }

            effect->MoveToDestroyList();
        }

        effect = next;
    }
}

void PlayKit(const NewerVisuals::Moment& moment, const SpellVisualEventRow& row, const SpellVisualKitModelAttachRow* only, const Where& where) {
    if (only) {
        ShowModel(moment, row, *only, where);
        return;
    }

    if (!g_spellVisualKitTable.Find(static_cast<uint32_t>(row.kitId))) {
        LeftOut(NewerVisuals::REASON_KIT_MISSING, static_cast<uint32_t>(row.kitId), "the kit");
        return;
    }

    const std::span<const SpellVisualKitEffectRow* const> effects = EffectsOf(static_cast<uint32_t>(row.kitId));

    if (effects.empty()) {
        s_counts.leftOut[NewerVisuals::REASON_KIT_EMPTY]++;
        return;
    }

    if (!OneShot(row)) {
        Drop(where.holder, row, moment.spellId, moment.caster);
    }

    s_counts.events++;

    for (const SpellVisualKitEffectRow* effect : effects) {
        switch (effect->effectType) {
            case SpellVisualKitEffectRow::TYPE_MODEL_ATTACH: {
                const SpellVisualKitModelAttachRow* attach = g_spellVisualKitModelAttachTable.Find(effect->effect);

                if (!attach) {
                    LeftOut(NewerVisuals::REASON_ROW_MISSING, effect->effect, "the row of a model on a kit");
                } else if (!Milliseconds(attach->startDelay) || !PutOff(moment, row, attach, Milliseconds(attach->startDelay), false)) {
                    ShowModel(moment, row, *attach, where);
                }

                break;
            }

            case SpellVisualKitEffectRow::TYPE_SOUND:
                PlaySound(moment, row, effect->effect, where);
                break;

            case SpellVisualKitEffectRow::TYPE_ANIMATION:
                PlayAnimation(moment, row, effect->effect, where);
                break;

            case SpellVisualKitEffectRow::TYPE_PROCEDURE: {
                const SpellProceduralEffectRow* procedure = g_spellProceduralEffectTable.Find(effect->effect);

                if (!procedure) {
                    LeftOut(NewerVisuals::REASON_ROW_MISSING, effect->effect, "the procedure row");
                } else {
                    LeftOut(NewerVisuals::REASON_PROCEDURE, procedure->type, "the kind of procedure");
                }

                break;
            }

            default:
                if (MissingTable(effect->effectType)) {
                    LeftOut(NewerVisuals::REASON_EFFECT_TABLE, effect->effectType, MissingTable(effect->effectType));
                } else {
                    LeftOut(NewerVisuals::REASON_EFFECT_TYPE, effect->effectType, "the type of effect");
                }

                break;
        }
    }
}

void StartRow(const NewerVisuals::Moment& moment, const SpellVisualEventRow& row, const SpellVisualKitModelAttachRow* only) {
    Where where;

    if (Resolve(moment, row, where, true)) {
        PlayKit(moment, row, only, where);
    }
}

bool IsLoopedSound(const CEffect& effect) {
    return (effect.m_flags & CEffect::EFFECT_FLAGS::EFFECT_SOUND_ONLY) && (effect.m_flags & CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING);
}

/// Ends on the object the effects of the spell of this caster the test picks.
template <class Test>
void EndOn(CGObject_C* holder, uint32_t spellId, WOWGUID caster, const Test& test) {
    if (!holder) {
        return;
    }

    for (CEffect* effect = holder->m_effectList; effect;) {
        CEffect* next = effect->m_next;

        if (effect->m_newerEvent && effect->m_spellId == spellId && effect->m_newerCaster == OwnerOf(*effect->m_newerEvent, caster) && !(effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_DESTROY_PENDING)
            && test(*effect->m_newerEvent, IsLoopedSound(*effect))) {
            EndEffect(holder, effect);
        }

        effect = next;
    }
}

/// The objects a moment can end something on: the caster and the target, the bearer alone for an aura.
struct Holders {
    CGObject_C* caster;
    CGObject_C* target;

    explicit Holders(const NewerVisuals::Moment& moment)
        : caster(OfAura(moment.event) ? nullptr : ObjectOf(moment.caster)), target(ObjectOf(moment.target)) {
        if (this->target == this->caster) {
            this->target = nullptr;
        }
    }
};

// ---- Missiles.

C3Vector Turned(const float* offset, float facing) {
    float s;
    float c;
    CMath::sincos_(facing, &s, &c);
    return { offset[0] * c - offset[1] * s, offset[0] * s + offset[1] * c, offset[2] };
}

C3Vector PointOf(CGObject_C* object, int32_t attachment, const float* offset) {
    C3Vector point = object->GetPosition();
    CM2Model* model = object->m_worldModel;

    if (attachment >= 0 && attachment != 255 && model && model->IsLoaded(0, 0) && model->HasAttachment(static_cast<uint32_t>(attachment))) {
        point = model->GetAttachmentPosition(static_cast<uint32_t>(attachment));
    }

    return point + Turned(offset, FacingOf(object));
}

CEffect* Tagged(CGObject_C* holder, uint32_t tag) {
    for (CEffect* effect = holder->m_effectList; effect; effect = effect->m_next) {
        if (effect->m_newerTag == tag && !(effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_DESTROY_PENDING)) {
            return effect;
        }
    }

    return nullptr;
}

float Heading(const C3Vector& from, const C3Vector& to) {
    return (to.x == from.x && to.y == from.y) ? 0.0f : atan2f(to.y - from.y, to.x - from.x);
}

void Arrive(CGObject_C* caster, const RunningNewerVisuals::Flight& flight);

/**
 * Sends the missiles of the visual from the caster to one target, or to the place when there is none. A missile flies
 * straight at the speed of the spell, towards where its target is now. Without a box to keep the flight in, and for a
 * spell without speed, it arrives at once.
 *
 * @param plan  what the flight does for the cast, whom it follows, whom it strikes, and the place when it follows nobody
 */
void Launch(Unit caster, const SpellVisualRow& visual, const SpellRec& spell, const RunningNewerVisuals::Flight& plan) {
    const std::span<const SpellVisualMissileRow* const> missiles = MissilesOf(visual.missileSetId);
    CGObject_C* target = ObjectOf(plan.target);
    RunningNewerVisuals* box = BoxOf(caster.Object(), true);
    const float none[3] = {};
    const uint32_t now = OsGetAsyncTimeMs();

    for (size_t index = 0; index < std::max<size_t>(missiles.size(), 1); index++) {
        const SpellVisualMissileRow* missile = missiles.empty() ? nullptr : missiles[index];
        RunningNewerVisuals::Flight flight = plan;
        flight.visual = &visual;
        flight.missile = missile;
        flight.spellId = static_cast<uint32_t>(spell.m_ID);
        flight.from = PointOf(caster.Object(), missile ? (missile->attachment >= 0 ? missile->attachment : visual.missileAttachment) : -1, missile ? missile->castOffset : none);

        if (target) {
            flight.to = PointOf(target, missile ? missile->destinationAttachment : -1, missile ? missile->impactOffset : none);
        }

        flight.start = now;
        flight.duration = spell.m_speed > 0.0f ? Milliseconds((flight.to - flight.from).Mag() / spell.m_speed) : 0;
        flight.leads = index == 0;

        if (missile && box && flight.duration) {
            const SpellVisualEffectNameRow* name = g_spellVisualEffectNameTable.Find(missile->effectNameId);
            const char* file = name ? FileOf(*name) : nullptr;

            if (!name) {
                LeftOut(NewerVisuals::REASON_MISSILE_MODEL, missile->effectNameId, "the model row of a missile");
            } else if (!file) {
                s_counts.leftOut[NewerVisuals::REASON_MISSILE_MODEL]++;
            } else {
                NewerModel what;
                what.name = name;
                what.file = file;
                what.spellId = flight.spellId;
                what.callback = &CGObject_C::LoopEffectHandler;
                what.tag = flight.tag = s_nextTag++;

                if (!s_nextTag) {
                    s_nextTag = 1;
                }

                CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
                effect->AddNewerInWorld(caster.Object(), what, flight.from, Heading(flight.from, flight.to), WOWGUID());
                effect->Release();
                s_counts.missiles++;

                if (missile->missileMotionId) {
                    s_counts.withoutMotion++;
                }

                if (missile->soundId && SI2::SoundKitExists(static_cast<int32_t>(missile->soundId)) && !SI2::IsSoundKitLooping(static_cast<int32_t>(missile->soundId))) {
                    CEffect* sound = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
                    sound->AddSoundEffect(static_cast<int32_t>(missile->soundId), 0, static_cast<int32_t>(flight.spellId), &flight.from, caster.Object(), 0);
                    sound->Release();
                    s_counts.sounds++;
                } else if (missile->soundId) {
                    LeftOut(SI2::SoundKitExists(static_cast<int32_t>(missile->soundId)) ? NewerVisuals::REASON_SOUND_NO_END : NewerVisuals::REASON_SOUND_MISSING, missile->soundId, "the sound of a missile");
                }
            }
        }

        if (flight.leads && flight.flightOfCast) {
            NewerVisuals::Moment moment;
            moment.visual = &visual;
            moment.spellId = flight.spellId;
            moment.event = Event::EVENT_TRAVEL_START;
            moment.caster = caster->m_obj->m_guid;
            moment.target = flight.target;
            moment.hasPlace = true;
            moment.place = flight.to;
            NewerVisuals::Start(moment);
        }

        if (box && flight.duration) {
            box->flights.push_back(flight);
        } else {
            Arrive(caster.Object(), flight);
        }
    }
}

/// The spell flew to a target it missed: what the client says of it then, as when a 3.3.5 missile arrives. For a spell
/// without speed the packet of the cast said it.
void Missed(CGObject_C* caster, uint32_t spellId, const Struck& struck) {
    Unit target = UnitOf(ObjectOf(struck.guid));
    SpellRec spell;

    if (!target || !g_spellDB.GetRecord(static_cast<int32_t>(spellId), &spell) || spell.m_speed == 0.0f) {
        return;
    }

    const MISS_REASON reason = static_cast<MISS_REASON>(struck.reason);

    if (!(spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_DO_NOT_LOG)) {
        Units::AddWorldText(target, caster->m_obj->m_guid, reason, &spell, false);
        CGGameUI::ShowSpellMissFeedback(struck.guid, reason);
        UnitCombatLogSpellMissed(caster->m_obj->m_guid, struck.guid, spell.m_ID, reason, false, false, 0);
    }

    Units::PlayCombatSpellMissEffects(target, static_cast<uint32_t>(reason), caster->m_obj->m_guid);
}

void Arrive(CGObject_C* caster, const RunningNewerVisuals::Flight& flight) {
    if (flight.tag) {
        if (CEffect* model = Tagged(caster, flight.tag)) {
            caster->OnSpellEffectClear(model);
        }
    }

    if (!flight.leads) {
        return;
    }

    NewerVisuals::Moment moment;
    moment.visual = flight.visual;
    moment.spellId = flight.spellId;
    moment.caster = caster->m_obj->m_guid;
    moment.target = flight.target;
    moment.hasPlace = true;
    moment.place = flight.to;

    if (flight.flightOfCast) {
        moment.event = Event::EVENT_TRAVEL_END;
        NewerVisuals::End(moment);
        NewerVisuals::Start(moment);
    }

    moment.event = Event::EVENT_IMPACT;
    moment.ofCast = flight.impactOfCast;

    if (!flight.target) {
        // The impact at the place, once, then the one on each of those who were hit there.
        NewerVisuals::End(moment);
        NewerVisuals::Start(moment);
        moment.ofCast = false;
    }

    for (const Struck& struck : flight.struck) {
        // An impact on a target that is gone has nobody to show on; the one at the place still shows.
        moment.target = struck.guid;
        moment.hasPlace = !ObjectOf(struck.guid);
        NewerVisuals::End(moment);

        if (struck.missed) {
            Missed(caster, flight.spellId, struck);
        }

        if (struck.reflected) {
            moment.target = moment.caster;
        }

        if (!struck.missed || struck.reflected) {
            NewerVisuals::Start(moment);
        }
    }
}

NewerVisuals::Moment MomentOf(const SpellVisualRow* visual, uint32_t spellId, uint32_t event, WOWGUID caster, WOWGUID target) {
    NewerVisuals::Moment moment;
    moment.visual = visual;
    moment.spellId = spellId;
    moment.event = event;
    moment.caster = caster;
    moment.target = target;
    return moment;
}

// ---- Emotes.

/// The kit of an emote starts and ends as what an aura shows: on the unit, until it is ended.
const SpellVisualEventRow& EmoteEvent(uint32_t kitId) {
    SpellVisualEventRow& row = s_emoteEvents[kitId];
    row.kitId = static_cast<int32_t>(kitId);
    row.startEvent = Event::EVENT_AURA_START;
    row.endEvent = Event::EVENT_AURA_END;
    row.targetType = SpellVisualEventRow::TARGET_TARGET;
    return row;
}

void StartOfEmote(CGObject_C* holder, const SpellVisualEventRow& row, const SpellVisualKitModelAttachRow* only) {
    NewerVisuals::Moment moment = MomentOf(nullptr, 0, Event::EVENT_AURA_START, holder->m_obj->m_guid, holder->m_obj->m_guid);
    moment.ofEmote = true;
    Where where;
    where.holder = holder;
    PlayKit(moment, row, only, where);
}

void EndOfEmote(CGObject_C* holder, const SpellVisualEventRow& row) {
    EndOn(holder, 0, WOWGUID(), [&row](const SpellVisualEventRow& started, bool) { return &started == &row; });

    if (RunningNewerVisuals* box = BoxOf(holder, false)) {
        std::erase_if(box->later, [&row](const RunningNewerVisuals::Later& later) { return later.event == &row; });
    }
}

const SpellVisualRow* OfId(int32_t spellId) {
    SpellRec spell;
    return spellId > 0 && g_spellDB.GetRecord(spellId, &spell) ? NewerVisuals::Of(&spell) : nullptr;
}

} // namespace

const char* NewerVisuals::ReasonName(Reason reason) {
    static const char* const NAMES[NUM_REASONS] = {
        "an event on a kind of target that is not known",
        "the object of an event is not there",
        "an event names a kit the table does not have",
        "a kit without any effect",
        "an effect of a type whose table the data does not have",
        "an effect of a type that is not known",
        "an effect names a row its table does not have",
        "a model said by an item or by a look of creature",
        "the file of a model is not in the data",
        "the model of the object lacks the attachment",
        "a sound the data does not have",
        "a looped sound that nothing would end",
        "an animation the client does not have",
        "an animation held while an aura lasts",
        "a procedure",
        "a missile without a model that can be shown",
    };
    return reason < NUM_REASONS ? NAMES[reason] : "";
}

const NewerVisuals::Counts& NewerVisuals::Counted() {
    return s_counts;
}

std::string NewerVisuals::Describe() {
    std::string text;
    char line[160];
    const auto add = [&](const char* what, uint32_t count) {
        if (count) {
            snprintf(line, sizeof(line), "%s: %u\n", what, count);
            text += line;
        }
    };
    add("kits started", s_counts.events);
    add("models shown", s_counts.models);
    add("sounds played", s_counts.sounds);
    add("animations played", s_counts.animations);
    add("missiles sent", s_counts.missiles);
    add("effects ended by a moment", s_counts.ended);
    add("starts and ends put off", s_counts.later);
    add("models placed without their positioner", s_counts.withoutPositioner);
    add("missiles flown without their motion", s_counts.withoutMotion);

    for (uint32_t reason = 0; reason < NUM_REASONS; reason++) {
        snprintf(line, sizeof(line), "left out, %s", ReasonName(static_cast<Reason>(reason)));
        add(line, s_counts.leftOut[reason]);
    }

    return text;
}

const SpellVisualRow* NewerVisuals::Find(int32_t visualId) {
    return visualId > 0 ? g_spellVisualTable.Find(static_cast<uint32_t>(visualId)) : nullptr;
}

int32_t NewerVisuals::VisualIdOf(const SpellRec* spell) {
    if (ViolenceGetLevel() < VIOLENCELEVEL_HIGH && spell->m_spellVisualID[1]) {
        return spell->m_spellVisualID[1];
    }

    return spell->m_spellVisualID[0];
}

const SpellVisualRow* NewerVisuals::Of(const SpellRec* spell) {
    return spell ? Find(VisualIdOf(spell)) : nullptr;
}

void NewerVisuals::Start(const Moment& moment) {
    if (!moment.visual) {
        return;
    }

    for (const SpellVisualEventRow* row : EventsOf(*moment.visual)) {
        if (row->startEvent != moment.event || !Concerns(moment, *row)) {
            continue;
        }

        if (row->startMinOffsetMs > 0 && PutOff(moment, *row, nullptr, static_cast<uint32_t>(row->startMinOffsetMs), false)) {
            continue;
        }

        StartRow(moment, *row, nullptr);
    }
}

void NewerVisuals::End(const Moment& moment) {
    if (!moment.visual) {
        return;
    }

    const SpellVisualRow* visual = moment.visual;
    const Holders holders(moment);
    std::vector<const SpellVisualEventRow*> delayed;

    // An end that has its own delay comes later, for its row alone.
    for (const SpellVisualEventRow* row : EventsOf(*visual)) {
        if (row->endEvent == moment.event && row->endMinOffsetMs > 0 && !moment.failed && PutOff(moment, *row, nullptr, static_cast<uint32_t>(row->endMinOffsetMs), true)) {
            delayed.push_back(row);
        }
    }

    for (CGObject_C* holder : { holders.caster, holders.target }) {
        EndOn(holder, moment.spellId, moment.caster, [&](const SpellVisualEventRow& row, bool loopedSound) {
            return row.visualId == visual->id && std::find(delayed.begin(), delayed.end(), &row) == delayed.end() && Ends(row, moment.event, loopedSound, moment.failed);
        });

        // What waited to start and would end now never starts.
        if (RunningNewerVisuals* box = BoxOf(holder, false)) {
            std::erase_if(box->later, [&](const RunningNewerVisuals::Later& later) {
                return !later.end && later.spellId == moment.spellId && later.visual == visual && OwnerOf(*later.event, later.caster) == OwnerOf(*later.event, moment.caster) && Ends(*later.event, moment.event, true, moment.failed);
            });
        }
    }
}

void NewerVisuals::PrecastStart(Unit caster, const SpellRec* spell, WOWGUID target) {
    if (const SpellVisualRow* visual = Of(spell)) {
        Start(MomentOf(visual, static_cast<uint32_t>(spell->m_ID), Event::EVENT_PRECAST_START, caster->m_obj->m_guid, target));
    }
}

void NewerVisuals::PrecastEnd(Unit caster, int32_t spellId, WOWGUID target, bool failed) {
    const SpellVisualRow* visual = OfId(spellId);

    if (!visual) {
        return;
    }

    Moment moment = MomentOf(visual, static_cast<uint32_t>(spellId), Event::EVENT_PRECAST_END, caster->m_obj->m_guid, target);
    moment.failed = failed;
    End(moment);

    if (!failed) {
        Start(moment);
    }

    SpellRec spell;
    uint32_t anim;

    if (g_spellDB.GetRecord(spellId, &spell) && CastingAnim(&spell, true, &anim)) {
        Units::UpdateBaseAnimation(caster, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }
}

void NewerVisuals::Go(Unit caster, const SpellRec* spell, const GoTargets& targets) {
    const SpellVisualRow* visual = Of(spell);

    if (!visual) {
        return;
    }

    // Whom the client does not know has no part in it.
    std::vector<Struck> struck;

    for (uint32_t index = 0; index < targets.hitCount; index++) {
        if (ObjectOf(targets.hits[index])) {
            struck.push_back({ targets.hits[index] });
        }
    }

    for (uint32_t index = 0; index < targets.missCount; index++) {
        if (ObjectOf(targets.misses[index])) {
            const bool reflected = targets.missReasons[index] == MISS_REFLECTED && !targets.reflectResults[index] && !(spell->m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_REFLECTION_ONLY_DEFENDS);
            struck.push_back({ targets.misses[index], true, reflected, targets.missReasons[index] });
        }
    }

    const uint32_t spellId = static_cast<uint32_t>(spell->m_ID);
    Moment cast = MomentOf(visual, spellId, Event::EVENT_CAST, caster->m_obj->m_guid, struck.empty() ? WOWGUID() : struck[0].guid);
    cast.hasPlace = targets.hasPlace;
    cast.place = targets.place;
    cast.transport = targets.transport;
    End(cast);
    Start(cast);

    RunningNewerVisuals::Flight flight;
    flight.flightOfCast = true;

    if (targets.hasPlace) {
        // One flight to the place, and there the impact on all those who were hit.
        flight.to = targets.place;
        flight.impactOfCast = true;
        flight.struck = std::move(struck);
        Launch(caster, *visual, *spell, flight);
        return;
    }

    if (struck.empty()) {
        // Nothing was hit and nothing flies: what waited for the impact ends here.
        cast.event = Event::EVENT_IMPACT;
        End(cast);
        return;
    }

    bool impactOfCast = true;

    for (const Struck& one : struck) {
        const bool impact = !one.missed || one.reflected;
        flight.target = one.guid;
        flight.struck = { one };
        flight.impactOfCast = impact && impactOfCast;
        Launch(caster, *visual, *spell, flight);
        flight.flightOfCast = false;
        impactOfCast = impactOfCast && !impact;
    }
}

void NewerVisuals::AuraStart(Unit unit, const SpellRec* spell, WOWGUID caster) {
    if (const SpellVisualRow* visual = Of(spell)) {
        Start(MomentOf(visual, static_cast<uint32_t>(spell->m_ID), Event::EVENT_AURA_START, caster ? caster : unit->m_obj->m_guid, unit->m_obj->m_guid));
    }
}

void NewerVisuals::AuraEnd(Unit unit, const SpellRec* spell, WOWGUID caster, bool last) {
    if (const SpellVisualRow* visual = Of(spell)) {
        const Moment moment = MomentOf(visual, static_cast<uint32_t>(spell->m_ID), Event::EVENT_AURA_END, caster ? caster : unit->m_obj->m_guid, unit->m_obj->m_guid);

        if (last) {
            End(moment);
        }

        Start(moment);
    }
}

void NewerVisuals::ChannelStart(Unit caster, const SpellRec* spell, WOWGUID target) {
    const SpellVisualRow* visual = Of(spell);

    if (!visual) {
        return;
    }

    const uint32_t spellId = static_cast<uint32_t>(spell->m_ID);

    if (RunningNewerVisuals* box = BoxOf(caster.Object(), true)) {
        std::erase_if(box->channels, [&](const RunningNewerVisuals::Channel& channel) { return channel.spellId == spellId; });
        box->channels.push_back({ spellId, target });
    }

    Start(MomentOf(visual, spellId, Event::EVENT_CHANNEL_START, caster->m_obj->m_guid, target));
}

void NewerVisuals::ChannelEnd(Unit caster, int32_t spellId) {
    const SpellVisualRow* visual = OfId(spellId);

    if (!visual) {
        return;
    }

    // The unit no longer says whom it channelled on: the box kept it.
    WOWGUID target{};

    if (RunningNewerVisuals* box = BoxOf(caster.Object(), false)) {
        for (const RunningNewerVisuals::Channel& channel : box->channels) {
            if (channel.spellId == static_cast<uint32_t>(spellId)) {
                target = channel.target;
            }
        }

        std::erase_if(box->channels, [&](const RunningNewerVisuals::Channel& channel) { return channel.spellId == static_cast<uint32_t>(spellId); });
    }

    const Moment moment = MomentOf(visual, static_cast<uint32_t>(spellId), Event::EVENT_CHANNEL_END, caster->m_obj->m_guid, target);
    End(moment);
    Start(moment);
}

void NewerVisuals::AreaStart(CGObject_C* area, const SpellRec* spell) {
    const SpellVisualRow* visual = Of(spell);

    if (!visual) {
        return;
    }

    if (EffectsOn(area, false)) {
        return;
    }

    Moment moment = MomentOf(visual, static_cast<uint32_t>(spell->m_ID), Event::EVENT_AREA_START, area->m_obj->m_guid, WOWGUID());
    moment.hasPlace = true;
    moment.place = area->GetPosition();
    Start(moment);
}

void NewerVisuals::AreaEnd(CGObject_C* area) {
    Gone(area);

    for (CEffect* effect = CEffect::FirstOrphan(); effect;) {
        CEffect* next = effect->m_next;

        if (effect->m_newerStarter == area->m_obj->m_guid) {
            if (effect->m_newerEvent && (!OneShot(*effect->m_newerEvent) || IsLoopedSound(*effect))) {
                EndEffect(area, effect);
            } else {
                // It ends by itself, without the area.
                effect->m_newerStarter = WOWGUID();
            }
        }

        effect = next;
    }
}

bool NewerVisuals::CastingAnim(const SpellRec* spell, bool casting, uint32_t* anim) {
    const SpellVisualRow* visual = Of(spell);

    if (!visual) {
        return false;
    }

    const uint32_t start = casting ? Event::EVENT_PRECAST_START : Event::EVENT_CHANNEL_START;

    for (const SpellVisualEventRow* row : EventsOf(*visual)) {
        if (row->startEvent != start || TargetTypeOf(*visual, *row) != SpellVisualEventRow::TARGET_CASTER) {
            continue;
        }

        for (const SpellVisualKitEffectRow* effect : EffectsOf(static_cast<uint32_t>(row->kitId))) {
            const SpellVisualAnimRow* found = effect->effectType == SpellVisualKitEffectRow::TYPE_ANIMATION ? g_spellVisualAnimTable.Find(effect->effect) : nullptr;

            if (!found) {
                continue;
            }

            if (Animation(found->loopAnimId)) {
                *anim = static_cast<uint32_t>(found->loopAnimId);
                return true;
            }
        }
    }

    return false;
}

RunningNewerVisuals::Emotes NewerVisuals::EmotesOf(Unit unit) {
    const RunningNewerVisuals* box = BoxOf(unit.Object(), false);
    return box ? box->emotes : RunningNewerVisuals::Emotes();
}

void NewerVisuals::ShowEmotes(Unit unit, const RunningNewerVisuals::Emotes& wanted) {
    CGObject_C* holder = unit.Object();
    RunningNewerVisuals* box = BoxOf(holder, !wanted.Nothing());

    if (!box) {
        return;
    }

    const RunningNewerVisuals::Emotes before = box->emotes;
    const bool again = before.model != wanted.model;
    box->emotes = wanted;

    for (const uint32_t kitId : { before.held, before.once == before.held ? 0 : before.once }) {
        if (kitId && (again || !wanted.Shows(kitId))) {
            EndOfEmote(holder, EmoteEvent(kitId));
        }
    }

    for (const uint32_t kitId : { wanted.held, wanted.once == wanted.held ? 0 : wanted.once }) {
        if (kitId && (again || !before.Shows(kitId))) {
            StartOfEmote(holder, EmoteEvent(kitId), nullptr);
        }
    }
}

bool NewerVisuals::KitAnim(uint32_t kitId, uint32_t* anim) {
    for (const SpellVisualKitEffectRow* effect : EffectsOf(kitId)) {
        const SpellVisualAnimRow* found = effect->effectType == SpellVisualKitEffectRow::TYPE_ANIMATION ? g_spellVisualAnimTable.Find(effect->effect) : nullptr;

        if (found && Animation(found->loopAnimId)) {
            *anim = static_cast<uint32_t>(found->loopAnimId);
            return true;
        }
    }

    return false;
}

void NewerVisuals::Tick() {
    if (s_active.empty()) {
        return;
    }

    const uint32_t now = OsGetAsyncTimeMs();
    std::vector<RunningNewerVisuals::Later> due;
    std::vector<RunningNewerVisuals::Flight> arrived;

    // What is done below may give a box to another object: the list grows at its end while it is walked.
    for (size_t index = 0; index < s_active.size();) {
        WOWGUID guid{};
        guid.m_guid = s_active[index];
        CGObject_C* holder = ObjectOf(guid);
        RunningNewerVisuals* box = BoxOf(holder, false);

        if (!box) {
            s_active.erase(s_active.begin() + static_cast<ptrdiff_t>(index));
            continue;
        }

        due.clear();
        arrived.clear();
        std::erase_if(box->later, [&](const RunningNewerVisuals::Later& later) {
            if (static_cast<int32_t>(now - later.due) < 0) {
                return false;
            }

            due.push_back(later);
            return true;
        });

        for (RunningNewerVisuals::Flight& flight : box->flights) {
            const float done = std::min(1.0f, static_cast<float>(now - flight.start) / static_cast<float>(flight.duration));

            if (CGObject_C* target = ObjectOf(flight.target)) {
                const float none[3] = {};
                flight.to = PointOf(target, flight.missile ? flight.missile->destinationAttachment : -1, flight.missile ? flight.missile->impactOffset : none);
            }

            if (CEffect* model = flight.tag ? Tagged(holder, flight.tag) : nullptr) {
                model->MoveInWorld(flight.from + (flight.to - flight.from) * done, Heading(flight.from, flight.to));
            }

            if (done >= 1.0f) {
                arrived.push_back(flight);
            }
        }

        std::erase_if(box->flights, [&](const RunningNewerVisuals::Flight& flight) { return static_cast<float>(now - flight.start) >= static_cast<float>(flight.duration); });

        for (const RunningNewerVisuals::Later& later : due) {
            if (!later.visual) {
                StartOfEmote(holder, *later.event, later.attach);
                continue;
            }

            Moment moment = MomentOf(later.visual, later.spellId, later.end ? later.event->endEvent : later.event->startEvent, later.caster, later.target);
            moment.hasPlace = later.hasPlace;
            moment.place = later.place;
            moment.transport = later.transport;

            if (later.end) {
                const Holders holders(moment);

                for (CGObject_C* on : { holders.caster, holders.target }) {
                    EndOn(on, later.spellId, later.caster, [&](const SpellVisualEventRow& row, bool) { return &row == later.event; });
                }
            } else {
                StartRow(moment, *later.event, later.attach);
            }
        }

        for (const RunningNewerVisuals::Flight& flight : arrived) {
            Arrive(holder, flight);
        }

        // The box may have been given more to do just above.
        box = BoxOf(holder, false);

        if (box && box->HoldsNone()) {
            Ecs::BoxRelease(holder->m_entity, Ecs::BOX_NEWER_VISUALS);
            s_active.erase(s_active.begin() + static_cast<ptrdiff_t>(index));
            continue;
        }

        index++;
    }
}

void NewerVisuals::Gone(CGObject_C* object) {
    if (object->m_entity && Ecs::BoxOf(object->m_entity, Ecs::BOX_NEWER_VISUALS)) {
        Ecs::BoxRelease(object->m_entity, Ecs::BOX_NEWER_VISUALS);
        std::erase(s_active, object->m_obj->m_guid.m_guid);
    }
}

uint32_t NewerVisuals::EffectsOn(const CGObject_C* object, bool lasting) {
    uint32_t count = 0;
    const bool area = IsArea(object);

    for (const CEffect* effect = area ? CEffect::FirstOrphan() : object->m_effectList; effect; effect = effect->m_next) {
        if (!(effect->m_newerEvent || effect->m_newerName) || (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_DESTROY_PENDING) || (area && effect->m_newerStarter != object->m_obj->m_guid)) {
            continue;
        }

        // A sound that does not loop ends with its file, a model of a one shot event with its animation.
        const bool sound = (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_SOUND_ONLY) != 0;
        const bool ends = sound ? !IsLoopedSound(*effect) : (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME) != 0;

        if (!lasting || !ends) {
            count++;
        }
    }

    return count;
}

uint32_t NewerVisuals::Waiting() {
    return static_cast<uint32_t>(s_active.size());
}
