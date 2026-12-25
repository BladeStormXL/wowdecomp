#include "tools/scripted-world/ScriptedWorld.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include "engine/models/M2Model.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/SpellRec.h"
#include "game/data/tables/ClientTables.h"
#include "game/ecs/Ecs.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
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
    // 1.2 s. "state": the aura of the spell on the target. "channel": a channel of a minute. Each for -hold ms.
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

static SceneEntry s_spellVisualShow("spell-visual-show", "the spells of -spells, each by a caster on a target, held at the moment of -moment (cast, missile, impact, state, channel) for a picture", SceneSpellVisualShow);

// ---- Scene "spell-visual-cases"

namespace {

struct Cases {
    uint32_t precast = 0;       // a spell whose visual holds something on the caster while it casts
    uint32_t precastTarget = 0; // the same, on the target
    uint32_t aura = 0;          // a spell whose visual holds something on who has its aura
    uint32_t missile = 0;       // a spell with speed whose visual has missiles
    uint32_t channel = 0;       // a spell whose visual holds something on the target of a channel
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

    Trace("spells of the cases: held on the caster in a cast %u, on the target in a cast %u, under an aura %u, with a missile %u, on the target of a channel %u", cases.precast, cases.precastTarget, cases.aura, cases.missile, cases.channel);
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

    // ---- A channel that holds something on its target; it ends, then again and the target goes, then the caster.
    script.After(500, "A channels on B", [] {
        SetChannelFields(s_cases.a, s_cases.channel, s_cases.b.guid);
        SendChannelStart(s_cases.a.guid, s_cases.channel, 20000);
    });
    script.After(1000, "the channel shows on B, and ends", [] {
        Check(Lasting(s_cases.b.guid) > 0, "the channel holds something on B (%u)", Lasting(s_cases.b.guid));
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
        Check(Lasting(s_cases.b.guid) > 0, "the channel holds something on B (%u)", Lasting(s_cases.b.guid));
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
