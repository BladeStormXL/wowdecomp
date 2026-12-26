#include "tools/scripted-world/ScriptedWorld.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include "engine/console/ConsoleVar.h"
#include "engine/models/M2Model.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/SpellRec.h"
#include "game/data/tables/ClientTables.h"
#include "game/ecs/Ecs.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/DynamicObject.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include <cstdint>
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/network/Types.h"
#include "game/spells/Types.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/NewerVisuals.h"
#include "game/spells/PendingSpellCastData.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "tools/scripted-world/Fields.h"

/**
 * The scenes of the newer visuals of spells.
 *
 * "spell-visuals"       every newer visual of -part n/m, through each of its moments, on two people.
 * "spell-visual-show"   the spells of -spells, each by a caster on a target, held at the moment of -moment for a picture.
 * "spell-visual-cases"  what must leave nothing behind: a cast cut short, a death, an aura with a mount, a missile
 *                       whose target or whose caster goes, people who go in the middle of a cast or of a channel.
 * "spell-visual-rules"  on whom a row shows and how often: impacts, places, auras, two casters, areas; when a cast is seen.
 */

static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };
static ArgumentEntry s_spells("spells");
static ArgumentEntry s_moment("moment");
static ArgumentEntry s_frames("frames");
static ArgumentEntry s_ownPart("part");
static ArgumentEntry s_ownHold("hold");
static ArgumentEntry s_at("at");
using Event = SpellVisualEventRow::Event;

static const uint8_t BUFF = AURA_FLAG_EFFECT_0 | AURA_FLAG_CANCELABLE | AURA_FLAG_HAS_DURATION;

static CGObject_C* Object(uint64_t guid) {
    return ClntObjMgrObjectPtr(WOWGUID{ guid }, TYPE_OBJECT, __FILE__, __LINE__);
}

static uint32_t Lasting(uint64_t guid) {
    CGObject_C* object = Object(guid);
    return object ? NewerVisuals::EffectsOn(object, true) : 0;
}

static uint32_t Effects(uint64_t guid) {
    CGObject_C* object = Object(guid);
    return object ? NewerVisuals::EffectsOn(object, false) : 0;
}

static void TraceCounts(const char* when) {
    std::string text = NewerVisuals::Describe();
    size_t at = 0;
    Trace("counts %s:", when);

    while (at < text.size()) {
        const size_t end = text.find('\n', at);
        Trace("    %s", text.substr(at, end - at).c_str());
        at = end == std::string::npos ? text.size() : end + 1;
    }
}

// PendingSpellCast::OnSpellGo: the item the spell comes from (the caster when none), the caster, the count of the cast,
// the spell, the flags, the time of the server, who was hit, who was missed, the target.
static void SendGo(uint64_t caster, uint8_t castCount, uint32_t spell, const std::vector<uint64_t>& hits) {
    Out out;
    out.Packed(caster).Packed(caster).U8(castCount).U32(spell).U32(PendingSpellCastData::CAST_NONE).U32(ClockNow());
    out.U8(static_cast<uint8_t>(hits.size()));

    for (uint64_t hit : hits) {
        out.U64(hit);
    }

    out.U8(0);
    out.U32(static_cast<uint32_t>(SPELL_TARGET_TYPE::TARGET_FLAG_UNIT)).Packed(hits.empty() ? 0 : hits[0]);
    out.Send(SMSG_SPELL_GO);
}

static std::vector<int32_t> List(const char* list) {
    std::vector<int32_t> numbers;

    for (const char* at = list; *at;) {
        char* end = nullptr;
        numbers.push_back(static_cast<int32_t>(strtol(at, &end, 10)));

        if (end == at) {
            numbers.pop_back();
            break;
        }

        at = *end == ',' ? end + 1 : end;
    }

    return numbers;
}

/// The first spell of the client that names each newer visual, and how many spells name one.
static std::map<uint32_t, uint32_t> SpellsOfVisuals(uint32_t* spells) {
    std::map<uint32_t, uint32_t> first;
    *spells = 0;

    for (int32_t index = 0; index < g_spellDB.GetNumRecords(); index++) {
        SpellRec spell;

        if (!g_spellDB.GetRecordByIndex(index, &spell)) {
            continue;
        }

        if (const SpellVisualRow* visual = NewerVisuals::Of(&spell)) {
            ++*spells;
            first.emplace(visual->id, static_cast<uint32_t>(spell.m_ID));
        }
    }

    return first;
}

static bool HasEvent(const SpellVisualRow& visual, uint32_t start, int32_t target = 0) {
    for (const SpellVisualEventRow& row : g_spellVisualEventTable.Rows()) {
        if (row.visualId == visual.id && row.startEvent == start && (!target || row.targetType == target)) {
            return true;
        }
    }

    return false;
}

// ---- Scene "spell-visuals"

static Thing s_caster;
static Thing s_target;

namespace {

struct Walk {
    std::vector<const SpellVisualRow*> visuals;
    std::map<uint32_t, uint32_t> spellOf;
    size_t at = 0;
    uint32_t frame = 0;
    uint32_t perVisual = 28;
    uint32_t leftBehind = 0;
};

Walk s_walk;

NewerVisuals::Moment MomentOf(const SpellVisualRow* visual, uint32_t spell, uint32_t event, uint64_t caster, uint64_t target) {
    NewerVisuals::Moment moment;
    moment.visual = visual;
    moment.spellId = spell;
    moment.event = event;
    moment.caster = WOWGUID{ caster };
    moment.target = WOWGUID{ target };
    return moment;
}

void Both(const NewerVisuals::Moment& moment) {
    NewerVisuals::End(moment);
    NewerVisuals::Start(moment);
}

} // namespace

// One frame of the walk through the visuals of the part. True when all were played.
static bool WalkFrame() {
    Walk& walk = s_walk;

    if (walk.at >= walk.visuals.size()) {
        return true;
    }

    const SpellVisualRow* visual = walk.visuals[walk.at];
    const auto known = walk.spellOf.find(visual->id);
    // A visual no spell names is played for a number no spell has.
    const uint32_t spell = known != walk.spellOf.end() ? known->second : 3000000 + visual->id;
    const uint32_t step = walk.perVisual / 14;
    const bool fails = walk.at % 5 == 4;
    NewerVisuals::Moment moment = MomentOf(visual, spell, 0, s_caster.guid, s_target.guid);
    const auto at = [&](uint32_t event) {
        moment.event = event;
        return moment;
    };

    if (walk.frame == 0) {
        NewerVisuals::Start(at(Event::EVENT_PRECAST_START));
    } else if (walk.frame == 3 * step && fails) {
        // One visual in five: the cast fails, and the spell goes no further.
        moment.failed = true;
        NewerVisuals::End(at(Event::EVENT_PRECAST_END));
        walk.frame = 13 * step - 1;
    } else if (walk.frame == 3 * step) {
        Both(at(Event::EVENT_PRECAST_END));
        Both(at(Event::EVENT_CAST));
        moment.hasPlace = true;
        moment.place = { s_target.place.x, s_target.place.y, s_target.place.z };
        NewerVisuals::Start(at(Event::EVENT_TRAVEL_START));
    } else if (walk.frame == 6 * step) {
        moment.hasPlace = true;
        moment.place = { s_target.place.x, s_target.place.y, s_target.place.z };
        Both(at(Event::EVENT_TRAVEL_END));
        moment.hasPlace = false;
        Both(at(Event::EVENT_IMPACT));
    } else if (walk.frame == 7 * step) {
        NewerVisuals::Start(at(Event::EVENT_AURA_START));
        NewerVisuals::Start(at(Event::EVENT_CHANNEL_START));
        moment.hasPlace = true;
        moment.place = { s_target.place.x, s_target.place.y, s_target.place.z };
        NewerVisuals::Start(at(Event::EVENT_AREA_START));
    } else if (walk.frame == 12 * step) {
        Both(at(Event::EVENT_AURA_END));
        Both(at(Event::EVENT_CHANNEL_END));
        Both(at(Event::EVENT_AREA_END));
    } else if (walk.frame == 13 * step) {
        const uint32_t left = Lasting(s_caster.guid) + Lasting(s_target.guid);

        if (left && NewerVisuals::Waiting()) {
            // An end the rows put off is still to come: the walk waits for it here.
            return false;
        }

        if (left) {
            walk.leftBehind++;
            Check(false, "visual %u (spell %u): %u effects that do not end by themselves are left after its last moment", visual->id, spell, left);
        }
    }

    if (++walk.frame >= walk.perVisual) {
        walk.frame = 0;
        walk.at++;
    }

    return walk.at >= walk.visuals.size();
}

