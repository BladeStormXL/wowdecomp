#include "tools/scripted-world/ScriptedWorld.h"

#include "engine/ui/script/FrameScript.h"
#include "third-party/lua-5.1/src/lua.h"
#include "game/data/db/DBClient.h"
#include "game/ecs/Ecs.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Types.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit_C.h"
#include "game/network/Types.h"
#include "game/spells/PendingSpellCastData.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Types.h"
#include "game/ui/framework/GameUI.h"
#include "tools/scripted-world/Fields.h"
#include <chrono>
#include <map>
#include <windows.h>
#include <psapi.h>

// Scene "auras": the auras and the casts of units, as an addon sees them. The server sends auras (applied, refreshed,
// stacked, removed, a full update, 40 on one unit, on the character, its target, its pet, a unit that goes out of range
// and returns) and casts (started, delayed, interrupted, channelled, finished, the caster gone in the middle). The addon
// ScriptedWorldAuras writes what UnitAura, UnitBuff, UnitDebuff, UnitCastingInfo and UnitChannelInfo answer inside each
// UNIT_AURA and UNIT_SPELLCAST event and each line of the combat log; the scene puts its lines in the trace.
//
// The steps after the entry into the world are all a multiple of 50 ms apart: three frames of the clock are 50 ms, so
// the times the addon writes, counted from the moment it writes them, are the same in every run.

static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };
static const float OTHER_PLACE[4] = { 1629.36f, -4373.39f, 31.26f, 3.5f };

enum : uint16_t {
    F_UNIT_SUMMON = F_UNIT + CGUnitData::UNIT_FIELD_SUMMON,
    F_UNIT_SUMMONEDBY = F_UNIT + CGUnitData::UNIT_FIELD_SUMMONEDBY,
    F_UNIT_CREATEDBY = F_UNIT + CGUnitData::UNIT_FIELD_CREATEDBY,
};

// Spells of the stock data. Auras: three buffs, a debuff that stacks. Casts: two with a cast time, two channelled.
enum : uint32_t {
    SPELL_INTELLECT = 1459,
    SPELL_MARK = 1126,
    SPELL_FORTITUDE = 21562,
    SPELL_PAIN = 589,
    SPELL_FIREBALL = 133,
    SPELL_HEAL = 2061,
    SPELL_MIND_FLAY = 15407,
    SPELL_DRAIN_LIFE = 689,
};

static const uint8_t BUFF = AURA_FLAG_EFFECT_0 | AURA_FLAG_CANCELABLE | AURA_FLAG_HAS_DURATION;
static const uint8_t DEBUFF = AURA_FLAG_EFFECT_0 | AURA_FLAG_HARMFUL | AURA_FLAG_HAS_DURATION;

static Thing s_dummy, s_crowded, s_pet, s_far, s_mage, s_doomed, s_friend, s_stranger;
static std::vector<uint32_t> s_plain;

// The lines the addon wrote since the last time, into the trace.
static void Drain() {
    lua_State* L = FrameScript_GetContext();

    if (!L) {
        return;
    }

    lua_getglobal(L, "ScriptedWorldAuras_Lines");

    if (lua_istable(L, -1)) {
        int32_t count = static_cast<int32_t>(lua_objlen(L, -1));

        for (int32_t i = 1; i <= count; i++) {
            lua_rawgeti(L, -1, i);
            const char* text = lua_tostring(L, -1);
            Trace("  addon: %s", text ? text : "(not a text)");
            lua_pop(L, 1);
        }

        for (int32_t i = count; i >= 1; i--) {
            lua_pushnil(L);
            lua_rawseti(L, -2, i);
        }
    }

    lua_pop(L, 1);
}

static uint32_t Counter(const char* name) {
    std::string value;
    return LuaGlobal(name, value) ? static_cast<uint32_t>(strtoul(value.c_str(), nullptr, 10)) : 0;
}

// What the server does, then 100 ms later what the addon wrote about it.
static void Step(Script& script, uint32_t ms, const char* text, std::function<void()> action) {
    script.After(ms, text, std::move(action));
    script.After(100, "what the addon wrote", Drain);
}

// The addon is asked what the functions answer for these units, outside any event.
static void Ask(Script& script, uint32_t ms, const char* units) {
    std::string text = std::string("the addon is asked about: ") + units;
    std::string source = std::string("ScriptedWorldAuras_Ask = '") + units + "'";
    Step(script, ms, text.c_str(), [source] { RunLua(source.c_str()); });
}

// Buffs that change nothing a player sees but a number: one aura that raises a stat, a resistance or the attack power,
// with a duration and an icon, and no visual. The first of the spell records, in their order.
static void FindPlainBuffs(uint32_t count) {
    s_plain.clear();

    for (int32_t id = 1; id < 80000 && s_plain.size() < count; id++) {
        SpellRec spell;

        if (!g_spellDB.GetRecord(id, &spell)) {
            continue;
        }

        int32_t aura = spell.m_effectAura[0];
        bool plain = aura == SPELL_AURA_MOD_STAT || aura == SPELL_AURA_MOD_RESISTANCE || aura == SPELL_AURA_MOD_ATTACK_POWER;

        if (spell.m_effect[0] == SPELL_EFFECT_APPLY_AURA && plain && !spell.m_effect[1] && !spell.m_effect[2] && !(spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_PASSIVE)
            && spell.m_durationIndex && spell.m_spellIconID > 1 && !spell.m_spellVisualID[0] && !spell.m_spellVisualID[1]) {
            s_plain.push_back(static_cast<uint32_t>(id));
        }
    }
}

// ---- The messages of a cast. Each layout is the one its handler in the client reads.

// Packet_Group_30 and PendingSpellCast::OnSpellStartPacket: the item the spell comes from (the caster when none), the
// caster, the count of the cast, the spell, the flags, the cast time, then the target.
static void SendSpellStart(uint64_t caster, uint8_t castCount, uint32_t spell, uint32_t castTimeMs, uint64_t target) {
    Out out;
    out.Packed(caster).Packed(caster).U8(castCount).U32(spell).U32(PendingSpellCastData::CAST_NONE).U32(castTimeMs);
    out.U32(static_cast<uint32_t>(SPELL_TARGET_TYPE::TARGET_FLAG_UNIT)).Packed(target);
    out.Send(SMSG_SPELL_START);
}

// PendingSpellCast::OnSpellGo: the same start, the time of the server, who was hit, who was missed, the target.
static void SendSpellGo(uint64_t caster, uint8_t castCount, uint32_t spell, uint64_t target) {
    Out out;
    out.Packed(caster).Packed(caster).U8(castCount).U32(spell).U32(PendingSpellCastData::CAST_NONE).U32(ClockNow());
    out.U8(1).U64(target).U8(0);
    out.U32(static_cast<uint32_t>(SPELL_TARGET_TYPE::TARGET_FLAG_UNIT)).Packed(target);
    out.Send(SMSG_SPELL_GO);
}

