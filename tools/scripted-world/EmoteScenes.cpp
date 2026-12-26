#include "tools/scripted-world/ScriptedWorld.h"

#include <cmath>
#include <cstdlib>
#include "engine/models/M2Model.h"
#include "game/data/db2/Animations.h"
#include "game/data/db2/ClientTables.h"
#include "game/ecs/Ecs.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/network/Types.h"
#include "game/spells/NewerVisuals.h"
#include "game/ui/framework/GameUI.h"
#include "tools/scripted-world/Fields.h"

/**
 * The scene "emotes": what the newer emotes add to the way units play them, on two units, one whose model has the newer
 * animations and one, a creature of the 3.3.5 files, that has not. An emote state with a kit is held, taken off by a fight,
 * by a death, by another emote, by the player who talks to the unit, by leaving the range, and comes back after each; an
 * emote with a kit is played once, one without an animation too; an animation past the last of the 3.3.5 client is played.
 *
 * -model <display>: the look of the first unit. The emotes are the first of the data that fit: a state and a one-shot with
 * a kit that puts a model on the unit, and an emote whose animation the model of the first unit has.
 */

static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };
static ArgumentEntry s_model("model");

namespace {

struct Play {
    Thing has;
    Thing lacks;
    const EmoteRow* state = nullptr;
    const EmoteRow* once = nullptr;
    const EmoteRow* plain = nullptr;
    const EmoteRow* still = nullptr;
};

Play s_play;

Unit UnitOf(const Thing& thing) {
    return Unit::Find(WOWGUID{ thing.guid });
}

RunningNewerVisuals::Emotes Shown(const Thing& thing) {
    Unit unit = UnitOf(thing);
    return unit ? NewerVisuals::EmotesOf(unit) : RunningNewerVisuals::Emotes();
}

uint32_t Lasting(const Thing& thing) {
    Unit unit = UnitOf(thing);
    return unit ? NewerVisuals::EffectsOn(unit.Object(), true) : 0;
}

uint32_t Playing(const Thing& thing) {
    Unit unit = UnitOf(thing);
    return unit ? Units::GetCurrentTorsoAnimId(unit) : ANIM_COUNT;
}

bool Has(const Thing& thing, uint32_t anim) {
    Unit unit = UnitOf(thing);
    return unit && unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0) && unit->m_worldModel->HasSequence(anim);
}

bool Ready(const Thing& thing) {
    Unit unit = UnitOf(thing);
    return unit && unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0);
}

/// The kit puts a model on the unit.
bool PutsModel(uint32_t kitId) {
    for (const SpellVisualKitEffectRow& effect : g_spellVisualKitEffectTable.Rows()) {
        if (effect.kitId == kitId && effect.effectType == SpellVisualKitEffectRow::TYPE_MODEL_ATTACH && g_spellVisualKitModelAttachTable.Find(effect.effect)) {
            return true;
        }
    }

    return false;
}

void Say(const char* when) {
    for (const Thing* thing : { &s_play.has, &s_play.lacks }) {
        const RunningNewerVisuals::Emotes shown = Shown(*thing);
        Trace("%s: %s plays %u, holds kit %u, once kit %u, %u effects that last", when, thing->name.c_str(), Playing(*thing), shown.held, shown.once, Lasting(*thing));
    }
}

void SetState(uint32_t emote) {
    for (Thing* thing : { &s_play.has, &s_play.lacks }) {
        thing->Set(F_UNIT_NPC_EMOTESTATE, emote);
        Update().Values(*thing, { F_UNIT_NPC_EMOTESTATE }).Send();
    }
}

void SetFight(bool fights) {
    for (Thing* thing : { &s_play.has, &s_play.lacks }) {
        const uint32_t flags = thing->Get(F_UNIT_FLAGS);
        thing->Set(F_UNIT_FLAGS, fights ? flags | UNIT_FLAG_IN_COMBAT : flags & ~UNIT_FLAG_IN_COMBAT);
        Update().Values(*thing, { F_UNIT_FLAGS }).Send();
    }
}

/// Shown as dead with its health left.
void SetFeigned(bool dead) {
    for (Thing* thing : { &s_play.has, &s_play.lacks }) {
        thing->Set(F_UNIT_DYNAMIC_FLAGS, dead ? UNIT_DYNFLAG_DEAD : 0);
        Update().Values(*thing, { F_UNIT_DYNAMIC_FLAGS }).Send();
    }
}

void PlayOnce(uint32_t emote) {
    for (const Thing* thing : { &s_play.has, &s_play.lacks }) {
        Out().U32(emote).U64(thing->guid).Send(SMSG_EMOTE);
    }
}