static void SceneSpellVisuals(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);
    script.After(500, "two people stand in front of the character", [] {
        const float ahead[2] = { std::cos(PLACE[3]), std::sin(PLACE[3]) };
        s_caster = MakePlayer(6200, "Visualcaster", PLACE[0] + ahead[0] * 8.0f + ahead[1] * 4.0f, PLACE[1] + ahead[1] * 8.0f - ahead[0] * 4.0f, PLACE[2], PLACE[3] + 1.5708f);
        s_target = MakePlayer(6201, "Visualtarget", PLACE[0] + ahead[0] * 8.0f - ahead[1] * 4.0f, PLACE[1] + ahead[1] * 8.0f + ahead[0] * 4.0f, PLACE[2], PLACE[3] - 1.5708f);
        Update().Create(s_caster).Create(s_target).Send();
    });
    script.When("they are there", [] { return HasObject(s_caster.guid) && HasObject(s_target.guid); }, 20000, [] {
        uint32_t part = 1, parts = 1, spells = 0;
        sscanf(Option("part", "1/1"), "%u/%u", &part, &parts);
        Check(part >= 1 && parts >= 1 && part <= parts, "-part %s names a part", Option("part", "1/1"));
        const std::span<const SpellVisualRow> all = g_spellVisualTable.Rows();
        s_walk = Walk();
        s_walk.spellOf = SpellsOfVisuals(&spells);
        // -frames <n>: how many frames a visual has for all its moments.
        s_walk.perVisual = std::max(14u, static_cast<uint32_t>(atoi(Option("frames", "28"))));

        for (size_t index = all.size() * (part - 1) / parts; index < all.size() * part / parts; index++) {
            s_walk.visuals.push_back(&all[index]);
        }

        uint32_t kits = 0, replaced = 0, withoutFile = 0, filesLeftOut = 0;
        SI2::NewerSoundKitCounts(&kits, &replaced, &withoutFile, &filesLeftOut);
        Trace("newer tables: %u visuals, %u events, %u kits, %u effects of kits, %u models on kits, %u models, %u missiles, %u animations, %u procedures", static_cast<uint32_t>(all.size()),
            static_cast<uint32_t>(g_spellVisualEventTable.Rows().size()), static_cast<uint32_t>(g_spellVisualKitTable.Rows().size()), static_cast<uint32_t>(g_spellVisualKitEffectTable.Rows().size()),
            static_cast<uint32_t>(g_spellVisualKitModelAttachTable.Rows().size()), static_cast<uint32_t>(g_spellVisualEffectNameTable.Rows().size()), static_cast<uint32_t>(g_spellVisualMissileTable.Rows().size()),
            static_cast<uint32_t>(g_spellVisualAnimTable.Rows().size()), static_cast<uint32_t>(g_spellProceduralEffectTable.Rows().size()));
        Trace("newer sounds: %u, %u of an id the 3.3.5 file has too, %u without any file, %u files beyond the tenth of a sound", kits, replaced, withoutFile, filesLeftOut);
        Trace("%u spells of the client name a newer visual; %u newer visuals are named by a spell", spells, static_cast<uint32_t>(s_walk.spellOf.size()));
        Trace("part %u of %u: %u visuals, %u frames each", part, parts, static_cast<uint32_t>(s_walk.visuals.size()), s_walk.perVisual);
        Check(!all.empty(), "the data has newer visuals");
    });
    script.When("every visual of the part went through its moments", WalkFrame, 900000, [] {
        Trace("%u visuals played, %u left an effect that does not end by itself", static_cast<uint32_t>(s_walk.at), s_walk.leftBehind);
        TraceCounts("after the last visual");
    });
    script.After(12000, "twelve seconds later, what plays once is over", [] {
        Trace("effects of newer visuals still on the two people: %u and %u; %u objects with something waiting", Effects(s_caster.guid), Effects(s_target.guid), NewerVisuals::Waiting());
        Check(Lasting(s_caster.guid) + Lasting(s_target.guid) == 0, "no effect that does not end by itself is on them");

        for (uint64_t guid : { s_caster.guid, s_target.guid }) {
            WOWGUID of;
            of.m_guid = guid;
            CGObject_C* object = ClntObjMgrObjectPtr(of, TYPE_OBJECT, __FILE__, __LINE__);

            for (const CEffect* effect = object ? object->m_effectList : nullptr; effect; effect = effect->m_next) {
                if (effect->m_newerEvent || effect->m_newerName) {
                    Trace("    still there: spell %u, flags 0x%X, model row %u, event row %u (start %d, end %d)", effect->m_spellId, static_cast<uint32_t>(effect->m_flags), effect->m_newerName ? effect->m_newerName->id : 0,
                        effect->m_newerEvent ? effect->m_newerEvent->id : 0, effect->m_newerEvent ? static_cast<int32_t>(effect->m_newerEvent->startEvent) : 0, effect->m_newerEvent ? static_cast<int32_t>(effect->m_newerEvent->endEvent) : 0);

                    if (CM2Model* model = effect->m_model) {
                        M2BoneSequenceInfo info = {};
                        const bool loaded = model->IsLoaded(0, 0);

                        if (loaded) {
                            model->GetBoneSequenceInfo(M2_KEY_BONE_NONE, info);
                        }

                        Trace("        model: loaded %d, in the map %d, sequence %u at %u of %u..%u, finished %u, complete %u, start time %u", loaded ? 1 : 0, effect->m_mapEntity ? 1 : 0, info.m_sequenceId, info.m_time, info.m_startTime, info.m_endTime,
                            info.m_finished, info.m_complete, effect->m_startTime);
                    } else {
                        Trace("        no model");
                    }
                }
            }
        }
        Update().OutOfRange({ s_caster.guid, s_target.guid }).Send();
    });
    script.After(500, "the two people are gone", [] {
        Check(!HasObject(s_caster.guid) && !HasObject(s_target.guid), "they are out of range");
        Check(NewerVisuals::Waiting() == 0 && Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS) == 0, "nothing waits: %u objects, %u boxes", NewerVisuals::Waiting(), Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS));
        Check(InWorld(), "still in the world");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_spellVisuals("spell-visuals", "every newer visual of spell of -part n/m goes through each of its moments on two people, and nothing that lasts is left", SceneSpellVisuals);

// ---- Scene "spell-visual-show"

namespace {

struct Lane {
    uint32_t spell = 0;
    Thing caster;
    Thing target;
    uint8_t casts = 0;
    bool went = false;
};

std::vector<Lane> s_lanes;
float s_laneLength = 6.0f;
uint32_t s_pictureMs = 0;
bool s_pictureOfFlight = false;

// For a picture taken at a known time of the real clock (-at, in seconds since the program began): each spell goes
// so that its missile is half way then, or so that it arrived a quarter of a second before.
bool GoForThePicture() {
    const uint32_t now = ClockSinceStartMs();
    bool all = true;

    for (Lane& lane : s_lanes) {
        if (lane.went) {
            continue;
        }

        SpellRec spell;
        const bool found = g_spellDB.GetRecord(static_cast<int32_t>(lane.spell), &spell) != 0;
        const uint32_t flight = found && spell.m_speed > 0.0f ? static_cast<uint32_t>(s_laneLength / spell.m_speed * 1000.0f) : 0;
        const uint32_t before = s_pictureOfFlight ? flight / 2 : flight + 250;

        if (now + before >= s_pictureMs) {
            SendGo(lane.caster.guid, ++lane.casts, lane.spell, { lane.target.guid });
            lane.went = true;
            Trace("%s: spell %u goes %u ms after the start of the program, its flight lasts %u ms", lane.caster.name.c_str(), lane.spell, now, flight);
        } else {
            all = false;
        }
    }

    return all;
}

void MakeLanes(const std::vector<int32_t>& spells, float width) {
    const float ahead[2] = { std::cos(PLACE[3]), std::sin(PLACE[3]) };
    s_lanes.clear();

    for (size_t index = 0; index < spells.size(); index++) {
        Lane lane;
        lane.spell = static_cast<uint32_t>(spells[index]);
        // The ground is open ahead and to the left of the character: each lane goes away from it, the caster near
        // and its target behind, the lanes side by side to the left.
        const float left = 1.5f + 2.6f * static_cast<float>(index);
        const float close = 10.0f;
        const float further = close + width;
        const float from[2] = { PLACE[0] + ahead[0] * close - ahead[1] * left, PLACE[1] + ahead[1] * close + ahead[0] * left };
        const float to[2] = { PLACE[0] + ahead[0] * further - ahead[1] * left, PLACE[1] + ahead[1] * further + ahead[0] * left };
        char name[32];
        snprintf(name, sizeof(name), "Caster%c", static_cast<char>('a' + index));
        lane.caster = MakePlayer(6302 + static_cast<uint32_t>(index) * 2, name, from[0], from[1], PLACE[2], PLACE[3]);
        snprintf(name, sizeof(name), "Target%c", static_cast<char>('a' + index));
        lane.target = MakePlayer(6303 + static_cast<uint32_t>(index) * 2, name, to[0], to[1], PLACE[2], PLACE[3] + 3.14159f);
        s_lanes.push_back(lane);
    }
}

} // namespace