// Packet_SMSG_SPELL_FAILURE and Packet_SMSG_SPELL_FAILED_OTHER: the caster, the count of the cast, the spell, why.
static void SendSpellFailure(uint64_t caster, uint8_t castCount, uint32_t spell, uint8_t reason) {
    Out out;
    out.Packed(caster).U8(castCount).U32(spell).U8(reason);
    out.Send(SMSG_SPELL_FAILURE);
    out.Send(SMSG_SPELL_FAILED_OTHER);
}

// Packet_SMSG_SPELL_DELAYED: the caster, by how much.
static void SendSpellDelayed(uint64_t caster, uint32_t delayMs) {
    Out out;
    out.Packed(caster).U32(delayMs);
    out.Send(SMSG_SPELL_DELAYED);
}

// Packet_MSG_CHANNEL_START: the caster, the spell, how long it lasts.
static void SendChannelStart(uint64_t caster, uint32_t spell, uint32_t durationMs) {
    Out out;
    out.Packed(caster).U32(spell).U32(durationMs);
    out.Send(MSG_CHANNEL_START);
}

// Packet_MSG_CHANNEL_UPDATE: the caster, what is left; nothing left ends it.
static void SendChannelUpdate(uint64_t caster, uint32_t remainingMs) {
    Out out;
    out.Packed(caster).U32(remainingMs);
    out.Send(MSG_CHANNEL_UPDATE);
}

// Packet_SMSG_UNIT_SPELLCAST_START: a cast already running, for who comes in range of it: the caster, the target, the
// spell, what is left, how long it lasts in all.
static void SendResumeCast(uint64_t caster, uint64_t target, uint32_t spell, uint32_t remainingMs, uint32_t durationMs) {
    Out out;
    out.Packed(caster).Packed(target).U32(spell).U32(remainingMs).U32(durationMs);
    out.Send(SMSG_RESUME_CAST_BAR);
}

// The fields a server sets on who channels: the spell and who it is channelled on.
static void SetChannelFields(Thing& unit, uint32_t spell, uint64_t target) {
    unit.SetGuid(F_UNIT_CHANNEL_OBJECT, target).Set(F_UNIT_CHANNEL_SPELL, spell);
    Update().Values(unit, { F_UNIT_CHANNEL_OBJECT, static_cast<uint16_t>(F_UNIT_CHANNEL_OBJECT + 1), F_UNIT_CHANNEL_SPELL }).Send();
}

static void Target(const Thing& unit) {
    CGGameUI::Target(WOWGUID{ unit.guid });
}

static void Focus(const Thing& unit) {
    CGGameUI::SetFocusTarget(WOWGUID{ unit.guid });
}

static bool Present(std::initializer_list<const Thing*> things) {
    for (const Thing* thing : things) {
        if (!HasObject(thing->guid)) {
            return false;
        }
    }

    return true;
}

// The people of the scene around a point, and the pet of the character.
static void MakePeople(const float* place) {
    s_dummy = MakeUnit(900011, 6000, "Aura Dummy", place[0] + 4.0f, place[1], place[2], 0.0f);
    s_crowded = MakeUnit(900012, 6001, "Crowded Dummy", place[0] + 4.0f, place[1] + 3.0f, place[2], 0.0f);
    s_pet = MakeUnit(900013, 6002, "Loyal Hound", place[0] - 2.0f, place[1] - 2.0f, place[2], 0.0f);
    s_far = MakeUnit(900014, 6003, "Far Walker", place[0] + 6.0f, place[1] - 4.0f, place[2], 0.0f);
    s_mage = MakeUnit(900015, 6004, "Patient Mage", place[0] - 5.0f, place[1] + 3.0f, place[2], 0.0f);
    s_doomed = MakeUnit(900016, 6005, "Doomed Mage", place[0] - 6.0f, place[1] - 3.0f, place[2], 0.0f);
    s_friend = MakePlayer(6100, "Auramaker", place[0] + 2.0f, place[1] + 5.0f, place[2], 0.0f);
    s_pet.SetGuid(F_UNIT_SUMMONEDBY, g_server.player.guid).SetGuid(F_UNIT_CREATEDBY, g_server.player.guid);
}

static void SendPeople() {
    Update update;
    update.Create(s_dummy).Create(s_crowded).Create(s_pet).Create(s_far).Create(s_mage).Create(s_doomed).Create(s_friend);
    g_server.player.SetGuid(F_UNIT_SUMMON, s_pet.guid);
    update.Values(g_server.player, { F_UNIT_SUMMON, static_cast<uint16_t>(F_UNIT_SUMMON + 1) });
    update.Send();
}