void Holds(const char* when) {
    Say(when);

    for (const Thing* thing : { &s_play.has, &s_play.lacks }) {
        Check(Shown(*thing).held == s_play.state->visualKitId && Lasting(*thing) > 0, "%s: %s shows the kit of its state", when, thing->name.c_str());
    }
}

void Bare(const char* when) {
    Say(when);

    for (const Thing* thing : { &s_play.has, &s_play.lacks }) {
        Check(Shown(*thing).Nothing() && Lasting(*thing) == 0, "%s: %s shows no kit", when, thing->name.c_str());
    }
}

void FindEmotes() {
    for (const EmoteRow& row : g_emoteTable.Rows()) {
        const uint32_t anim = static_cast<uint32_t>(Emotes::AnimationOf(row));
        const bool past = anim > ANIM_FLY_CARRIED_2H && Has(s_play.has, anim);
        const bool kit = row.visualKitId && PutsModel(row.visualKitId);
        const bool ofState = Emotes::ProcedureOf(row) == EMOTESPECPROC_EMOTESTATEHANDLER;

        if (row.visualKitId && !ofState && !anim && !s_play.still) {
            s_play.still = &row;
        }

        if (kit && ofState && !s_play.state) {
            s_play.state = &row;
        } else if (kit && anim && !ofState && !s_play.once) {
            s_play.once = &row;
        } else if (past && !row.visualKitId && !ofState && !s_play.plain) {
            s_play.plain = &row;
        }
    }

    Check(s_play.state && s_play.once && s_play.plain && s_play.still, "the data has the emotes of the scene");

    if (s_play.state && s_play.once && s_play.plain && s_play.still) {
        Trace("without an animation: %u (kit %u)", s_play.still->id, s_play.still->visualKitId);
        Check(Emotes::Has(*s_play.state, EMOTE_FLAG_SUPPRESS_STATE_ON_INTERACTION), "the state is dropped by who is talked to");
        Trace("state %u (animation %d, kit %u), once %u (animation %d, kit %u), plain %u (animation %d)", s_play.state->id, s_play.state->animId, s_play.state->visualKitId, s_play.once->id, s_play.once->animId, s_play.once->visualKitId, s_play.plain->id,
            s_play.plain->animId);
        Trace("%s: has %d %d %d, %s: has %d %d %d", s_play.has.name.c_str(), Has(s_play.has, s_play.state->animId), Has(s_play.has, s_play.once->animId), Has(s_play.has, s_play.plain->animId), s_play.lacks.name.c_str(), Has(s_play.lacks, s_play.state->animId),
            Has(s_play.lacks, s_play.once->animId), Has(s_play.lacks, s_play.plain->animId));
        M2SequenceInfo info;
        info.Clear();
        UnitOf(s_play.has)->m_worldModel->GetSequenceInfo(static_cast<uint32_t>(s_play.once->animId), 0, info);
        Trace("the emote played once lasts %u ms on the first", info.m_duration);
        Check(!Has(s_play.lacks, s_play.plain->animId), "the second unit lacks the newer animation");
    }
}

} // namespace