Thing MakeArea(uint64_t guid, uint32_t spell, uint64_t caster, const float* place, uint32_t castTime) {
    Thing area;
    area.guid = guid;
    area.typeId = ID_DYNAMICOBJECT;
    area.place.x = place[0];
    area.place.y = place[1];
    area.place.z = place[2];
    area.SetGuid(F_GUID, guid).Set(F_TYPE, TYPE_OBJECT | TYPE_DYNAMICOBJECT).Set(F_ENTRY, spell).SetFloat(F_SCALE, 1.0f);
    area.SetGuid(OBJECT_END + CGDynamicObjectData::DYNAMICOBJECT_CASTER, caster).Set(OBJECT_END + CGDynamicObjectData::DYNAMICOBJECT_BYTES, 1);
    area.Set(OBJECT_END + CGDynamicObjectData::DYNAMICOBJECT_SPELLID, spell).SetFloat(OBJECT_END + CGDynamicObjectData::DYNAMICOBJECT_RADIUS, 8.0f);
    area.Set(OBJECT_END + CGDynamicObjectData::DYNAMICOBJECT_CASTTIME, castTime);
    return area;
}

uint32_t OfAreas(bool shown) {
    uint32_t count = 0;

    for (const CEffect* effect = CEffect::FirstOrphan(); effect; effect = effect->m_next) {
        if (effect->m_newerName || effect->m_newerEvent || effect->m_newerCaster) {
            count += !shown || (effect->m_mapEntity && effect->m_model && effect->m_model->IsLoaded(0, 0)) ? 1 : 0;
        }
    }

    return count;
}

namespace {

void SendLanes() {
    Update update;

    for (const Lane& lane : s_lanes) {
        update.Create(lane.caster).Create(lane.target);
    }

    update.Send();
}

bool LanesThere() {
    return std::all_of(s_lanes.begin(), s_lanes.end(), [](const Lane& lane) { return HasObject(lane.caster.guid) && HasObject(lane.target.guid); });
}

void DescribeLanes() {
    for (const Lane& lane : s_lanes) {
        SpellRec spell;
        const bool found = g_spellDB.GetRecord(static_cast<int32_t>(lane.spell), &spell) != 0;
        const SpellVisualRow* visual = found ? NewerVisuals::Of(&spell) : nullptr;
        Check(visual != nullptr, "spell %u names a newer visual", lane.spell);

        if (visual) {
            Trace("%s casts %u on %s: visual %u, speed %g, missile set %u; kits at the start of the cast %d, the cast %d, the flight %d, the impact %d, the aura %d, the channel %d", lane.caster.name.c_str(), lane.spell,
                lane.target.name.c_str(), visual->id, spell.m_speed, visual->missileSetId, HasEvent(*visual, Event::EVENT_PRECAST_START), HasEvent(*visual, Event::EVENT_CAST), HasEvent(*visual, Event::EVENT_TRAVEL_START),
                HasEvent(*visual, Event::EVENT_IMPACT), HasEvent(*visual, Event::EVENT_AURA_START), HasEvent(*visual, Event::EVENT_CHANNEL_START));
        }
    }
}

void TraceLanes(const char* when) {
    for (const Lane& lane : s_lanes) {
        Trace("%s: %s holds %u effects of newer visuals (%u that last), %s %u (%u)", when, lane.caster.name.c_str(), Effects(lane.caster.guid), Lasting(lane.caster.guid), lane.target.name.c_str(), Effects(lane.target.guid),
            Lasting(lane.target.guid));
    }

    Trace("%s: %u objects with something waiting", when, NewerVisuals::Waiting());
}

} // namespace