static void SceneAuras(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);

    script.After(1000, "people arrive: five units, the pet of the character, another player", [] {
        MakePeople(PLACE);
        SendPeople();
    });
    script.When("they are there", [] { return Present({ &s_dummy, &s_crowded, &s_pet, &s_far, &s_mage, &s_doomed, &s_friend }); }, 10000, [] {
        std::string loaded;
        Check(LuaGlobal("ScriptedWorldAuras_Loaded", loaded) && loaded == "loaded", "the addon ScriptedWorldAuras is loaded (run.sh --addon <tools/scripted-world/addon/ScriptedWorldAuras>)");
        FindPlainBuffs(40);
        Check(s_plain.size() == 40, "%u plain buffs were found in the spell records, of 40", static_cast<uint32_t>(s_plain.size()));
    });

    // From here on every step is a multiple of 50 ms after the one before.
    Step(script, 1000, "the character takes the dummy as its target and the walker as its focus", [] {
        Target(s_dummy);
        Focus(s_far);
    });

    // ---- Auras on the target.
    Step(script, 500, "the target gets three buffs and a debuff: by the other player, by the character, by itself, by the mage", [] {
        SendAuras(s_dummy.guid, {
            { 0, SPELL_INTELLECT, BUFF, 80, 1, s_friend.guid, 600000 },
            { 1, SPELL_MARK, BUFF, 80, 1, g_server.player.guid, 300000 },
            { 2, SPELL_FORTITUDE, static_cast<uint8_t>(BUFF | AURA_FLAG_SELF_CAST), 80, 1, 0, 120000 },
            { 3, SPELL_PAIN, DEBUFF, 80, 1, s_mage.guid, 18000 },
        }, false);
    });
    Step(script, 500, "the first buff is refreshed", [] {
        SendAuras(s_dummy.guid, { { 0, SPELL_INTELLECT, BUFF, 80, 1, s_friend.guid, 600000 } }, false);
    });
    Step(script, 500, "the debuff goes to three doses", [] {
        SendAuras(s_dummy.guid, { { 3, SPELL_PAIN, DEBUFF, 80, 3, s_mage.guid, 18000 } }, false);
    });
    Step(script, 250, "the debuff goes to five doses and the character puts its own debuff next to it", [] {
        SendAuras(s_dummy.guid, { { 3, SPELL_PAIN, DEBUFF, 80, 5, s_mage.guid, 18000 }, { 4, SPELL_PAIN, DEBUFF, 80, 1, g_server.player.guid, 18000 } }, false);
    });
    Ask(script, 1000, "target");
    Step(script, 250, "the second buff is removed", [] {
        SendAuras(s_dummy.guid, { { 1, 0, 0, 0, 0, 0, 0 } }, false);
    });
    Step(script, 250, "the server empties the same slot again, and a slot that never held anything", [] {
        SendAuras(s_dummy.guid, { { 1, 0, 0, 0, 0, 0, 0 }, { 9, 0, 0, 0, 0, 0, 0 } }, false);
    });
    Step(script, 250, "another spell takes the slot of the first buff, and the third buff loses its effects", [] {
        SendAuras(s_dummy.guid, { { 0, SPELL_MARK, BUFF, 70, 1, s_friend.guid, 60000 }, { 2, SPELL_FORTITUDE, static_cast<uint8_t>(AURA_FLAG_CANCELABLE | AURA_FLAG_SELF_CAST), 80, 1, 0, 0 } }, false);
    });
    Step(script, 500, "a full update leaves the target two auras, in other slots", [] {
        SendAuras(s_dummy.guid, { { 0, SPELL_FORTITUDE, BUFF, 80, 1, g_server.player.guid, 90000 }, { 5, SPELL_PAIN, DEBUFF, 80, 2, s_friend.guid, 12000 } }, true);
    });
    Step(script, 500, "a full update leaves the target nothing", [] {
        SendAuras(s_dummy.guid, {}, true);
    });
    Step(script, 250, "an aura without a duration and one cast by somebody the client does not know", [] {
        s_stranger = MakePlayer(6199, "Stranger", 0.0f, 0.0f, 0.0f, 0.0f);
        SendAuras(s_dummy.guid, { { 7, SPELL_INTELLECT, AURA_FLAG_EFFECT_0, 80, 0, s_stranger.guid, 0 }, { 8, SPELL_MARK, BUFF, 80, 1, s_stranger.guid, 45000 } }, false);
    });

    // ---- Auras on the character.
    Step(script, 500, "the character gets a buff of the other player, one of its own, and a debuff of the dummy", [] {
        SendAuras(g_server.player.guid, {
            { 0, SPELL_INTELLECT, BUFF, 80, 1, s_friend.guid, 600000 },
            { 1, SPELL_FORTITUDE, static_cast<uint8_t>(BUFF | AURA_FLAG_SELF_CAST), 80, 1, 0, 300000 },
            { 2, SPELL_PAIN, DEBUFF, 80, 1, s_dummy.guid, 18000 },
        }, false);
    });
    Step(script, 500, "its debuff takes a second dose, its own buff is refreshed, a buff of its pet comes", [] {
        SendAuras(g_server.player.guid, {
            { 2, SPELL_PAIN, DEBUFF, 80, 2, s_dummy.guid, 18000 },
            { 1, SPELL_FORTITUDE, static_cast<uint8_t>(BUFF | AURA_FLAG_SELF_CAST), 80, 1, 0, 300000 },
            { 3, SPELL_MARK, BUFF, 80, 1, s_pet.guid, 30000 },
        }, false);
    });
    Ask(script, 1000, "player");
    Step(script, 250, "the buff of the other player is removed from the character", [] {
        SendAuras(g_server.player.guid, { { 0, 0, 0, 0, 0, 0, 0 } }, false);
    });
    Step(script, 500, "a full update of the character: two buffs", [] {
        SendAuras(g_server.player.guid, { { 0, SPELL_MARK, BUFF, 80, 1, s_friend.guid, 200000 }, { 1, SPELL_FORTITUDE, static_cast<uint8_t>(BUFF | AURA_FLAG_SELF_CAST), 80, 1, 0, 100000 } }, true);
    });

    // ---- Auras on the pet.
    Step(script, 500, "the pet gets a buff of the character and a debuff", [] {
        SendAuras(s_pet.guid, { { 0, SPELL_MARK, BUFF, 80, 1, g_server.player.guid, 300000 }, { 1, SPELL_PAIN, DEBUFF, 80, 1, s_mage.guid, 18000 } }, false);
    });
    Step(script, 500, "the debuff of the pet ends, a full update gives it one buff", [] {
        SendAuras(s_pet.guid, { { 1, 0, 0, 0, 0, 0, 0 } }, false);
        SendAuras(s_pet.guid, { { 3, SPELL_INTELLECT, BUFF, 80, 1, s_friend.guid, 500000 } }, true);
    });

    // ---- A unit with auras goes out of range and returns.
    Step(script, 500, "the focus gets three auras", [] {
        SendAuras(s_far.guid, {
            { 0, SPELL_INTELLECT, BUFF, 80, 1, s_friend.guid, 600000 },
            { 1, SPELL_MARK, BUFF, 80, 1, g_server.player.guid, 300000 },
            { 2, SPELL_PAIN, DEBUFF, 80, 4, g_server.player.guid, 18000 },
        }, false);
    });
    Step(script, 500, "the focus goes out of range", [] {
        Update().OutOfRange({ s_far.guid }).Send();
    });
    Ask(script, 250, "focus");
    Step(script, 1000, "the focus returns, and the server says nothing of its auras", [] {
        Check(InLazyList(s_far.guid), "the focus waited out of range");
        // A server sends the auras again with the creation: kept back here, to see what the client kept by itself.
        g_server.auras.erase(s_far.guid);
        Update().Create(s_far).Send();
    });
    // Going out of range took the focus away.
    Step(script, 250, "the character takes the walker as its focus again", [] {
        Focus(s_far);
    });
    Ask(script, 250, "focus");
    Step(script, 250, "then one of its auras changes", [] {
        SendAuras(s_far.guid, { { 1, SPELL_MARK, BUFF, 80, 1, g_server.player.guid, 150000 } }, false);
    });
    Step(script, 250, "then a full update of the focus", [] {
        SendAuras(s_far.guid, { { 4, SPELL_FORTITUDE, BUFF, 80, 1, s_friend.guid, 100000 } }, true);
    });
    Step(script, 250, "the focus goes out of range and returns in one message, with its auras sent again", [] {
        Update().OutOfRange({ s_far.guid }).Create(s_far, true).Send();
    });
    // Going out of range took the focus away.
    Step(script, 250, "the character takes the walker as its focus again", [] {
        Focus(s_far);
    });
    Ask(script, 250, "focus");

    // ---- 40 auras on one unit.
    Step(script, 250, "the character takes the crowded dummy as its target", [] {
        Target(s_crowded);
    });
    Step(script, 500, "the target gets 40 auras in one message: 30 buffs, 10 of them by the character, and 10 debuffs", [] {
        std::vector<AuraSlot> auras;

        for (uint8_t slot = 0; slot < 40 && slot < s_plain.size(); slot++) {
            uint64_t caster = slot % 3 == 0 ? g_server.player.guid : slot % 3 == 1 ? s_friend.guid : s_mage.guid;
            auras.push_back({ slot, s_plain[slot], slot >= 30 ? DEBUFF : BUFF, static_cast<uint8_t>(60 + slot % 20), static_cast<uint8_t>(slot % 4), caster, 60000 + 1000u * slot });
        }

        SendAuras(s_crowded.guid, auras, false);
    });
    Step(script, 500, "the addon was given all of them", [] {
        Check(Counter("ScriptedWorldAuras_LastCount") == 40, "the addon was given %u auras of the target, of 40", Counter("ScriptedWorldAuras_LastCount"));
    });
    Step(script, 250, "every second aura ends", [] {
        std::vector<AuraSlot> auras;

        for (uint8_t slot = 1; slot < 40; slot += 2) {
            auras.push_back({ slot, 0, 0, 0, 0, 0, 0 });
        }

        SendAuras(s_crowded.guid, auras, false);
    });
    Step(script, 250, "an aura comes in slot 200 and one in slot 255", [] {
        SendAuras(s_crowded.guid, { { 200, SPELL_INTELLECT, BUFF, 80, 1, g_server.player.guid, 30000 }, { 255, SPELL_PAIN, DEBUFF, 80, 1, s_friend.guid, 9000 } }, false);
    });
    Step(script, 500, "a full update gives it 40 again, in the slots 10 to 49, the other way round", [] {
        std::vector<AuraSlot> auras;

        for (uint8_t i = 0; i < 40 && i < s_plain.size(); i++) {
            uint64_t caster = i % 2 ? g_server.player.guid : s_friend.guid;
            auras.push_back({ static_cast<uint8_t>(10 + i), s_plain[39 - i], i < 12 ? DEBUFF : BUFF, 80, 1, caster, 20000 + 500u * i });
        }

        SendAuras(s_crowded.guid, auras, true);
    });
    Ask(script, 500, "target player pet focus");

    // ---- Casts.
    Step(script, 250, "the character takes the mage as its target", [] {
        Target(s_mage);
    });
    Step(script, 500, "the mage starts a cast of 3 s on the dummy", [] {
        SendSpellStart(s_mage.guid, 0, SPELL_FIREBALL, 3000, s_dummy.guid);
    });
    Ask(script, 900, "target");
    Step(script, 250, "the cast is delayed by 500 ms", [] {
        SendSpellDelayed(s_mage.guid, 500);
    });
    Ask(script, 400, "target");
    Step(script, 1500, "the cast ends: the spell goes", [] {
        SendSpellGo(s_mage.guid, 0, SPELL_FIREBALL, s_dummy.guid);
    });
    Step(script, 500, "the mage starts another cast, on the character", [] {
        SendSpellStart(s_mage.guid, 0, SPELL_HEAL, 2500, g_server.player.guid);
    });
    Step(script, 900, "the cast is interrupted", [] {
        SendSpellFailure(s_mage.guid, 0, SPELL_HEAL, static_cast<uint8_t>(SpellCastResult::SPELL_FAILED_INTERRUPTED));
    });
    Ask(script, 250, "target");
    Step(script, 250, "the mage channels a spell of 5 s on the dummy", [] {
        SetChannelFields(s_mage, SPELL_MIND_FLAY, s_dummy.guid);
        SendChannelStart(s_mage.guid, SPELL_MIND_FLAY, 5000);
    });
    Ask(script, 900, "target");
    Step(script, 250, "the channel is cut to 2 s", [] {
        SendChannelUpdate(s_mage.guid, 2000);
    });
    Ask(script, 400, "target");
    Step(script, 500, "the channel ends", [] {
        SendChannelUpdate(s_mage.guid, 0);
        SetChannelFields(s_mage, 0, 0);
    });
    Step(script, 500, "the server tells a cast of the mage that has run for 1 s of 4", [] {
        SendResumeCast(s_mage.guid, s_dummy.guid, SPELL_FIREBALL, 3000, 4000);
    });
    Ask(script, 900, "target");
    Step(script, 250, "the mage gets a debuff while it casts", [] {
        SendAuras(s_mage.guid, { { 0, SPELL_PAIN, DEBUFF, 80, 1, g_server.player.guid, 18000 } }, false);
    });
    Step(script, 2500, "the time of that cast is over and the server said nothing", [] {
        RunLua("ScriptedWorldAuras_Ask = 'target'");
    });
    Step(script, 250, "a channel of the mage that has run for 2 s of 6 is told the same way, then a cast starts over it", [] {
        SendResumeCast(s_mage.guid, s_dummy.guid, SPELL_DRAIN_LIFE, 4000, 6000);
        SendSpellStart(s_mage.guid, 0, SPELL_FIREBALL, 2000, s_dummy.guid);
    });
    Ask(script, 400, "target");
    Step(script, 250, "that cast fails", [] {
        SendSpellFailure(s_mage.guid, 0, SPELL_FIREBALL, static_cast<uint8_t>(SpellCastResult::SPELL_FAILED_INTERRUPTED));
    });

    // ---- The pet and the character cast.
    Step(script, 500, "the pet starts a cast of 2 s on the mage", [] {
        SendSpellStart(s_pet.guid, 0, SPELL_FIREBALL, 2000, s_mage.guid);
    });
    Ask(script, 900, "pet");
    Step(script, 1500, "the spell of the pet goes", [] {
        SendSpellGo(s_pet.guid, 0, SPELL_FIREBALL, s_mage.guid);
    });
    Step(script, 500, "the character starts a cast of 2 s on the mage", [] {
        SendSpellStart(g_server.player.guid, 0, SPELL_FIREBALL, 2000, s_mage.guid);
    });
    Ask(script, 900, "player");
    Step(script, 250, "it is delayed by 300 ms", [] {
        SendSpellDelayed(g_server.player.guid, 300);
    });
    Step(script, 1500, "the spell of the character goes", [] {
        SendSpellGo(g_server.player.guid, 0, SPELL_FIREBALL, s_mage.guid);
    });
    Step(script, 500, "the character channels a spell of 3 s on the mage, cut to 1 s, then ended", [] {
        SetChannelFields(g_server.player, SPELL_MIND_FLAY, s_mage.guid);
        SendChannelStart(g_server.player.guid, SPELL_MIND_FLAY, 3000);
        SendChannelUpdate(g_server.player.guid, 1000);
    });
    Ask(script, 400, "player");
    Step(script, 250, "the channel of the character ends", [] {
        SendChannelUpdate(g_server.player.guid, 0);
        SetChannelFields(g_server.player, 0, 0);
    });

    // ---- The caster goes in the middle.
    Step(script, 500, "the character takes the doomed mage as its target; it starts a cast of 4 s", [] {
        Target(s_doomed);
        SendSpellStart(s_doomed.guid, 0, SPELL_FIREBALL, 4000, s_dummy.guid);
    });
    Step(script, 900, "the doomed mage is destroyed in the middle of its cast", [] {
        SendDestroy(s_doomed.guid, false);
    });
    Ask(script, 250, "target");
    Step(script, 250, "the focus starts a cast of 6 s, and goes out of range 400 ms later", [] {
        SendSpellStart(s_far.guid, 0, SPELL_HEAL, 6000, s_far.guid);
    });
    Step(script, 300, "the focus goes out of range in the middle of its cast", [] {
        Update().OutOfRange({ s_far.guid }).Send();
    });
    Step(script, 900, "the focus returns", [] {
        Update().Create(s_far).Send();
    });
    // Going out of range took the focus away.
    Step(script, 250, "the character takes the walker as its focus again", [] {
        Focus(s_far);
    });
    Ask(script, 250, "focus");
    Step(script, 250, "the pet channels a spell of 8 s, and goes out of range 400 ms later", [] {
        SetChannelFields(s_pet, SPELL_DRAIN_LIFE, s_mage.guid);
        SendChannelStart(s_pet.guid, SPELL_DRAIN_LIFE, 8000);
    });
    Step(script, 300, "the pet goes out of range in the middle of its channel", [] {
        Update().OutOfRange({ s_pet.guid }).Send();
    });
    Step(script, 900, "the pet returns, still channelling for the server; the character takes the mage as its target", [] {
        Target(s_mage);
        Update().Create(s_pet).Send();
    });
    Ask(script, 250, "pet focus");
    Step(script, 250, "the mage starts a cast and dies in the same poll; the pet stops its channel", [] {
        SendSpellStart(s_mage.guid, 0, SPELL_FIREBALL, 3000, s_dummy.guid);
        SendDestroy(s_mage.guid, true);
        SendChannelUpdate(s_pet.guid, 0);
        SetChannelFields(s_pet, 0, 0);
    });
    Ask(script, 250, "target pet focus player");

    // ---- A change of map and a logout with auras on everybody and casts running.
    Step(script, 250, "the dummy casts, the pet channels, the character casts: the server moves the character to another map", [] {
        Target(s_dummy);
        SendSpellStart(s_dummy.guid, 0, SPELL_HEAL, 5000, s_dummy.guid);
        SendChannelStart(s_pet.guid, SPELL_DRAIN_LIFE, 8000);
        SendSpellStart(g_server.player.guid, 0, SPELL_FIREBALL, 5000, s_dummy.guid);
        ServerChangeMap(1, OTHER_PLACE[0], OTHER_PLACE[1], OTHER_PLACE[2], OTHER_PLACE[3]);
    });
    script.When("the character is on the other map", [] { return InWorld() && MapOfManager() == 1 && HasObject(g_server.player.guid); }, 120000, [] {
        Drain();
        Check(Entities() == ObjectsInManager() + ObjectsOutOfRange(), "%u entities for %u objects in range and %u out of range", Entities(), ObjectsInManager(), ObjectsOutOfRange());
        Check(!HasObject(s_dummy.guid) && !HasObject(s_pet.guid), "nobody of the first map is in range");
    });
    Ask(script, 500, "player target pet focus");
    Step(script, 500, "people arrive on the other map; the character has auras again", [] {
        MakePeople(OTHER_PLACE);
        SendPeople();
        SendAuras(g_server.player.guid, { { 0, SPELL_MARK, BUFF, 80, 1, s_friend.guid, 200000 }, { 1, SPELL_PAIN, DEBUFF, 80, 2, s_dummy.guid, 18000 } }, true);
    });
    Step(script, 1000, "the character takes the dummy as its target and the walker as its focus; all get auras, all cast", [] {
        Check(Present({ &s_dummy, &s_crowded, &s_pet, &s_far, &s_mage, &s_doomed, &s_friend }), "the people of the other map are in range");
        Target(s_dummy);
        Focus(s_far);

        for (const Thing* unit : { &s_dummy, &s_pet, &s_far, &s_mage }) {
            SendAuras(unit->guid, { { 0, SPELL_INTELLECT, BUFF, 80, 1, g_server.player.guid, 600000 }, { 1, SPELL_PAIN, DEBUFF, 80, 3, s_friend.guid, 18000 } }, false);
        }

        SendSpellStart(s_dummy.guid, 0, SPELL_HEAL, 8000, s_dummy.guid);
        SendSpellStart(s_far.guid, 0, SPELL_FIREBALL, 8000, s_dummy.guid);
        SetChannelFields(s_pet, SPELL_DRAIN_LIFE, s_dummy.guid);
        SendChannelStart(s_pet.guid, SPELL_DRAIN_LIFE, 8000);
        SendSpellStart(g_server.player.guid, 0, SPELL_FIREBALL, 8000, s_dummy.guid);
    });
    Ask(script, 400, "player target pet focus");
    Step(script, 250, "the walker goes out of range with its cast running; the character leaves while all of them cast", [] {
        Update().OutOfRange({ s_far.guid }).Send();
        Trace("the addon was given %u events: %u of auras, %u of casts, %u lines of the combat log", Counter("ScriptedWorldAuras_Events"), Counter("ScriptedWorldAuras_AuraEvents"),
            Counter("ScriptedWorldAuras_CastEvents"), Counter("ScriptedWorldAuras_LogEvents"));
        Check(Counter("ScriptedWorldAuras_AuraEvents") > 20 && Counter("ScriptedWorldAuras_CastEvents") > 20 && Counter("ScriptedWorldAuras_LogEvents") > 20,
            "the addon was given more than 20 events of auras, of casts and of the combat log");
    });
    // What the client gives out while the character leaves is not read: the interface that holds the lines goes with it.
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_auras("auras", "auras and casts as an addon sees them: applied, refreshed, stacked, removed, 40 on a unit, out of range and back, casts started, delayed, interrupted, channelled, the caster gone", SceneAuras);