static void SceneEmotes(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);
    script.After(500, "two units stand in front of the character", [] {
        s_play = Play();
        const float ahead[2] = { std::cos(PLACE[3]), std::sin(PLACE[3]) };
        s_play.has = MakePlayer(6300, "Newer", PLACE[0] + ahead[0] * 8.0f + ahead[1] * 3.0f, PLACE[1] + ahead[1] * 8.0f - ahead[0] * 3.0f, PLACE[2], PLACE[3] + 3.1416f);
        s_play.lacks = MakeUnit(6301, 6301, "Older", PLACE[0] + ahead[0] * 8.0f - ahead[1] * 3.0f, PLACE[1] + ahead[1] * 8.0f + ahead[0] * 3.0f, PLACE[2], PLACE[3] + 3.1416f);
        const uint32_t display = static_cast<uint32_t>(atoi(Option("model", "0")));

        if (display) {
            s_play.has.Set(F_UNIT_DISPLAYID, display).Set(F_UNIT_NATIVEDISPLAYID, display);
        }

        Update().Create(s_play.has).Create(s_play.lacks).Send();
    });
    script.When("their models are there", [] { return Ready(s_play.has) && Ready(s_play.lacks); }, 30000, FindEmotes);

    // ---- A state with a kit.
    script.After(1000, "both hold the state", [] { SetState(s_play.state->id); });
    script.After(1500, "they hold it", [] {
        Holds("in the state");
        uint32_t ofKit = 0;
        const bool named = NewerVisuals::KitAnim(s_play.state->visualKitId, &ofKit) && Has(s_play.has, ofKit);
        const uint32_t expected = named ? ofKit : static_cast<uint32_t>(s_play.state->animId);
        Check(!Has(s_play.has, expected) || Playing(s_play.has) == expected, "the first plays animation %u of its state", expected);
        SetFight(true);
    });
    script.After(1500, "they fight", [] {
        Bare("in a fight");
        SetFight(false);
    });
    script.After(1500, "the fight is over", [] {
        Holds("after the fight");
        CGGameUI::m_interactTarget = WOWGUID{ s_play.has.guid };
    });
    script.After(1000, "the player talks to the first", [] {
        Say("talked to");
        Check(Shown(s_play.has).Nothing() && Lasting(s_play.has) == 0, "the one talked to shows no kit");
        Check(Shown(s_play.lacks).held == s_play.state->visualKitId && Lasting(s_play.lacks) > 0, "the other keeps its own");
        CGGameUI::m_interactTarget = WOWGUID();
    });
    script.After(1500, "the talk is over", [] {
        Holds("after the talk");
        SetFeigned(true);
    });
    script.After(1500, "they are shown as dead, with their health", [] {
        Bare("as dead");
        SetFeigned(false);
    });
    script.After(2500, "they are up", [] {
        Holds("up again");
        SetFeigned(true);
        SetFeigned(false);
    });
    script.After(2500, "they were dead for less than a frame", [] {
        Holds("after a death of no frame");
        SetState(0);
    });
    script.After(1500, "the state is over", [] { Bare("without a state"); });

    // ---- An emote with a kit, once.
    script.After(500, "both play the emote", [] { PlayOnce(s_play.once->id); });
    script.After(300, "while it plays", [] {
        Say("once");
        Check(Shown(s_play.has).once == s_play.once->visualKitId && Lasting(s_play.has) > 0, "the first shows the kit of the emote");
        Check(Shown(s_play.lacks).once == s_play.once->visualKitId && Lasting(s_play.lacks) > 0, "the second shows it too");
    });
    script.When("it is over", [] { return Shown(s_play.has).Nothing() && Shown(s_play.lacks).Nothing(); }, 30000);
    script.After(1500, "a moment later", [] { Bare("after the emote"); });

    // ---- An emote with a kit and no animation of its own.
    script.After(500, "both play the emote that has no animation", [] { PlayOnce(s_play.still->id); });
    script.After(200, "while it lasts", [] {
        Say("without an animation");
        Check(Shown(s_play.has).once == s_play.still->visualKitId, "the first shows its kit");
        Check(Shown(s_play.lacks).once == s_play.still->visualKitId, "the second shows it too");
    });
    script.When("it is over", [] { return Shown(s_play.has).Nothing() && Shown(s_play.lacks).Nothing(); }, 30000);

    // ---- An animation the 3.3.5 client does not know.
    script.After(500, "both play an emote past the last animation of the 3.3.5 client", [] { PlayOnce(s_play.plain->id); });
    script.After(200, "while it plays", [] {
        Say("a newer animation");
        Check(Playing(s_play.has) == static_cast<uint32_t>(s_play.plain->animId), "the first plays it");
        Check(Ready(s_play.lacks), "the second plays what it falls back on");
    });

    // ---- Death and leaving.
    script.After(6000, "both hold the state again", [] { SetState(s_play.state->id); });
    script.After(1500, "the first dies, the second leaves", [] {
        Holds("again in the state");
        s_play.has.Set(F_UNIT_HEALTH, 0).Set(F_UNIT_DYNAMIC_FLAGS, UNIT_DYNFLAG_DEAD);
        Update().Values(s_play.has, { F_UNIT_HEALTH, F_UNIT_DYNAMIC_FLAGS }).Send();
        Update().OutOfRange({ s_play.lacks.guid }).Send();
    });
    script.After(1500, "one is dead, the other is gone", [] {
        Check(!HasObject(s_play.lacks.guid), "the second is out of range");
        Bare("dead and gone");
        Update().Create(s_play.lacks).Send();
    });
    script.When("the second is back", [] { return Ready(s_play.lacks); }, 20000);
    script.After(1500, "it holds its state again", [] {
        Say("back");
        Check(Shown(s_play.lacks).held == s_play.state->visualKitId && Lasting(s_play.lacks) > 0, "the second shows the kit of its state");
        Check(Shown(s_play.has).Nothing(), "the dead one shows none");
        Update().OutOfRange({ s_play.has.guid, s_play.lacks.guid }).Send();
    });
    script.After(500, "both are gone", [] {
        Check(NewerVisuals::Waiting() == 0 && Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS) == 0, "nothing waits: %u objects, %u boxes", NewerVisuals::Waiting(), Ecs::BoxCount(Ecs::BOX_NEWER_VISUALS));
        Check(InWorld(), "still in the world");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_emotes("emotes", "newer emotes: a state and a one-shot with a kit, an animation past the last of the 3.3.5 client, fight, death, leaving", SceneEmotes);