static void SceneSpellVisualShow(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);
    script.After(500, "a caster and a target for each spell of -spells, in lanes across the view", [] {
        const std::vector<int32_t> spells = List(Option("spells", ""));
        Check(!spells.empty(), "-spells names spells");
        // -moment missile: the targets stand far, so that a missile is in the air for long.
        s_laneLength = !strcmp(Option("moment", "cast"), "missile") ? 18.0f : 6.0f;
        MakeLanes(spells, s_laneLength);
        SendLanes();
    });
    script.When("they are there", LanesThere, 20000, DescribeLanes);

    // -moment: what is held for the picture. "cast": a cast of a minute. "missile" and "impact": the spell goes every
    // 1.2 s. "state": the aura of the spell on the target. "area": its area on the ground. "channel": a channel of a
    // minute. Each for -hold ms.
    const std::string moment = Option("moment", "cast");
    const uint32_t hold = static_cast<uint32_t>(atoi(Option("hold", "30000")));

    if (moment == "cast") {
        script.After(1500, "each caster starts a cast of a minute", [] {
            for (Lane& lane : s_lanes) {
                SendSpellStart(lane.caster.guid, ++lane.casts, lane.spell, 60000, lane.target.guid);
            }
        });
        script.After(hold, "the casts are held", [] {
            TraceLanes("in the cast");

            for (Lane& lane : s_lanes) {
                SendSpellFailure(lane.caster.guid, lane.casts, lane.spell, static_cast<uint8_t>(SpellCastResult::SPELL_FAILED_INTERRUPTED));
            }
        });
    } else if ((moment == "missile" || moment == "impact") && atoi(Option("at", "0")) > 0) {
        s_pictureMs = static_cast<uint32_t>(atoi(Option("at", "0"))) * 1000;
        s_pictureOfFlight = moment == "missile";
        script.When("each spell went for the picture", GoForThePicture, 120000);
        script.After(2000, "two seconds after the picture", [] {
            TraceLanes("after the picture");
        });
    } else if (moment == "missile" || moment == "impact") {
        for (uint32_t round = 0; round < hold / 1200; round++) {
            script.After(round ? 1200 : 1500, "each spell goes", [round] {
                for (Lane& lane : s_lanes) {
                    SendGo(lane.caster.guid, ++lane.casts, lane.spell, { lane.target.guid });
                }

                if (round == 3) {
                    TraceLanes("after the spell went four times");
                }
            });
        }
    } else if (moment == "state") {
        script.After(1500, "each target has the aura of the spell", [] {
            for (Lane& lane : s_lanes) {
                SendAuras(lane.target.guid, { { 0, lane.spell, BUFF, 80, 1, lane.caster.guid, 120000 } }, false);
            }
        });
        script.After(hold, "the auras are held, then taken away", [] {
            TraceLanes("under the aura");

            for (Lane& lane : s_lanes) {
                SendAuras(lane.target.guid, { { 0, 0, 0, 0, 0, 0, 0 } }, false);
            }
        });
    } else if (moment == "area") {
        script.After(1500, "the area of each spell lies between its caster and its target", [] {
            for (size_t index = 0; index < s_lanes.size(); index++) {
                const Lane& lane = s_lanes[index];
                const float place[3] = { (lane.caster.place.x + lane.target.place.x) / 2.0f, (lane.caster.place.y + lane.target.place.y) / 2.0f, lane.caster.place.z };
                Update().Create(MakeArea(0xF100000000000100ull + index, lane.spell, lane.caster.guid, place, ClockNow())).Send();
            }
        });
        script.After(hold, "the areas are held, then taken away", [] {
            Check(OfAreas(true) > 0, "models of the areas are in the map: %u", OfAreas(true));

            for (size_t index = 0; index < s_lanes.size(); index++) {
                SendDestroy(0xF100000000000100ull + index, false);
            }
        });
        script.When("nothing of them is left", [] { return OfAreas(false) == 0; }, 8000);
    } else {
        script.After(1500, "each caster channels the spell for a minute", [] {
            for (Lane& lane : s_lanes) {
                SetChannelFields(lane.caster, lane.spell, lane.target.guid);
                SendChannelStart(lane.caster.guid, lane.spell, 60000);
            }
        });
        script.After(hold, "the channels are held, then end", [] {
            TraceLanes("in the channel");

            for (Lane& lane : s_lanes) {
                SendChannelUpdate(lane.caster.guid, 0);
                SetChannelFields(lane.caster, 0, 0);
            }
        });
    }

    script.After(3000, "three seconds after the end", [] {
        TraceLanes("after the end");

        for (const Lane& lane : s_lanes) {
            Check(Lasting(lane.caster.guid) + Lasting(lane.target.guid) == 0, "spell %u: nothing that lasts is left on its caster or its target", lane.spell);
        }

        TraceCounts("of the scene");
        Check(InWorld(), "still in the world");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_spellVisualShow("spell-visual-show", "the spells of -spells, each by a caster on a target, held at the moment of -moment (cast, missile, impact, state, area, channel) for a picture", SceneSpellVisualShow);

// ---- Scene "spell-visual-cases"

namespace {

struct Cases {
    uint32_t precast = 0;       // a spell whose visual holds something on the caster while it casts
    uint32_t precastTarget = 0; // the same, on the target
    uint32_t aura = 0;          // a spell whose visual holds something on who has its aura
    uint32_t missile = 0;       // a spell with speed whose visual has missiles
    uint32_t channel = 0;       // a spell whose visual holds something in a channel
    Thing a, b, c, d;
    uint8_t casts = 0;
    uint64_t memoryBefore = 0;
};

Cases s_cases;

bool Holds(const SpellVisualRow& visual, uint32_t start, uint32_t end, int32_t target) {
    for (const SpellVisualEventRow& row : g_spellVisualEventTable.Rows()) {
        if (row.visualId != visual.id || row.startEvent != start || row.endEvent != end || row.targetType != target) {
            continue;
        }

        // Something that can be seen: a model of the kit.
        for (const SpellVisualKitEffectRow& effect : g_spellVisualKitEffectTable.Rows()) {
            if (effect.kitId == static_cast<uint32_t>(row.kitId) && effect.effectType == SpellVisualKitEffectRow::TYPE_MODEL_ATTACH) {
                const SpellVisualKitModelAttachRow* attach = g_spellVisualKitModelAttachTable.Find(effect.effect);

                if (attach && !(attach->startDelay > 0.0f)) {
                    return true;
                }
            }
        }
    }

    return false;
}

void FindCases() {
    Cases& cases = s_cases;

    for (int32_t index = 0; index < g_spellDB.GetNumRecords(); index++) {
        SpellRec spell;

        if (!g_spellDB.GetRecordByIndex(index, &spell)) {
            continue;
        }

        const SpellVisualRow* visual = NewerVisuals::Of(&spell);

        if (!visual) {
            continue;
        }

        const uint32_t id = static_cast<uint32_t>(spell.m_ID);

        if (!cases.precast && Holds(*visual, Event::EVENT_PRECAST_START, Event::EVENT_PRECAST_END, SpellVisualEventRow::TARGET_CASTER)) {
            cases.precast = id;
        }

        if (!cases.precastTarget && Holds(*visual, Event::EVENT_PRECAST_START, Event::EVENT_PRECAST_END, SpellVisualEventRow::TARGET_TARGET)) {
            cases.precastTarget = id;
        }

        if (!cases.aura && Holds(*visual, Event::EVENT_AURA_START, Event::EVENT_AURA_END, SpellVisualEventRow::TARGET_TARGET)) {
            cases.aura = id;
        }

        if (!cases.missile && spell.m_speed > 0.0f && spell.m_speed < 40.0f && visual->missileSetId && HasEvent(*visual, Event::EVENT_IMPACT)) {
            cases.missile = id;
        }

        if (!cases.channel && Holds(*visual, Event::EVENT_CHANNEL_START, Event::EVENT_CHANNEL_END, SpellVisualEventRow::TARGET_TARGET)) {
            cases.channel = id;
        }
    }

    Trace("spells of the cases: held on the caster in a cast %u, on the target in a cast %u, under an aura %u, with a missile %u, in a channel %u", cases.precast, cases.precastTarget, cases.aura, cases.missile, cases.channel);
    Check(cases.precast && cases.precastTarget && cases.aura && cases.missile && cases.channel, "the data has a spell for each case");
}

void MakeFour() {
    const float ahead[2] = { std::cos(PLACE[3]), std::sin(PLACE[3]) };
    const auto at = [&](float distance, float side, float* x, float* y) {
        *x = PLACE[0] + ahead[0] * distance - ahead[1] * side;
        *y = PLACE[1] + ahead[1] * distance + ahead[0] * side;
    };
    float x, y;
    at(8.0f, -5.0f, &x, &y);
    s_cases.a = MakePlayer(6400, "Casea", x, y, PLACE[2], PLACE[3] + 1.5708f);
    at(8.0f, 5.0f, &x, &y);
    s_cases.b = MakePlayer(6401, "Caseb", x, y, PLACE[2], PLACE[3] - 1.5708f);
    at(14.0f, -5.0f, &x, &y);
    s_cases.c = MakePlayer(6402, "Casec", x, y, PLACE[2], PLACE[3] + 1.5708f);
    at(34.0f, 25.0f, &x, &y);
    s_cases.d = MakePlayer(6403, "Cased", x, y, PLACE[2], PLACE[3] - 1.5708f);
}

void Clean(const char* what) {
    const Cases& cases = s_cases;
    uint32_t left = 0;

    for (const Thing* thing : { &cases.a, &cases.b, &cases.c, &cases.d }) {
        left += Lasting(thing->guid);
    }

    Check(left == 0, "%s: nothing that lasts is left on anyone (%u)", what, left);
}

void Dies(Thing& unit) {
    unit.Set(F_UNIT_HEALTH, 0).Set(F_UNIT_DYNAMIC_FLAGS, UNIT_DYNFLAG_DEAD);
    Update().Values(unit, { F_UNIT_HEALTH, F_UNIT_DYNAMIC_FLAGS }).Send();
}

} // namespace

static void SceneSpellVisualCases(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);
    script.After(500, "four people", [] {
        s_cases = Cases();
        MakeFour();
        Update().Create(s_cases.a).Create(s_cases.b).Create(s_cases.c).Create(s_cases.d).Send();
    });
    script.When("they are there", [] { return HasObject(s_cases.a.guid) && HasObject(s_cases.b.guid) && HasObject(s_cases.c.guid) && HasObject(s_cases.d.guid); }, 20000, FindCases);

    // ---- A cast cut short.
    script.After(1500, "A starts a cast of 5 s on B", [] {
        SendSpellStart(s_cases.a.guid, ++s_cases.casts, s_cases.precast, 5000, s_cases.b.guid);
    });
    script.After(1000, "the cast shows on A, and is interrupted", [] {
        Check(Lasting(s_cases.a.guid) > 0, "the cast holds something on A (%u)", Lasting(s_cases.a.guid));
        SendSpellFailure(s_cases.a.guid, s_cases.casts, s_cases.precast, static_cast<uint8_t>(SpellCastResult::SPELL_FAILED_INTERRUPTED));
    });
    script.After(400, "after the interruption", [] { Clean("a cast interrupted"); });

    // ---- A cast that holds something on its target, and the caster goes.
    script.After(300, "C starts a cast of 5 s on B, with a visual that shows on the target", [] {
        SendSpellStart(s_cases.c.guid, ++s_cases.casts, s_cases.precastTarget, 5000, s_cases.b.guid);
    });
    script.After(1000, "the cast shows on B, and C goes out of range", [] {
        Check(Lasting(s_cases.b.guid) > 0, "the cast of C holds something on B (%u)", Lasting(s_cases.b.guid));
        Update().OutOfRange({ s_cases.c.guid }).Send();
    });
    script.After(400, "C is gone", [] {
        Check(!HasObject(s_cases.c.guid), "C is out of range");
        Clean("the caster gone in its cast");
    });
    script.After(300, "C comes back", [] { Update().Create(s_cases.c).Send(); });
    script.When("C is there", [] { return HasObject(s_cases.c.guid); }, 20000);

    // ---- The caster dies in its cast.
    script.After(500, "A starts a cast of 5 s on B", [] {
        SendSpellStart(s_cases.a.guid, ++s_cases.casts, s_cases.precast, 5000, s_cases.b.guid);
    });
    script.After(1000, "A dies, and the server says its cast failed", [] {
        Check(Lasting(s_cases.a.guid) > 0, "the cast holds something on A (%u)", Lasting(s_cases.a.guid));
        Dies(s_cases.a);
        SendSpellFailure(s_cases.a.guid, s_cases.casts, s_cases.precast, static_cast<uint8_t>(SpellCastResult::SPELL_FAILED_INTERRUPTED));
    });
    script.After(400, "A is dead", [] {
        Check(ClientDead(s_cases.a.guid), "A is dead");
        Clean("the caster dead in its cast");
        s_cases.a.Set(F_UNIT_HEALTH, 12000).Set(F_UNIT_DYNAMIC_FLAGS, 0);
        Update().Values(s_cases.a, { F_UNIT_HEALTH, F_UNIT_DYNAMIC_FLAGS }).Send();
    });

    // ---- An aura, a mount under it, the aura removed; then an aura and its bearer goes.
    script.After(500, "B has an aura of A", [] {
        SendAuras(s_cases.b.guid, { { 0, s_cases.aura, BUFF, 80, 1, s_cases.a.guid, 60000 } }, false);
    });
    script.After(1000, "the aura shows on B, and B mounts", [] {
        Check(Lasting(s_cases.b.guid) > 0, "the aura holds something on B (%u)", Lasting(s_cases.b.guid));
        s_cases.b.Set(F_UNIT_MOUNTDISPLAYID, CreatureDisplay(3));
        Update().Values(s_cases.b, { F_UNIT_MOUNTDISPLAYID }).Send();
    });
    script.After(2000, "B is mounted with its aura, and steps down", [] {
        Trace("mounted: B holds %u effects of newer visuals that last", Lasting(s_cases.b.guid));
        s_cases.b.Set(F_UNIT_MOUNTDISPLAYID, 0);
        Update().Values(s_cases.b, { F_UNIT_MOUNTDISPLAYID }).Send();
    });
    script.After(1500, "the aura is taken away", [] {
        Trace("on foot again: B holds %u effects of newer visuals that last", Lasting(s_cases.b.guid));
        SendAuras(s_cases.b.guid, { { 0, 0, 0, 0, 0, 0, 0 } }, false);
    });
    script.After(400, "after the aura", [] { Clean("an aura removed"); });
    script.After(300, "B has the aura again, and the one who gave it goes out of range", [] {
        SendAuras(s_cases.b.guid, { { 0, s_cases.aura, BUFF, 80, 1, s_cases.a.guid, 60000 } }, false);
        Update().OutOfRange({ s_cases.a.guid }).Send();
    });
    script.After(1000, "the aura stays on B without A", [] {
        Check(!HasObject(s_cases.a.guid), "A is out of range");
        Check(Lasting(s_cases.b.guid) > 0, "the aura still holds something on B (%u)", Lasting(s_cases.b.guid));
        SendAuras(s_cases.b.guid, { { 0, 0, 0, 0, 0, 0, 0 } }, false);
    });
    script.After(400, "after the aura", [] {
        Clean("an aura removed without the one who gave it");
        Update().Create(s_cases.a).Send();
    });
    script.When("A is there", [] { return HasObject(s_cases.a.guid); }, 20000);

    // ---- A channel that holds something on the one who channels; it ends, then again and that one goes.
    script.After(500, "A channels on B", [] {
        SetChannelFields(s_cases.a, s_cases.channel, s_cases.b.guid);
        SendChannelStart(s_cases.a.guid, s_cases.channel, 20000);
    });
    script.After(1000, "the channel shows on A, and ends", [] {
        Check(Lasting(s_cases.a.guid) > 0 && Lasting(s_cases.b.guid) == 0, "the channel holds something on A (%u), nothing on B (%u)", Lasting(s_cases.a.guid), Lasting(s_cases.b.guid));
        SendChannelUpdate(s_cases.a.guid, 0);
        SetChannelFields(s_cases.a, 0, 0);
    });
    script.After(400, "after the channel", [] {
        Clean("a channel ended");
        Check(NewerVisuals::Waiting() == 0, "nothing waits (%u)", NewerVisuals::Waiting());
    });
    script.After(300, "A channels on B again, and A goes out of range", [] {
        SetChannelFields(s_cases.a, s_cases.channel, s_cases.b.guid);
        SendChannelStart(s_cases.a.guid, s_cases.channel, 20000);
    });
    script.After(1000, "A goes in its channel", [] {
        Check(Lasting(s_cases.a.guid) > 0 && Lasting(s_cases.b.guid) == 0, "the channel holds something on A (%u), nothing on B (%u)", Lasting(s_cases.a.guid), Lasting(s_cases.b.guid));
        s_cases.a.SetGuid(F_UNIT_CHANNEL_OBJECT, 0).Set(F_UNIT_CHANNEL_SPELL, 0);
        Update().OutOfRange({ s_cases.a.guid }).Send();
    });
    script.After(400, "A is gone", [] {
        Clean("the caster gone in its channel");
        Check(NewerVisuals::Waiting() == 0 && Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS) == 0, "nothing waits: %u objects, %u boxes", NewerVisuals::Waiting(), Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS));
        Update().Create(s_cases.a).Send();
    });
    script.When("A is there", [] { return HasObject(s_cases.a.guid); }, 20000);

    // ---- A missile: its target goes while it flies; then its caster.
    script.After(500, "the spell of A goes at D, who stands far", [] {
        SendGo(s_cases.a.guid, ++s_cases.casts, s_cases.missile, { s_cases.d.guid });
    });
    script.After(300, "a missile flies, and D goes out of range", [] {
        Check(NewerVisuals::Waiting() == 1 && Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS) == 1, "A has a missile in flight: %u objects, %u boxes", NewerVisuals::Waiting(), Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS));
        Trace("in flight: A holds %u effects of newer visuals", Effects(s_cases.a.guid));
        Update().OutOfRange({ s_cases.d.guid }).Send();
    });
    script.After(6000, "the missile came where D stood", [] {
        Check(NewerVisuals::Waiting() == 0 && Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS) == 0, "nothing flies: %u objects, %u boxes", NewerVisuals::Waiting(), Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS));
        Clean("a missile whose target went");
        Update().Create(s_cases.d).Send();
    });
    script.When("D is there", [] { return HasObject(s_cases.d.guid); }, 20000);
    script.After(500, "the spell of A goes at D again", [] {
        SendGo(s_cases.a.guid, ++s_cases.casts, s_cases.missile, { s_cases.d.guid });
    });
    script.After(300, "a missile flies, and A goes out of range", [] {
        Check(Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS) == 1, "A has a missile in flight: %u boxes", Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS));
        Update().OutOfRange({ s_cases.a.guid }).Send();
    });
    script.After(400, "A is gone with its missile", [] {
        Check(!HasObject(s_cases.a.guid), "A is out of range");
        Check(NewerVisuals::Waiting() == 0 && Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS) == 0, "nothing flies: %u objects, %u boxes", NewerVisuals::Waiting(), Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS));
        Clean("a missile whose caster went");
        Update().Create(s_cases.a).Send();
    });
    script.When("A is there", [] { return HasObject(s_cases.a.guid); }, 20000);

    // ---- The same things many times: the memory of the process does not grow with them.
    script.After(3000, "the memory before 300 rounds", [] { s_cases.memoryBefore = MemoryNow(); });

    for (uint32_t round = 0; round < 300; round++) {
        script.After(50, "a cast starts on B, B has an aura, the spell with a missile goes at B", [] {
            SendSpellStart(s_cases.a.guid, ++s_cases.casts, s_cases.precast, 5000, s_cases.b.guid);
            SendAuras(s_cases.b.guid, { { 0, s_cases.aura, BUFF, 80, 1, s_cases.a.guid, 60000 } }, false);
            SendGo(s_cases.c.guid, 1, s_cases.missile, { s_cases.b.guid });
        });
        script.After(50, "the cast fails, the aura goes", [] {
            SendSpellFailure(s_cases.a.guid, s_cases.casts, s_cases.precast, static_cast<uint8_t>(SpellCastResult::SPELL_FAILED_INTERRUPTED));
            SendAuras(s_cases.b.guid, { { 0, 0, 0, 0, 0, 0, 0 } }, false);
        });
    }

    script.After(8000, "eight seconds after the last round", [] {
        const uint64_t now = MemoryNow();
        Trace("memory of the process: %llu KB before the 300 rounds, %llu KB after", static_cast<unsigned long long>(s_cases.memoryBefore / 1024), static_cast<unsigned long long>(now / 1024));
        Check(now < s_cases.memoryBefore + 24 * 1024 * 1024, "the 300 rounds did not grow the memory by 24 MB");
        Clean("300 rounds");
        Check(NewerVisuals::Waiting() == 0 && Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS) == 0, "nothing waits: %u objects, %u boxes", NewerVisuals::Waiting(), Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS));
        Trace("effects of newer visuals still playing: %u on A, %u on B, %u on C, %u on D", Effects(s_cases.a.guid), Effects(s_cases.b.guid), Effects(s_cases.c.guid), Effects(s_cases.d.guid));
        TraceCounts("of the scene");
        Update().OutOfRange({ s_cases.a.guid, s_cases.b.guid, s_cases.c.guid, s_cases.d.guid }).Send();
    });
    script.After(500, "everyone is gone", [] {
        Check(NewerVisuals::Waiting() == 0 && Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS) == 0, "nothing waits: %u objects, %u boxes", NewerVisuals::Waiting(), Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS));
        Check(InWorld(), "still in the world");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_spellVisualCases("spell-visual-cases", "newer visuals of spells when a cast is cut short, a caster dies or goes, an aura meets a mount, a missile loses its target or its caster: nothing left behind", SceneSpellVisualCases);