// ---- Scene "aura-load": what 200 units cost, with and without auras, and what an aura message costs. It checks
// nothing: its numbers go to the log, not to the trace, and are not the same in two runs.

static std::vector<Thing> s_crowd;
static uint64_t s_memoryBefore, s_memoryUnits;
static std::chrono::steady_clock::time_point s_framesStart;
static uint32_t s_framesClock;
static ULONG64 s_framesCycles;

static uint64_t MemoryNow() {
    PROCESS_MEMORY_COUNTERS_EX counters = {};
    counters.cb = sizeof(counters);
    GetProcessMemoryInfo(GetCurrentProcess(), static_cast<PROCESS_MEMORY_COUNTERS*>(static_cast<void*>(&counters)), sizeof(counters));
    return counters.PrivateUsage;
}

static void LogHandler(const char* what, uint32_t opcode) {
    static std::map<uint32_t, std::pair<uint64_t, uint32_t>> last;
    uint64_t nanoseconds;
    uint32_t calls;
    HandlerTime(opcode, &nanoseconds, &calls);
    std::pair<uint64_t, uint32_t>& before = last[opcode];

    if (calls > before.second) {
        Log("measure: %s: %u messages, %u ns each", what, calls - before.second, static_cast<uint32_t>((nanoseconds - before.first) / (calls - before.second)));
    }

    before = { nanoseconds, calls };
}

static void SendCrowdAuras(uint32_t count, bool all, uint32_t duration) {
    std::vector<AuraSlot> auras;

    for (uint32_t i = 0; i < count; i++) {
        auras.push_back({ static_cast<uint8_t>(i), s_plain[i], BUFF, 80, 1, i % 2 ? g_server.player.guid : s_crowd[0].guid, duration });
    }

    for (const Thing& unit : s_crowd) {
        SendAuras(unit.guid, auras, all);
    }
}

static void FramesStart() {
    s_framesStart = std::chrono::steady_clock::now();
    s_framesClock = ClockNow();
    QueryThreadCycleTime(GetCurrentThread(), &s_framesCycles);
}

static void FramesEnd(const char* what) {
    uint64_t microseconds = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - s_framesStart).count());
    // Three frames of the clock are 50 ms.
    uint32_t frames = (ClockNow() - s_framesClock) * 3 / 50;
    // The time of a frame is the one of the screen when the picture waits for it: the work of the main thread is counted
    // in cycles of the processor, which do not run while it waits.
    ULONG64 cycles = 0;
    QueryThreadCycleTime(GetCurrentThread(), &cycles);
    Log("measure: %s: %u frames, %u us each, %u thousand cycles of the main thread each", what, frames, frames ? static_cast<uint32_t>(microseconds / frames) : 0,
        frames ? static_cast<uint32_t>((cycles - s_framesCycles) / frames / 1000) : 0);
}