// ---- Scene "spell-visual-rules"

namespace {

struct Rules {
    uint32_t impact = 0;       // no speed, an impact row for the caster and one for the target
    uint32_t impactCaster = 0; // no speed, no other impact row than one for the caster
    uint32_t impactPlace = 0;  // no speed, an impact row at a place, with a model
    uint32_t cast = 0;         // a cast time, and an animation held while it lasts
    uint32_t castAnim = 0;
    uint32_t auraCaster = 0;   // an aura row for the caster alone
    uint32_t auraBoth = 0;     // an aura row for the caster and one for the target
    uint32_t area = 0;         // an area with a looped sound and a model
    uint32_t thrownArea = 0;   // an area of a spell with speed
    Thing ground;
    Thing late;
    float place[3] = {};
    uint32_t before = 0;
    uint32_t held = 0;
    uint32_t casts = 0;
};

Rules s_rules;

uint32_t RowsOf(const SpellVisualRow& visual, uint32_t start, int32_t target) {
    uint32_t count = 0;

    for (const SpellVisualEventRow& row : g_spellVisualEventTable.Rows()) {
        count += row.visualId == visual.id && row.startEvent == start && (!target || row.targetType == target) ? 1 : 0;
    }

    return count;
}

bool HasEffectOfType(const SpellVisualRow& visual, uint32_t start, uint32_t type, bool loopedSound, int32_t target = 0) {
    for (const SpellVisualEventRow& row : g_spellVisualEventTable.Rows()) {
        if (row.visualId != visual.id || row.startEvent != start || (target && row.targetType != target)) {
            continue;
        }

        for (const SpellVisualKitEffectRow& effect : g_spellVisualKitEffectTable.Rows()) {
            if (effect.kitId == static_cast<uint32_t>(row.kitId) && effect.effectType == type && (!loopedSound || SI2::IsSoundKitLooping(static_cast<int32_t>(effect.effect)))) {
                return true;
            }
        }
    }

    return false;
}

} // namespace

void NewerAreaSpells(uint32_t& lasting, uint32_t& thrown) {
    lasting = 0;
    thrown = 0;

    for (int32_t index = 0; index < g_spellDB.GetNumRecords(); index++) {
        SpellRec spell;
        const SpellVisualRow* visual = g_spellDB.GetRecordByIndex(index, &spell) ? NewerVisuals::Of(&spell) : nullptr;

        if (!visual || !HasEffectOfType(*visual, Event::EVENT_AREA_START, SpellVisualKitEffectRow::TYPE_MODEL_ATTACH, false)) {
            continue;
        }

        if (!lasting && HasEffectOfType(*visual, Event::EVENT_AREA_START, SpellVisualKitEffectRow::TYPE_SOUND, true)) {
            lasting = static_cast<uint32_t>(spell.m_ID);
        }

        if (!thrown && spell.m_speed > 5.0f) {
            thrown = static_cast<uint32_t>(spell.m_ID);
        }
    }
}

namespace {

void FindRules() {
    Rules& rules = s_rules;
    rules = Rules();

    for (int32_t index = 0; index < g_spellDB.GetNumRecords(); index++) {
        SpellRec spell;
        const SpellVisualRow* visual = g_spellDB.GetRecordByIndex(index, &spell) ? NewerVisuals::Of(&spell) : nullptr;

        if (!visual) {
            continue;
        }

        const uint32_t id = static_cast<uint32_t>(spell.m_ID);
        const uint32_t onCaster = RowsOf(*visual, Event::EVENT_IMPACT, SpellVisualEventRow::TARGET_CASTER);
        const uint32_t onTarget = RowsOf(*visual, Event::EVENT_IMPACT, SpellVisualEventRow::TARGET_TARGET);
        const uint32_t atPlace = RowsOf(*visual, Event::EVENT_IMPACT, SpellVisualEventRow::TARGET_AREA);
        const uint32_t impacts = RowsOf(*visual, Event::EVENT_IMPACT, 0);
        const bool none = spell.m_speed == 0.0f;

        if (!rules.impact && none && onCaster == 1 && onTarget == 1 && impacts == 2 && HasEffectOfType(*visual, Event::EVENT_IMPACT, SpellVisualKitEffectRow::TYPE_MODEL_ATTACH, false)) {
            rules.impact = id;
        }

        if (!rules.impactCaster && none && onCaster == 1 && impacts == 1) {
            rules.impactCaster = id;
        }

        if (!rules.impactPlace && none && atPlace == 1 && impacts == 1 && HasEffectOfType(*visual, Event::EVENT_IMPACT, SpellVisualKitEffectRow::TYPE_MODEL_ATTACH, false)) {
            rules.impactPlace = id;
        }

        if (!rules.cast && SpellRec::GetCastTime(&spell, 0, 0, 1) > 0 && NewerVisuals::CastingAnim(&spell, true, &rules.castAnim)) {
            rules.cast = id;
        }

        const uint32_t auras = RowsOf(*visual, Event::EVENT_AURA_START, 0);

        if (RowsOf(*visual, Event::EVENT_AURA_START, SpellVisualEventRow::TARGET_CASTER) == 1 && HasEffectOfType(*visual, Event::EVENT_AURA_START, SpellVisualKitEffectRow::TYPE_MODEL_ATTACH, false, SpellVisualEventRow::TARGET_CASTER)) {
            if (!rules.auraCaster && auras == 1) {
                rules.auraCaster = id;
            } else if (!rules.auraBoth && auras == 2 && RowsOf(*visual, Event::EVENT_AURA_START, SpellVisualEventRow::TARGET_TARGET) == 1) {
                rules.auraBoth = id;
            }
        }
    }

    NewerAreaSpells(rules.area, rules.thrownArea);
    Trace("spells of the rules: impact %u, impact on the caster alone %u, impact at a place %u, cast with animation %u of %u, aura on the caster %u, aura on both %u, area %u, thrown area %u", rules.impact, rules.impactCaster, rules.impactPlace,
        rules.castAnim, rules.cast, rules.auraCaster, rules.auraBoth, rules.area, rules.thrownArea);
    Check(rules.impact && rules.impactCaster && rules.impactPlace && rules.cast && rules.auraCaster && rules.auraBoth && rules.area, "the data has a spell for each rule but the thrown area, which it may lack");
}

/// How many models and sounds the rows of this moment started and still hold on the object, of one kind of target or of any.
uint32_t Held(uint64_t guid, uint32_t start, int32_t target) {
    CGObject_C* object = Object(guid);
    uint32_t count = 0;

    for (const CEffect* effect = object ? object->m_effectList : nullptr; effect; effect = effect->m_next) {
        if (effect->m_newerEvent && effect->m_newerEvent->startEvent == start && (!target || effect->m_newerEvent->targetType == target) && !(effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_DESTROY_PENDING)) {
            count++;
        }
    }

    return count;
}

uint32_t Torso(uint64_t guid) {
    Unit unit = Unit::From(Object(guid));
    return unit ? Units::GetCurrentTorsoAnimId(unit) : 0;
}

uint32_t KitsStarted() {
    return NewerVisuals::Counted().events;
}

const SpellVisualRow& VisualOf(uint32_t id) {
    SpellRec spell;
    g_spellDB.GetRecord(static_cast<int32_t>(id), &spell);
    return *NewerVisuals::Of(&spell);
}

} // namespace