static void SceneAuraLoad(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);

    script.After(5000, "200 units arrive", [] {
        FindPlainBuffs(40);
        s_memoryBefore = MemoryNow();
        s_crowd.clear();
        Update update;

        for (uint32_t i = 0; i < 200; i++) {
            s_crowd.push_back(MakeUnit(900011, 7000 + i, "Aura Dummy", PLACE[0] + 3.0f + 1.5f * static_cast<float>(i % 20), PLACE[1] - 7.0f + 1.5f * static_cast<float>(i / 20), PLACE[2], 0.0f));
            update.Create(s_crowd.back());
        }

        update.Send();
    });
    script.When("they are there", [] { return HasObject(s_crowd.front().guid) && HasObject(s_crowd.back().guid); }, 20000, [] {});
    script.After(5000, "frames with 200 units without auras", FramesStart);
    script.After(5000, "each unit gets 10 auras", [] {
        FramesEnd("a frame with 200 units without auras");
        s_memoryUnits = MemoryNow();
        Log("measure: 200 units without auras: %d bytes each", static_cast<int32_t>((static_cast<int64_t>(s_memoryUnits) - static_cast<int64_t>(s_memoryBefore)) / 200));
        SendCrowdAuras(10, false, 600000);
    });
    script.After(3000, "frames with 200 units with 10 auras", [] {
        LogHandler("the first 10 auras of a unit, SMSG_AURA_UPDATE", SMSG_AURA_UPDATE);
        Log("measure: 10 auras: %d bytes more for each unit", static_cast<int32_t>((static_cast<int64_t>(MemoryNow()) - static_cast<int64_t>(s_memoryUnits)) / 200));
        FramesStart();
    });
    script.After(5000, "the 10 auras are refreshed, 20 times", [] {
        FramesEnd("a frame with 200 units with 10 auras");
    });

    for (uint32_t round = 0; round < 20; round++) {
        script.After(50, "10 auras refreshed", [round] { SendCrowdAuras(10, false, 600000 - 1000 * round); });
    }

    script.After(1000, "full updates of 10 auras, 20 times", [] {
        LogHandler("10 auras refreshed, SMSG_AURA_UPDATE", SMSG_AURA_UPDATE);
    });

    for (uint32_t round = 0; round < 20; round++) {
        script.After(50, "a full update of 10 auras", [round] { SendCrowdAuras(10, true, 500000 - 1000 * round); });
    }

    script.After(1000, "each unit gets 40 auras", [] {
        LogHandler("a full update of 10 auras, SMSG_AURA_UPDATE_ALL", SMSG_AURA_UPDATE_ALL);
        SendCrowdAuras(40, true, 400000);
    });
    script.After(3000, "full updates of 40 auras, 10 times", [] {
        LogHandler("the first 40 auras of a unit, SMSG_AURA_UPDATE_ALL", SMSG_AURA_UPDATE_ALL);
        Log("measure: 40 auras: %d bytes more for each unit than without auras", static_cast<int32_t>((static_cast<int64_t>(MemoryNow()) - static_cast<int64_t>(s_memoryUnits)) / 200));
    });

    for (uint32_t round = 0; round < 10; round++) {
        script.After(50, "a full update of 40 auras", [round] { SendCrowdAuras(40, true, 300000 - 1000 * round); });
    }

    script.After(1000, "every unit starts a cast", [] {
        LogHandler("a full update of 40 auras, SMSG_AURA_UPDATE_ALL", SMSG_AURA_UPDATE_ALL);

        for (const Thing& unit : s_crowd) {
            SendSpellStart(unit.guid, 0, SPELL_FIREBALL, 20000, s_crowd[0].guid);
        }
    });
    script.After(1000, "frames with 200 units with 40 auras and a cast", [] {
        LogHandler("a cast starts, SMSG_SPELL_START", SMSG_SPELL_START);
        FramesStart();
    });
    script.After(5000, "the units are destroyed", [] {
        FramesEnd("a frame with 200 units with 40 auras and a cast");

        for (const Thing& unit : s_crowd) {
            SendDestroy(unit.guid, false);
        }
    });
    script.After(3000, "they are gone", [] {
        Log("measure: after the 200 units: %d bytes more than before them", static_cast<int32_t>(static_cast<int64_t>(MemoryNow()) - static_cast<int64_t>(s_memoryBefore)));
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_auraLoad("aura-load", "200 units, 10 then 40 auras on each, a cast on each: memory, time of an aura message and time of a frame, in the log", SceneAuraLoad);

// ---- Scene "aura-copies": what an extension reads of the auras and of the cast of a unit, against what the server
// sent. The scene is the extension: it opens a table as a loader would, and asks for "client.Auras.1" and
// "client.Cast.1" through it.

static const ext_api* s_api;
static ext_component s_guidCopy, s_aurasCopy, s_castCopy;
static std::map<uint64_t, ext_auras> s_readAuras; // what the system was given in its last run, by GUID
static std::map<uint64_t, ext_cast> s_readCast;

static void ReadCopies(const ext_rows* rows) {
    for (uint32_t i = 0; i < rows->count; i++) {
        uint64_t guid = EXT_AT(const ext_guid, rows->columns[0], i)->guid;
        s_readAuras[guid] = *EXT_AT(const ext_auras, rows->columns[1], i);
        s_readCast[guid] = *EXT_AT(const ext_cast, rows->columns[2], i);
    }
}

static const ext_auras* AurasOf(uint64_t guid) {
    return static_cast<const ext_auras*>(s_api->get(s_api, s_api->entity_of(s_api, guid), s_aurasCopy));
}

static const ext_cast* CastOf(uint64_t guid) {
    return static_cast<const ext_cast*>(s_api->get(s_api, s_api->entity_of(s_api, guid), s_castCopy));
}

// What the client itself answers for the cast of a unit: the number of its cast and whether it shows as one that cannot
// be interrupted, as an extension is to read them.
static bool SameCastState(const ext_cast* cast, uint64_t guid) {
    const CGUnit_C* unit = static_cast<const CGUnit_C*>(ClntObjMgrObjectPtr(WOWGUID{ guid }, TYPE_UNIT, __FILE__, __LINE__));
    return cast && unit && cast->cast_count == (cast->spell ? unit->m_castCount : 0)
        && cast->flags == ((cast->spell || cast->channel_spell) && unit->IsCastNotInterruptible() ? EXT_CAST_NOT_INTERRUPTIBLE : 0) && cast->reserved == 0;
}

static void OpenCopies(const char* name) {
    s_api = Ecs::Open(name);
    Check(s_api != nullptr, "a table is open for %s", name);

    if (!s_api) {
        return;
    }

    s_guidCopy = s_api->component_find(s_api, "client.Guid.1");
    s_aurasCopy = s_api->component_find(s_api, "client.Auras.1");
    s_castCopy = s_api->component_find(s_api, "client.Cast.1");
    Check(s_guidCopy && s_aurasCopy && s_castCopy, "client.Auras.1 and client.Cast.1 are found");
    Check(!s_api->component_find(s_api, "client.Auras.2") && !s_api->component_find(s_api, "client.Cast.2") && !s_api->component_find(s_api, "client.Auras"),
        "another version of them is not");
}

static bool SameAura(const ext_aura& aura, const AuraSlot& sent, uint64_t caster, uint32_t now) {
    int32_t left = static_cast<int32_t>(aura.end_ms - now);
    return aura.spell == sent.spell && aura.slot == sent.slot && aura.flags == sent.flags && aura.level == sent.level && aura.stacks == sent.stacks && aura.caster == caster
        && aura.duration_ms == sent.durationMs && left > static_cast<int32_t>(sent.durationMs) - 2000 && left <= static_cast<int32_t>(sent.durationMs);
}

static void SceneAuraCopies(Script& script) {
    static std::vector<AuraSlot> sent;
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);

    script.After(1000, "people arrive", [] {
        MakePeople(PLACE);
        SendPeople();
    });
    script.When("they are there", [] { return Present({ &s_dummy, &s_crowded, &s_pet, &s_far, &s_mage, &s_doomed, &s_friend }); }, 10000, [] {
        FindPlainBuffs(70);
        Check(s_plain.size() == 70, "%u plain buffs were found in the spell records, of 70", static_cast<uint32_t>(s_plain.size()));
    });
    script.After(500, "an extension asks for the copies and reads them in a system", [] {
        OpenCopies("scene-copies");

        if (s_api) {
            ext_term terms[3] = { { s_guidCopy, EXT_READ, 0 }, { s_aurasCopy, EXT_READ, 0 }, { s_castCopy, EXT_READ, 0 } };
            Check(s_api->system_create(s_api, "read", s_api->phase(s_api, "Update"), terms, 3, ReadCopies, nullptr) == EXT_OK, "its system is made");
        }
    });
    script.After(500, "nobody has an aura or a cast yet", [] {
        const ext_auras* auras = AurasOf(s_dummy.guid);
        const ext_cast* cast = CastOf(s_mage.guid);
        Check(auras && auras->count == 0 && auras->total == 0 && auras->now_ms != 0, "a unit without aura: an empty list");
        Check(cast && cast->spell == 0 && cast->channel_spell == 0 && cast->now_ms != 0, "a unit without cast: no spell");
        Check(cast && cast->cast_count == 0 && cast->flags == 0 && cast->reserved == 0, "and no number of a cast, no flag");
        Check(AurasOf(g_server.player.guid) && CastOf(g_server.player.guid) && AurasOf(s_friend.guid), "the character and another player have them too");
        Check(s_readAuras.count(s_dummy.guid) && s_readAuras[s_dummy.guid].count == 0 && s_readCast.count(s_mage.guid) && s_readCast[s_mage.guid].spell == 0,
            "the system was given the same, for %u units and players", static_cast<uint32_t>(s_readAuras.size()));

        sent = {
            { 0, SPELL_INTELLECT, BUFF, 80, 1, s_friend.guid, 600000 },
            { 1, SPELL_MARK, BUFF, 80, 1, g_server.player.guid, 300000 },
            { 2, SPELL_FORTITUDE, static_cast<uint8_t>(BUFF | AURA_FLAG_SELF_CAST), 80, 1, 0, 120000 },
            { 5, SPELL_PAIN, DEBUFF, 70, 3, s_mage.guid, 18000 },
        };
        SendAuras(s_dummy.guid, sent, false);
        SendSpellStart(s_mage.guid, 7, SPELL_FIREBALL, 3000, s_dummy.guid);
        SetChannelFields(s_pet, SPELL_DRAIN_LIFE, s_mage.guid);
        SendChannelStart(s_pet.guid, SPELL_DRAIN_LIFE, 8000);
    });
    script.After(500, "a unit has four auras, one casts, one channels", [] {
        const ext_auras* auras = AurasOf(s_dummy.guid);
        Check(auras && auras->count == 4 && auras->total == 4, "four auras are read (%u of %u)", auras ? auras->count : 0, auras ? auras->total : 0);

        if (auras && auras->count == 4) {
            Check(SameAura(auras->aura[0], sent[0], s_friend.guid, auras->now_ms) && SameAura(auras->aura[1], sent[1], g_server.player.guid, auras->now_ms)
                && SameAura(auras->aura[2], sent[2], s_dummy.guid, auras->now_ms) && SameAura(auras->aura[3], sent[3], s_mage.guid, auras->now_ms),
                "each is what the server sent: spell, slot, flags, level, doses, caster, duration, end");
            const ext_auras& read = s_readAuras[s_dummy.guid];
            Check(read.count == 4 && read.total == 4 && !memcmp(read.aura, auras->aura, 4 * sizeof(ext_aura)), "the system was given the same four");
        }

        const ext_cast* cast = CastOf(s_mage.guid);
        Check(cast && cast->spell == SPELL_FIREBALL && cast->end_ms - cast->start_ms == 3000 && cast->now_ms - cast->start_ms < 2000 && cast->channel_spell == 0,
            "the cast of the mage is read: spell %u, %u ms, started %u ms ago, aimed at %016llx", cast ? cast->spell : 0, cast ? cast->end_ms - cast->start_ms : 0,
            cast ? cast->now_ms - cast->start_ms : 0, static_cast<unsigned long long>(cast ? cast->target : 0));
        Check(cast && cast->target == s_dummy.guid, "it is aimed at the dummy");
        Check(cast && cast->cast_count == 7 && SameCastState(cast, s_mage.guid), "it carries the number the server gave the cast, 7, and the flags the client answers: %u, %u", cast ? cast->cast_count : 0, cast ? cast->flags : 0);
        const ext_cast& readCast = s_readCast[s_mage.guid];
        Check(cast && readCast.spell == cast->spell && readCast.start_ms == cast->start_ms && readCast.end_ms == cast->end_ms && readCast.target == cast->target && readCast.cast_count == cast->cast_count && readCast.flags == cast->flags,
            "the system was given the same cast");
        const ext_cast* channel = CastOf(s_pet.guid);
        Check(channel && channel->channel_spell == SPELL_DRAIN_LIFE && channel->channel_end_ms - channel->channel_start_ms == 8000 && channel->spell == 0,
            "the channel of the pet is read: spell %u, %u ms", channel ? channel->channel_spell : 0, channel ? channel->channel_end_ms - channel->channel_start_ms : 0);
        Check(channel && channel->cast_count == 0 && SameCastState(channel, s_pet.guid), "a channel has no number of a cast; its flags are those the client answers: %u", channel ? channel->flags : 0);
        Check(CastOf(s_dummy.guid) && CastOf(s_dummy.guid)->spell == 0 && AurasOf(s_mage.guid) && AurasOf(s_mage.guid)->count == 0, "the others have none");

        std::vector<AuraSlot> many;

        for (uint32_t i = 0; i < 70; i++) {
            many.push_back({ static_cast<uint8_t>(3 * i), s_plain[i], BUFF, 80, 1, s_friend.guid, 600000 });
        }

        SendAuras(s_crowded.guid, many, true);
        SendSpellFailure(s_mage.guid, 7, SPELL_FIREBALL, static_cast<uint8_t>(SpellCastResult::SPELL_FAILED_INTERRUPTED));
    });
    script.After(500, "a unit has 70 auras, the cast of the mage has failed, the dummy goes out of range", [] {
        const ext_auras* auras = AurasOf(s_crowded.guid);
        Check(auras && auras->count == EXT_AURAS_MOST && auras->total == 70, "the list is full: %u of %u", auras ? auras->count : 0, auras ? auras->total : 0);

        if (auras && auras->count == EXT_AURAS_MOST) {
            bool inOrder = true;

            for (uint32_t i = 0; i < EXT_AURAS_MOST; i++) {
                inOrder &= auras->aura[i].slot == 3 * i && auras->aura[i].spell == s_plain[i];
            }

            Check(inOrder, "it holds the first 64, in the order of their slots");
        }

        const ext_auras& read = s_readAuras[s_crowded.guid];
        Check(read.count == EXT_AURAS_MOST && read.total == 70, "the system was given the same");
        const ext_cast* cast = CastOf(s_mage.guid);
        Check(cast && cast->spell == 0 && cast->cast_count == 0 && cast->flags == 0, "the mage casts nothing any more");
        Check(s_readCast[s_mage.guid].spell == 0, "the system was told too");
        g_server.auras.erase(s_dummy.guid);
        Update().OutOfRange({ s_dummy.guid }).Send();
    });
    script.After(500, "the dummy returns, and the server says nothing of its auras", [] {
        Check(s_api && !s_api->entity_of(s_api, s_dummy.guid), "out of range, the extension does not know it");
        Update().Create(s_dummy).Send();
    });
    script.After(500, "its auras are read as before; the extension goes", [] {
        const ext_auras* auras = AurasOf(s_dummy.guid);
        Check(auras && auras->count == 4 && auras->total == 4 && auras->aura[3].spell == SPELL_PAIN && auras->aura[3].slot == 5, "the four auras it kept are read");
        Ecs::Close(s_api);
        s_api = nullptr;
        s_readAuras.clear();
        s_readCast.clear();
    });
    script.After(500, "another extension comes and reads without a system", [] {
        Check(s_readAuras.empty(), "the system of the first one runs no more");
        OpenCopies("scene-again");
    });
    script.After(500, "it reads the same", [] {
        const ext_auras* auras = s_api ? AurasOf(s_crowded.guid) : nullptr;
        const ext_cast* channel = s_api ? CastOf(s_pet.guid) : nullptr;
        Check(auras && auras->count == EXT_AURAS_MOST && auras->total == 70, "the 70 auras, a full list");
        Check(channel && channel->channel_spell == SPELL_DRAIN_LIFE, "the channel of the pet");
    });
    // The table stays open through the logout: the entities must all leave with it there.
    StepsLogout(script);
    script.After(0, "the extension goes", [] {
        Ecs::Close(s_api);
        s_api = nullptr;
    });
    StepsQuit(script);
}

static SceneEntry s_auraCopies("aura-copies", "an extension reads client.Auras.1 and client.Cast.1 of units: four auras, a cast, a channel, a full list of 70, out of range and back", SceneAuraCopies);