// The same packet as SendGo, with who was missed and the place the spell was cast at.
void SendGoAt(uint64_t caster, uint8_t castCount, uint32_t spell, const std::vector<uint64_t>& hits, const std::vector<uint64_t>& misses, const float* place, uint32_t serverTime) {
    Out out;
    out.Packed(caster).Packed(caster).U8(castCount).U32(spell).U32(PendingSpellCastData::CAST_NONE).U32(serverTime);
    out.U8(static_cast<uint8_t>(hits.size()));

    for (uint64_t hit : hits) {
        out.U64(hit);
    }

    out.U8(static_cast<uint8_t>(misses.size()));

    for (uint64_t miss : misses) {
        out.U64(miss).U8(MISS_RESIST);
    }

    const uint64_t target = !hits.empty() ? hits[0] : !misses.empty() ? misses[0] : 0;
    out.U32(static_cast<uint32_t>(SPELL_TARGET_TYPE::TARGET_FLAG_UNIT) | (place ? static_cast<uint32_t>(SPELL_TARGET_TYPE::TARGET_FLAG_DEST_LOCATION) : 0)).Packed(target);

    if (place) {
        out.Packed(0).F32(place[0]).F32(place[1]).F32(place[2]).U8(0);
    }

    out.Send(SMSG_SPELL_GO);
}

static void SceneSpellVisualRules(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);
    script.After(500, "four people", [] {
        s_cases = Cases();
        MakeFour();
        Update().Create(s_cases.a).Create(s_cases.b).Create(s_cases.c).Create(s_cases.d).Send();
    });
    script.When("they are there", [] { return HasObject(s_cases.a.guid) && HasObject(s_cases.b.guid) && HasObject(s_cases.c.guid) && HasObject(s_cases.d.guid); }, 20000, [] {
        FindCases();
        FindRules();
        // Ahead of the character, in sight, away from the four.
        const float ahead[2] = { std::cos(PLACE[3]), std::sin(PLACE[3]) };
        s_rules.place[0] = PLACE[0] + ahead[0] * 5.0f;
        s_rules.place[1] = PLACE[1] + ahead[1] * 5.0f;
        s_rules.place[2] = PLACE[2];

        // The runs have the sound off, and a sound that does not start leaves no effect. The output is none either way.
        if (CVar* sound = CVar::Lookup("Sound_EnableAllSound")) {
            sound->Set("1", true, false, false, true);
        }
    });

    // ---- The animation of a cast begins with the cast.
    script.After(1500, "A starts a cast of 5 s with an animation", [] {
        SendSpellStart(s_cases.a.guid, ++s_cases.casts, s_rules.cast, 5000, s_cases.b.guid);
    });
    script.After(200, "200 ms later", [] {
        Check(Torso(s_cases.a.guid) == s_rules.castAnim, "A plays animation %u of its cast (%u)", s_rules.castAnim, Torso(s_cases.a.guid));
        SendSpellFailure(s_cases.a.guid, s_cases.casts, s_rules.cast, static_cast<uint8_t>(SpellCastResult::SPELL_FAILED_INTERRUPTED));
    });

    // ---- On whom an impact shows, and how often.
    script.After(1500, "a spell without speed of A hits three others", [] {
        s_rules.before = KitsStarted();
        SendGoAt(s_cases.a.guid, ++s_cases.casts, s_rules.impact, { s_cases.b.guid, s_cases.c.guid, s_cases.d.guid }, {}, nullptr, ClockNow());
    });
    script.After(60, "after the hits", [] {
        const uint32_t cast = RowsOf(VisualOf(s_rules.impact), Event::EVENT_CAST, 0);
        Check(Held(s_cases.a.guid, Event::EVENT_IMPACT, 0) == 0, "no impact shows on A, who hit the others (%u)", Held(s_cases.a.guid, Event::EVENT_IMPACT, 0));
        Check(Held(s_cases.b.guid, Event::EVENT_IMPACT, SpellVisualEventRow::TARGET_TARGET) > 0 && Held(s_cases.c.guid, Event::EVENT_IMPACT, SpellVisualEventRow::TARGET_TARGET) > 0, "the impact shows on B and on C");
        Check(KitsStarted() - s_rules.before == cast + 3, "%u kits of the cast and one on each of the three: %u", cast, KitsStarted() - s_rules.before);
    });
    script.After(3000, "the same spell hits A himself", [] {
        SendGoAt(s_cases.a.guid, ++s_cases.casts, s_rules.impact, { s_cases.a.guid }, {}, nullptr, ClockNow());
    });
    script.After(60, "after the hit", [] {
        Check(Held(s_cases.a.guid, Event::EVENT_IMPACT, SpellVisualEventRow::TARGET_CASTER) > 0 && Held(s_cases.a.guid, Event::EVENT_IMPACT, SpellVisualEventRow::TARGET_TARGET) == 0, "the row for the caster shows on A, not the one for the target");
    });
    script.After(3000, "a spell whose impact is for the caster alone hits three others", [] {
        s_rules.before = KitsStarted();
        SendGoAt(s_cases.a.guid, ++s_cases.casts, s_rules.impactCaster, { s_cases.b.guid, s_cases.c.guid, s_cases.d.guid }, {}, nullptr, ClockNow());
    });
    script.After(60, "after the hits", [] {
        const uint32_t cast = RowsOf(VisualOf(s_rules.impactCaster), Event::EVENT_CAST, 0);
        Check(KitsStarted() - s_rules.before == cast + 1, "%u kits of the cast and one impact for the whole cast: %u", cast, KitsStarted() - s_rules.before);
    });

    // ---- A place: once for the cast, where the spell was cast, hits or not.
    script.After(1500, "a spell with an impact at a place is cast at a place and hits three", [] {
        s_rules.before = KitsStarted();
        SendGoAt(s_cases.a.guid, ++s_cases.casts, s_rules.impactPlace, { s_cases.b.guid, s_cases.c.guid, s_cases.d.guid }, {}, s_rules.place, ClockNow());
    });
    script.After(60, "after the hits", [] {
        const uint32_t cast = RowsOf(VisualOf(s_rules.impactPlace), Event::EVENT_CAST, 0);
        Check(KitsStarted() - s_rules.before == cast + 1, "%u kits of the cast and one at the place: %u", cast, KitsStarted() - s_rules.before);
        CGObject_C* object = Object(s_cases.a.guid);
        bool there = false;

        for (const CEffect* effect = object ? object->m_effectList : nullptr; effect; effect = effect->m_next) {
            if (effect->m_newerName && effect->m_newerEvent && effect->m_newerEvent->targetType == SpellVisualEventRow::TARGET_AREA) {
                there = std::fabs(effect->m_position.x - s_rules.place[0]) < 0.1f && std::fabs(effect->m_position.y - s_rules.place[1]) < 0.1f;
            }
        }

        Check(there, "its model is at the place of the cast, not on those it hit");
    });

    // ---- A missed target has its missile, and no impact.
    script.After(1500, "a spell with a missile misses D", [] {
        s_rules.before = NewerVisuals::Counted().missiles;
        SendGoAt(s_cases.a.guid, ++s_cases.casts, s_cases.missile, {}, { s_cases.d.guid }, nullptr, ClockNow());
    });
    script.After(300, "in flight", [] { Check(NewerVisuals::Counted().missiles > s_rules.before && NewerVisuals::Waiting() == 1, "a missile flies to D: %u", NewerVisuals::Counted().missiles - s_rules.before); });
    script.When("it arrived", [] { return NewerVisuals::Waiting() == 0; }, 8000, [] { Check(Held(s_cases.d.guid, Event::EVENT_IMPACT, 0) == 0, "no impact shows on D, who was missed"); });

    // ---- The rows of an aura.
    script.After(500, "B has an aura of A whose row is for the caster alone, and another with a row for each", [] {
        SendAuras(s_cases.b.guid, { { 0, s_rules.auraCaster, BUFF, 80, 1, s_cases.a.guid, 60000 }, { 1, s_rules.auraBoth, BUFF, 80, 1, s_cases.a.guid, 60000 } }, false);
    });
    script.After(1000, "the auras show", [] {
        Check(Held(s_cases.a.guid, Event::EVENT_AURA_START, 0) == 0, "nothing of the auras of B is on A (%u)", Held(s_cases.a.guid, Event::EVENT_AURA_START, 0));
        Check(Held(s_cases.b.guid, Event::EVENT_AURA_START, SpellVisualEventRow::TARGET_TARGET) > 0 && Held(s_cases.b.guid, Event::EVENT_AURA_START, SpellVisualEventRow::TARGET_CASTER) == 0, "the row for the target alone is on B");
        SendAuras(s_cases.b.guid, { { 0, 0, 0, 0, 0, 0, 0 }, { 1, 0, 0, 0, 0, 0, 0 } }, false);
        SendAuras(s_cases.a.guid, { { 0, s_rules.auraCaster, BUFF, 80, 1, s_cases.a.guid, 60000 }, { 1, s_rules.auraBoth, BUFF, 80, 1, s_cases.a.guid, 60000 } }, false);
    });
    script.After(1000, "A has them of himself", [] {
        Check(Lasting(s_cases.b.guid) == 0, "nothing is left on B (%u)", Lasting(s_cases.b.guid));
        Check(Held(s_cases.a.guid, Event::EVENT_AURA_START, SpellVisualEventRow::TARGET_CASTER) > 1 && Held(s_cases.a.guid, Event::EVENT_AURA_START, SpellVisualEventRow::TARGET_TARGET) == 0, "the rows for the caster are on A, not the one for the target");
        SendAuras(s_cases.a.guid, { { 0, 0, 0, 0, 0, 0, 0 }, { 1, 0, 0, 0, 0, 0, 0 } }, false);
    });
    script.After(500, "B has the same aura of A and of C", [] {
        Clean("the auras of A removed");
        SendAuras(s_cases.b.guid, { { 0, s_cases.aura, BUFF, 80, 1, s_cases.a.guid, 60000 }, { 1, s_cases.aura, BUFF, 80, 1, s_cases.c.guid, 60000 } }, false);
    });
    script.After(500, "the one of A ends", [] {
        s_rules.held = Lasting(s_cases.b.guid);
        SendAuras(s_cases.b.guid, { { 0, 0, 0, 0, 0, 0, 0 } }, false);
    });
    script.After(500, "the one of C stays", [] {
        Check(s_rules.held > 0 && Lasting(s_cases.b.guid) == s_rules.held, "B still shows the aura of C: %u, %u before", Lasting(s_cases.b.guid), s_rules.held);
        SendAuras(s_cases.b.guid, { { 1, 0, 0, 0, 0, 0, 0 } }, false);
    });

    // ---- Two channel the same spell on one.
    script.After(500, "A and C channel the same spell on B", [] {
        Clean("both auras removed");

        for (Thing* unit : { &s_cases.a, &s_cases.c }) {
            SetChannelFields(*unit, s_cases.channel, s_cases.b.guid);
            SendChannelStart(unit->guid, s_cases.channel, 20000);
        }
    });
    script.After(1000, "A stops", [] {
        s_rules.held = Lasting(s_cases.c.guid);
        Check(s_rules.held > 0 && Lasting(s_cases.a.guid) == s_rules.held, "A and C show the same: %u and %u", Lasting(s_cases.a.guid), s_rules.held);
        SendChannelUpdate(s_cases.a.guid, 0);
        SetChannelFields(s_cases.a, 0, 0);
    });
    script.After(1000, "C goes on", [] {
        Check(Lasting(s_cases.c.guid) == s_rules.held && Lasting(s_cases.a.guid) == 0, "C keeps what its channel shows (%u of %u), A nothing (%u)", Lasting(s_cases.c.guid), s_rules.held, Lasting(s_cases.a.guid));
        SendChannelUpdate(s_cases.c.guid, 0);
        SetChannelFields(s_cases.c, 0, 0);
    });

    // ---- A person who comes with an aura, on a mount: the models of both come after the aura.
    script.After(500, "someone comes on a mount, with an aura", [] {
        Clean("both channels ended");
        s_rules.late = MakePlayer(6409, "Caselate", s_rules.place[0], s_rules.place[1], s_rules.place[2], PLACE[3]);
        s_rules.late.Set(F_UNIT_MOUNTDISPLAYID, CreatureDisplay(5));
        Update().Create(s_rules.late).Send();
        SendAuras(s_rules.late.guid, { { 0, s_cases.aura, BUFF, 80, 1, s_cases.a.guid, 60000 } }, false);
    });
    script.After(4000, "the models are there", [] {
        Check(Lasting(s_rules.late.guid) > 0, "the aura shows on who came with it (%u)", Lasting(s_rules.late.guid));
        Update().OutOfRange({ s_rules.late.guid }).Send();
    });

    // ---- An area: a dynamic object.
    script.After(500, "an area", [] {
        s_rules.ground = MakeArea(0xF100000000000077ull, s_rules.area, s_cases.a.guid, s_rules.place, ClockNow());
        Update().Create(s_rules.ground).Send();
    });
    script.After(4000, "the area after 4 s", [] {
        Check(Lasting(s_rules.ground.guid) > 1 && OfAreas(true) > 0, "the area holds a model and a looped sound (%u), and %u of its models are in the map", Lasting(s_rules.ground.guid), OfAreas(true));
        SendDestroy(s_rules.ground.guid, false);
    });
    script.After(200, "the area is gone", [] { Check(!HasObject(s_rules.ground.guid), "the area is gone; %u of its effects play their end", OfAreas(false)); });
    script.When("nothing of it is left", [] { return OfAreas(false) == 0; }, 5000);
    script.After(500, "a thrown area", [] {
        if (s_rules.thrownArea) {
            const uint32_t now = ClockNow();
            SendGoAt(s_cases.d.guid, 1, s_rules.thrownArea, {}, {}, s_rules.place, now);
            s_rules.ground = MakeArea(0xF100000000000078ull, s_rules.thrownArea, s_cases.d.guid, s_rules.place, now);
            Update().Create(s_rules.ground).Send();
        }
    });
    script.After(100, "while it flies", [] { Check(!s_rules.thrownArea || Effects(s_rules.ground.guid) == 0, "nothing of the area shows before the spell lands (%u)", Effects(s_rules.ground.guid)); });
    script.After(5000, "it landed", [] {
        Check(!s_rules.thrownArea || Lasting(s_rules.ground.guid) > 0, "the area shows (%u)", Lasting(s_rules.ground.guid));

        if (s_rules.thrownArea) {
            Update().OutOfRange({ s_rules.ground.guid }).Send();
        }
    });
    script.When("nothing of it is left", [] { return OfAreas(false) == 0; }, 5000);
    script.After(500, "the end", [] {
        Clean("the rules");
        Check(NewerVisuals::Waiting() == 0 && Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS) == 0, "nothing waits: %u objects, %u boxes", NewerVisuals::Waiting(), Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS));
        TraceCounts("of the scene");
        Check(InWorld(), "still in the world");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_spellVisualRules("spell-visual-rules", "newer visuals of spells: on whom an impact and an aura show and how often, the animation of a cast, two casters of one spell, areas", SceneSpellVisualRules);
