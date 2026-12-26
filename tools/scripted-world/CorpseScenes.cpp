#include "tools/scripted-world/ScriptedWorld.h"

#include <cmath>
#include <cstdio>
#include "engine/base/Coordinate.h"
#include "engine/event/Event.h"
#include "engine/console/ConsoleVar.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/ecs/Ecs.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/corpses/Corpses.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/DynamicObjects.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/network/Types.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/ui/framework/WorldFrame.h"
#include "tools/scripted-world/Fields.h"

// Scene "corpses": the corpses and the areas of spells, as a player meets them. Corpses with equipment and of bones, near
// and far, on a lift, of a friend, of an enemy and of the character itself; areas of 3.3.5 visuals and of newer ones,
// thrown and at once. Each is looked at (where it is, its model, what hangs on it), the mouse goes over the corpses and
// clicks on them, their fields change, they leave and come back, they are destroyed, and the character leaves the world
// among them.
//
// Areas of newer visuals are only there when the data has them.

static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };

enum : uint16_t {
    F_CORPSE = OBJECT_END,
    F_CORPSE_OWNER = F_CORPSE + CGCorpseData::CORPSE_FIELD_OWNER,
    F_CORPSE_DISPLAY_ID = F_CORPSE + CGCorpseData::CORPSE_FIELD_DISPLAY_ID,
    F_CORPSE_ITEM = F_CORPSE + CGCorpseData::CORPSE_FIELD_ITEM,
    F_CORPSE_BYTES_1 = F_CORPSE + CGCorpseData::CORPSE_FIELD_BYTES_1,
    F_CORPSE_BYTES_2 = F_CORPSE + CGCorpseData::CORPSE_FIELD_BYTES_2,
    F_CORPSE_GUILD = F_CORPSE + CGCorpseData::CORPSE_FIELD_GUILD,
    F_CORPSE_FLAGS = F_CORPSE + CGCorpseData::CORPSE_FIELD_FLAGS,
    F_CORPSE_DYNAMIC_FLAGS = F_CORPSE + CGCorpseData::CORPSE_FIELD_DYNAMIC_FLAGS,
    F_PLAYER_FARSIGHT = F_PLAYER + CGPlayerLocalData::PLAYER_FARSIGHT,
};

static const uint32_t GUILD = 77;
static const uint32_t SPELL_RESURRECTION = 2006;

static Thing s_near, s_bones, s_loot, s_own, s_far, s_enemy, s_rider;
static Thing s_lift, s_caster;
static Thing s_plain, s_rain, s_thrown, s_carried, s_focus, s_newer, s_newerThrown;
static uint32_t s_spellPlain, s_spellRain, s_spellThrown, s_spellNewer, s_spellNewerThrown;
static uint32_t s_alignments;

// ---- What the server holds

static void Spot(float ahead, float left, float (&place)[3]) {
    place[0] = PLACE[0] + ahead * std::cos(PLACE[3]) - left * std::sin(PLACE[3]);
    place[1] = PLACE[1] + ahead * std::sin(PLACE[3]) + left * std::cos(PLACE[3]);
    place[2] = PLACE[2];
}

static Thing MakeCorpse(uint32_t low, uint32_t ownerLow, const char* name, uint8_t race, uint32_t displayId, uint32_t flags, float ahead, float left) {
    Thing corpse;
    corpse.guid = 0xF101000000000000ull | low;
    corpse.typeId = ID_CORPSE;
    corpse.name = name;
    float place[3];
    Spot(ahead, left, place);
    corpse.place.x = place[0];
    corpse.place.y = place[1];
    corpse.place.z = place[2];
    corpse.place.facing = PLACE[3] + 0.5f;
    const uint64_t owner = ownerLow ? GuidPlayer(ownerLow) : g_server.player.guid;

    if (ownerLow) {
        PlayerName& known = g_server.names[owner];
        known.name = name;
        known.race = race;
    }

    corpse.SetGuid(F_GUID, corpse.guid).Set(F_TYPE, HEIR_TYPE_CORPSE).SetFloat(F_SCALE, 1.0f);
    corpse.SetGuid(F_CORPSE_OWNER, owner).Set(F_CORPSE_DISPLAY_ID, displayId).SetBytes(F_CORPSE_BYTES_1, 0, race, 0, 2).SetBytes(F_CORPSE_BYTES_2, 1, 2, 3, 1);
    corpse.Set(F_CORPSE_FLAGS, flags).Set(F_CORPSE_DYNAMIC_FLAGS, 0);
    return corpse;
}

static uint32_t GuildTabardDisplay() {
    for (int32_t index = 0; index < g_itemDisplayInfoDB.GetNumRecords(); index++) {
        ItemDisplayInfoRec display;

        if (g_itemDisplayInfoDB.GetRecordByIndex(index, &display) && (display.m_flags & ItemDisplayInfoRec::DISPLAY_FLAGS::GUILD_TABARD)) {
            return static_cast<uint32_t>(display.m_ID);
        }
    }

    return 0;
}

// What the character wears, as a server writes it in a corpse: the display, and the kind of place in the high byte.
static void Dress(Thing& corpse) {
    for (uint16_t slot = 0; slot < CGCorpseData::CORPSE_FIELD_ITEM_SIZE; slot++) {
        const auto known = g_server.items.find(g_server.player.Get(static_cast<uint16_t>(F_PLAYER_VISIBLE_ITEM_1 + 2 * slot)));

        if (known != g_server.items.end()) {
            corpse.Set(static_cast<uint16_t>(F_CORPSE_ITEM + slot), known->second.displayId | known->second.inventoryType << 24);
        }
    }

    corpse.Set(F_CORPSE_ITEM + INVSLOT_TABARD, GuildTabardDisplay() | INVTYPE_TABARD << 24).Set(F_CORPSE_GUILD, GUILD);
}

static void Ride(Thing& thing, float x, float y) {
    thing.place.x = s_lift.place.x + x;
    thing.place.y = s_lift.place.y + y;
    thing.place.z = s_lift.place.z;
    thing.place.transport = s_lift.guid;
    thing.place.tx = x;
    thing.place.ty = y;
    thing.place.tz = 0.0f;
    thing.place.tfacing = 1.0f;
}

// Side by side for the one who looks: none is in front of another under the mouse.
static void MakeCorpses() {
    const ChrRacesRec* human = g_chrRacesDB.GetRecord(1);
    const ChrRacesRec* orc = g_chrRacesDB.GetRecord(2);
    const uint32_t humanDisplay = human ? static_cast<uint32_t>(human->m_MaleDisplayId) : 49;
    const uint32_t orcDisplay = orc ? static_cast<uint32_t>(orc->m_MaleDisplayId) : 51;
    s_near = MakeCorpse(1, 7001, "Corpsenear", 1, humanDisplay, 0, 4.0f, 5.5f);
    Dress(s_near);
    s_bones = MakeCorpse(2, 7002, "Corpsebones", 1, humanDisplay, CORPSE_FIELD_FLAG_BONES, 10.0f, 5.0f);
    s_loot = MakeCorpse(3, 7003, "Corpseloot", 1, humanDisplay, 0, 4.0f, -1.0f);
    s_loot.Set(F_CORPSE_DYNAMIC_FLAGS, CORPSE_DFLAG_LOOTABLE);
    s_own = MakeCorpse(4, 0, "", 1, humanDisplay, CORPSE_FIELD_FLAG_HIDE_HELM | CORPSE_FIELD_FLAG_HIDE_CLOAK, 10.0f, 2.7f);
    Dress(s_own);
    s_far = MakeCorpse(5, 7005, "Corpsefar", 1, humanDisplay, 0, 70.0f, 0.0f);
    Dress(s_far);
    s_enemy = MakeCorpse(6, 7006, "Corpseenemy", 2, orcDisplay, CORPSE_FIELD_FLAG_PVP | CORPSE_FIELD_FLAG_SKINNABLE, 4.5f, -5.5f);
    s_rider = MakeCorpse(8, 7008, "Corpserider", 1, humanDisplay, 0, 0.0f, 0.0f);
    Dress(s_rider);
    Ride(s_rider, 1.0f, 0.5f);
}

// The first spells of the data that put an area on the ground: one with a model and a sound, one whose models fall from
// the sky, one that flies there first.
static void FindSpells() {
    s_spellPlain = s_spellRain = s_spellThrown = 0;

    for (int32_t index = 0; index < g_spellDB.GetNumRecords(); index++) {
        SpellRec spell;

        if (!g_spellDB.GetRecordByIndex(index, &spell)) {
            continue;
        }

        const bool leavesArea = spell.m_effect[0] == SPELL_EFFECT_PERSISTENT_AREA_AURA || spell.m_effect[1] == SPELL_EFFECT_PERSISTENT_AREA_AURA || spell.m_effect[2] == SPELL_EFFECT_PERSISTENT_AREA_AURA;
        const SpellVisualRec* visual = leavesArea ? GetSpellVisual(&spell) : nullptr;
        const SpellVisualKitRec* kit = visual ? g_spellVisualKitDB.GetRecord(visual->m_persistentAreaKit) : nullptr;
        const SpellVisualEffectNameRec* effect = kit ? g_spellVisualEffectNameDB.GetRecord(kit->m_worldEffect) : nullptr;

        if (!effect || !effect->m_fileName || !effect->m_fileName[0]) {
            continue;
        }

        const uint32_t id = static_cast<uint32_t>(spell.m_ID);
        bool rains = false;

        for (uint32_t proc = 0; proc < NUM_SPELL_VISUAL_CHAR_PROCS; proc++) {
            rains = rains || kit->m_charProc[proc] == SPELL_VISUAL_CHAR_PROC_BLIZZARD;
        }

        if (spell.m_speed > 5.0f) {
            s_spellThrown = s_spellThrown ? s_spellThrown : id;
        } else if (rains) {
            s_spellRain = s_spellRain ? s_spellRain : id;
        } else if (kit->m_soundID) {
            s_spellPlain = s_spellPlain ? s_spellPlain : id;
        }
    }

    NewerAreaSpells(s_spellNewer, s_spellNewerThrown);
    Trace("spells with an area: %u, %u with things that fall, %u thrown; of newer visuals %u, %u thrown", s_spellPlain, s_spellRain, s_spellThrown, s_spellNewer, s_spellNewerThrown);
    Check(s_spellPlain && s_spellRain, "the data has areas of 3.3.5 visuals");
}

static Thing Area(uint32_t low, uint32_t spell, float ahead, float left, uint32_t castTime) {
    float place[3];
    Spot(ahead, left, place);
    Thing area = MakeArea(0xF100000000000000ull | low, spell, s_caster.guid, place, castTime);
    area.place.facing = 1.0f;
    return area;
}

static void TellGuild() {
    Out out;
    out.U32(GUILD).Str("Corpse Guild");

    for (uint32_t rank = 0; rank < 10; rank++) {
        out.Str(rank < 2 ? "Rank" : "");
    }

    out.U32(3).U32(4).U32(2).U32(5).U32(6).U32(2);
    out.Send(SMSG_QUERY_GUILD_INFO_RESPONSE);
}

// ---- What the client shows

static CGObject_C* Object(uint64_t guid) {
    return ClntObjMgrObjectPtr(WOWGUID{ guid }, TYPE_OBJECT, __FILE__, __LINE__);
}

static const char* FileOf(const CM2Model* model) {
    return model && model->m_shared ? model->m_shared->m_fileName : "";
}

static void Look(const char* what, uint64_t guid) {
    CGObject_C* object = Object(guid);

    if (!object) {
        Trace("  %s: not there%s", what, InLazyList(guid) ? ", kept aside" : "");
        return;
    }

    const C3Vector position = object->GetPosition();
    const C3Vector raw = object->GetRawPosition();
    Trace("  %s: at %.3f %.3f %.3f, raw %.3f %.3f %.3f, faces %.4f, on %016llX", what, position.x, position.y, position.z, raw.x, raw.y, raw.z, object->GetFacing(), static_cast<unsigned long long>(object->GetTransportGUID()));
    uint32_t effects = 0;

    for (const CEffect* effect = object->m_effectList; effect; effect = effect->m_next) {
        effects++;
    }

    Trace("    scale %.4f, true %.4f, highlight %d, alpha %u, in the map %d, effects %u, name %s", object->GetScale(), object->GetTrueScale(), object->CanHighlight(), object->m_fade->m_alpha, object->m_worldObject ? 1 : 0, effects,
        object->GetObjectName() ? object->GetObjectName() : "none");
    const C44Matrix matrix = object->GetMatrix();
    Trace("    matrix %.4f %.4f, %.4f %.4f, %.3f %.3f %.3f", matrix.a0, matrix.a1, matrix.b0, matrix.b1, matrix.d0, matrix.d1, matrix.d2);
    CM2Model* model = object->GetObjectModel();

    if (!model) {
        Trace("    no model");
        return;
    }

    M2BoneSequenceInfo info = {};
    const bool loaded = model->IsLoaded(0, 0);

    if (loaded) {
        model->GetBoneSequenceInfo(M2_KEY_BONE_NONE, info);
    }

    const C44Matrix& world = model->m_worldTransform;
    Trace("    model %s, loaded %d, sequence %u, placed %.4f %.4f %.4f, %.4f %.4f %.4f, %.3f %.3f %.3f", FileOf(model), loaded ? 1 : 0, info.m_sequenceId, world.a0, world.a1, world.a2, world.c0, world.c1, world.c2, world.d0, world.d1, world.d2);

    for (const CM2Model* attached = model->m_attachList; attached; attached = attached->m_attachNext) {
        Trace("    holds %s", FileOf(attached));
    }
}

static uint32_t s_boxChecks;

// A check that writes only when it fails.
template <typename... Args>
static void Fault(bool ok, const char* format, Args... args) {
    s_boxChecks++;

    if (!ok) {
        Check(false, format, args...);
    }
}

// What the client keeps of a corpse is a box of its entity, and so is what it keeps of an area: every one has its own,
// in range or not, nothing else has one, and the world counts no other.
static void CheckBoxes() {
    ObjectMgr* manager = ClntObjMgrGetCurrent();

    if (!manager) {
        return;
    }

    uint32_t corpses = 0;
    uint32_t areas = 0;

    for (auto* table : { &manager->m_objects, &manager->m_lazyCleanupObjects }) {
        for (CGObject_C* object = table->Head(); object; object = table->Next(object)) {
            const bool isCorpse = (object->m_obj->m_type & TYPE_CORPSE) != 0;
            const bool isArea = (object->m_obj->m_type & TYPE_DYNAMICOBJECT) != 0;
            const uint64_t guid = object->m_obj->m_guid.m_guid;
            corpses += isCorpse ? 1 : 0;
            areas += isArea ? 1 : 0;
            const Corpse corpse = Corpse::From(object);
            const DynamicObject area = DynamicObject::From(object);
            Fault(static_cast<bool>(corpse) == isCorpse, "%016llX has the state of a corpse exactly when it is one", guid);
            Fault(static_cast<bool>(area) == isArea, "%016llX has the state of an area exactly when it is one", guid);
            Fault(Ecs::BoxOf(object->m_entity, Ecs::BOX_CORPSE) == (corpse ? &corpse.State() : nullptr), "%016llX: the box of the corpse is the one the object points at", guid);
            Fault(Ecs::BoxOf(object->m_entity, Ecs::BOX_DYNAMIC_OBJECT) == (area ? &area.State() : nullptr), "%016llX: the box of the area is the one the object points at", guid);
        }
    }

    Fault(Ecs::BoxCount(Ecs::BOX_CORPSE) == corpses, "%u boxes of corpses in the world for %u corpses", Ecs::BoxCount(Ecs::BOX_CORPSE), corpses);
    Fault(Ecs::BoxCount(Ecs::BOX_DYNAMIC_OBJECT) == areas, "%u boxes of areas in the world for %u areas", Ecs::BoxCount(Ecs::BOX_DYNAMIC_OBJECT), areas);
}

// Once the character has left the world nothing of any of them is left.
static void CheckNothingLeft() {
    Fault(Ecs::BoxCount(Ecs::BOX_CORPSE) == 0, "%u boxes of corpses are left once the character is out of the world", Ecs::BoxCount(Ecs::BOX_CORPSE));
    Fault(Ecs::BoxCount(Ecs::BOX_DYNAMIC_OBJECT) == 0, "%u boxes of areas are left once the character is out of the world", Ecs::BoxCount(Ecs::BOX_DYNAMIC_OBJECT));
    Log("measure: %u checks of the boxes of corpses and areas", s_boxChecks);
}

static void LookCorpses() {
    CheckBoxes();
    Look("near", s_near.guid);
    Look("bones", s_bones.guid);
    Look("loot", s_loot.guid);
    Look("own", s_own.guid);
    Look("far", s_far.guid);
    Look("enemy", s_enemy.guid);
    Look("rider", s_rider.guid);
}

static void LookAreas() {
    CheckBoxes();
    for (const auto& [name, area] : { std::pair<const char*, const Thing*>{ "plain", &s_plain }, { "rain", &s_rain }, { "thrown", &s_thrown }, { "carried", &s_carried }, { "focus", &s_focus }, { "newer", &s_newer },
             { "newer thrown", &s_newerThrown } }) {
        if (area->guid) {
            Look(name, area->guid);
        }
    }
}

static bool Loaded() {
    for (const Thing* thing : { &s_near, &s_bones, &s_loot, &s_own, &s_far, &s_enemy, &s_rider, &s_plain, &s_rain, &s_thrown, &s_carried, &s_focus, &s_caster, &s_lift }) {
        CGObject_C* object = thing->guid ? Object(thing->guid) : nullptr;
        CM2Model* model = object ? object->GetObjectModel() : nullptr;

        if (model && !model->IsLoaded(0, 1)) {
            return false;
        }

        for (CM2Model* attached = model ? model->m_attachList : nullptr; attached; attached = attached->m_attachNext) {
            if (!attached->IsLoaded(0, 0)) {
                return false;
            }
        }
    }

    return true;
}

// After a wait whose length is not the same in two runs: the models, then a fixed time on the clock.
static void Align(Script& script) {
    script.After(100, "the client took it", [] {});
    script.When("the models asked for are read", Loaded, 60000);
    script.After(1500, "everything stands still", [] {});
    script.After(0, "the clock is set", [] {
        const uint32_t time = 400000 + 200000 * s_alignments++;
        Check(ClockAlign(time), "the clock was before %u ms", time);
    });
    script.After(500, "the frames go on", [] {});
}

// ---- The mouse and what an addon sees

static void Listen() {
    RunLua("CorpseLines = {} "
           "CorpseFrame = CorpseFrame or CreateFrame('Frame') "
           "for _, event in ipairs({ 'UPDATE_MOUSEOVER_UNIT', 'PLAYER_TARGET_CHANGED', 'LOOT_OPENED', 'LOOT_CLOSED', 'CORPSE_IN_RANGE', 'CORPSE_OUT_OF_RANGE', 'UI_ERROR_MESSAGE', 'CURRENT_SPELL_CAST_CHANGED', "
           "'PLAYER_FARSIGHT_FOCUS_CHANGED', 'UNIT_PORTRAIT_UPDATE' }) do CorpseFrame:RegisterEvent(event) end "
           "CorpseFrame:SetScript('OnEvent', function(self, event, ...) local line = event for index = 1, select('#', ...) do line = line .. ' ' .. tostring((select(index, ...))) end "
           "CorpseLines[#CorpseLines + 1] = line end) "
           "CorpsePicture = CorpsePicture or CorpseFrame:CreateTexture()");
}

static void Drain() {
    TraceLines("CorpseLines");
}

static void AskMouse() {
    RunLua("local function add(text) CorpseLines[#CorpseLines + 1] = (tostring(text):gsub('|', '!'):gsub('\\n', '/')) end "
           "add('tooltip ' .. (GameTooltip:IsShown() and 'shown' or 'hidden') .. ': ' .. tostring(GameTooltipTextLeft1:GetText())) "
           "add('mouseover ' .. tostring(UnitName('mouseover')) .. ', corpse ' .. tostring(UnitIsCorpse('mouseover')) .. ', pvp ' .. tostring(UnitIsPVP('mouseover')) .. ', faction ' .. "
           "tostring(UnitFactionGroup('mouseover')) .. ', exists ' .. tostring(UnitExists('mouseover')) .. ', friend ' .. tostring(UnitIsFriend('player', 'mouseover')) .. ', guid ' .. tostring(UnitGUID('mouseover'))) "
           "SetPortraitTexture(CorpsePicture, 'mouseover') add('portrait ' .. tostring(CorpsePicture:GetTexture()))");
    Drain();
}

static void MouseTo(uint64_t guid) {
    CGObject_C* object = Object(guid);
    CGWorldFrame* frame = CGWorldFrame::GetActive();

    if (!object || !frame) {
        Check(false, "the thing the mouse goes to is there");
        return;
    }

    C3Vector place = object->GetPosition();
    place.z += 0.15f;
    C3Vector screen(0.0f, 0.0f, 0.0f);
    uint32_t bounds = 0;
    Check(frame->GetScreenCoordinates(place, &screen, &bounds), "it is on the screen");
    EVENT_DATA_MOUSE data = {};
    data.mode = MOUSE_MODE_NORMAL;
    data.button = MOUSE_BUTTON_NONE;
    DDCToNDC(screen.x, screen.y, &data.x, &data.y);
    data.time = ClockNow();
    EventQueuePost(nullptr, EVENT_ID_MOUSEMOVE, &data, sizeof(data));
}

static void Click(MOUSEBUTTON button) {
    if (CGWorldFrame* frame = CGWorldFrame::GetActive()) {
        frame->SetupDefaultAction();
        frame->PerformDefaultAction(button);
    }
}

static void Meet(Script& script, const char* name, const Thing& thing) {
    script.After(100, name, [&thing] { MouseTo(thing.guid); });
    script.After(300, "the mouse is over it", AskMouse);
    script.After(50, "a left click", [] { Click(MOUSE_BUTTON_LEFT); });
    script.After(200, "a right click", [] {
        Drain();
        Click(MOUSE_BUTTON_RIGHT);
    });
    script.After(300, "after the clicks", Drain);
}

static void Change(Thing& thing, uint16_t field, uint32_t value) {
    thing.Set(field, value);
    Update().Values(thing, { field }).Send();
}

static void CheckEntities(const char* when) {
    CheckBoxes();
    Check(Entities() == ObjectsInManager() + ObjectsOutOfRange(), "%s: an entity for each object", when);
}

// ---- The steps

static void StepsCorpses(Script& script) {
    script.After(500, "a lift, someone, and the corpses", [] {
        float place[3];
        Spot(12.0f, 8.0f, place);
        s_lift = MakeGameObject(910003, 7100, "Corpse Lift", 11, GameObjectDisplay("elevator", 0), place[0], place[1], place[2], 0.8f);
        s_lift.extraFlags = OBJECT_UPDATE_FLAGS::UPDATEFLAG_TRANSPORT;
        Spot(8.0f, -6.0f, place);
        s_caster = MakePlayer(7010, "Corpsecaster", place[0], place[1], place[2], PLACE[3]);
        MakeCorpses();
        Update().Create(s_lift).Create(s_caster).Create(s_near).Create(s_bones).Create(s_loot).Create(s_own).Create(s_far).Create(s_enemy).Send();
    });
    // Who comes in the message that makes the lift is not put on it.
    script.After(500, "a corpse on the lift", [] { Update().Create(s_rider).Send(); });
    script.After(200, "the server tells the guild", TellGuild);
    Align(script);
    script.After(0, "the corpses", [] {
        CheckEntities("with the corpses");
        LookCorpses();
        Drain();
    });
    Meet(script, "the mouse goes over the corpse with equipment", s_near);
    Meet(script, "the mouse goes over the bones", s_bones);
    Meet(script, "the mouse goes over the corpse of an enemy", s_enemy);
    Meet(script, "the mouse goes over the own corpse", s_own);
    Meet(script, "the mouse goes over the corpse with loot", s_loot);
    script.After(100, "the server opens the loot", [] {
        Out out;
        out.U64(s_loot.guid).U8(1).U32(250).U8(0);
        out.Send(SMSG_LOOT_RESPONSE);
    });
    script.After(400, "the loot is open", [] {
        Drain();
        SendDestroy(s_loot.guid, false);
    });
    script.After(400, "the corpse went while its loot was open", [] {
        Look("loot", s_loot.guid);
        RunLua("CloseLoot()");
        Drain();
    });

    // ---- A spell that asks for the corpse of a friend.
    script.After(100, "the character learns to bring back the dead", [] {
        Update().Values(g_server.player.guid, { { F_UNIT_POWER1, 90000 }, { F_UNIT_MAXPOWER1, 90000 } }).Send();
        Out().U32(SPELL_RESURRECTION).U16(0).Send(SMSG_LEARNED_SPELL);
    });
    script.After(300, "the spell asks for a corpse", [] {
        Check(Spell_C_CastSpell(ClntObjMgrGetActivePlayerObj(), SPELL_RESURRECTION, Item(), WOWGUID(), nullptr, false), "the spell starts");
        RunLua("CorpseLines[#CorpseLines + 1] = 'the spell asks for a target: ' .. tostring(SpellIsTargeting())");
        Drain();
        MouseTo(s_enemy.guid);
    });
    script.After(200, "a click on the corpse of an enemy", [] {
        AskMouse();
        Click(MOUSE_BUTTON_LEFT);
    });
    script.After(200, "then the mouse goes to the corpse of a friend", [] {
        RunLua("CorpseLines[#CorpseLines + 1] = 'the spell asks for a target: ' .. tostring(SpellIsTargeting())");
        Drain();
        MouseTo(s_near.guid);
    });
    script.After(200, "a click on it", [] {
        AskMouse();
        Click(MOUSE_BUTTON_LEFT);
    });
    script.After(300, "after the click", [] {
        RunLua("CorpseLines[#CorpseLines + 1] = 'the spell asks for a target: ' .. tostring(SpellIsTargeting()) SpellStopTargeting()");
        Drain();
    });

    // ---- What changes on a corpse.
    script.After(200, "a corpse can be looted", [] { Change(s_near, F_CORPSE_DYNAMIC_FLAGS, CORPSE_DFLAG_LOOTABLE); });
    script.After(1000, "it shows", [] {
        Look("near", s_near.guid);
        Change(s_near, F_CORPSE_DYNAMIC_FLAGS, 0);
    });
    script.After(300, "it does not show any more", [] {
        Look("near", s_near.guid);
        s_near.SetFloat(F_SCALE, 1.5f);
        Update().Values(s_near, { F_SCALE }).Send();
    });
    script.After(2500, "the corpse is larger", [] {
        Look("near", s_near.guid);
        Update().OutOfRange({ s_near.guid, s_rider.guid, s_own.guid, s_far.guid, s_bones.guid }).Send();
    });
    script.After(500, "five corpses are out of range", [] {
        LookCorpses();
        TraceOutOfRange(ID_CORPSE);
        CheckEntities("with corpses out of range");
        s_near.Set(F_CORPSE_DYNAMIC_FLAGS, CORPSE_DFLAG_LOOTABLE);
        s_rider.place.tx = -1.0f;
        Update().Create(s_near).Create(s_rider).Create(s_own).Create(s_bones).Send();
        SendDestroy(s_far.guid, false);
    });
    Align(script);
    script.After(0, "four came back, one was destroyed", LookCorpses);
    script.After(100, "a corpse turns to bones", [] { Change(s_near, F_CORPSE_FLAGS, CORPSE_FIELD_FLAG_BONES); });
    Align(script);
    script.After(0, "the bones", [] {
        Look("near", s_near.guid);
        Change(s_near, F_CORPSE_DYNAMIC_FLAGS, 0);
    });
    Meet(script, "the mouse goes over the new bones", s_near);
    script.After(200, "two are destroyed", [] {
        SendDestroy(s_near.guid, false);
        SendDestroy(s_rider.guid, true);
    });
    script.After(500, "they are gone", LookCorpses);
}

static void StepsAreas(Script& script) {
    script.After(100, "areas at once", [] {
        // The runs have the sound off, and a sound that does not start is kept nowhere. The output is none either way.
        if (CVar* sound = CVar::Lookup("Sound_EnableAllSound")) {
            sound->Set("1", true, false, false, true);
        }

        FindSpells();
        s_plain = Area(1, s_spellPlain, 5.0f, 3.0f, ClockNow());
        s_rain = Area(2, s_spellRain, 7.0f, -3.0f, ClockNow());
        s_carried = Area(3, s_spellPlain, 0.0f, 0.0f, ClockNow());
        // Neither an area nor a place to look from: its size follows its radius.
        s_carried.SetBytes(OBJECT_END + CGDynamicObjectData::DYNAMICOBJECT_BYTES, 0, 0, 0, 0).SetFloat(OBJECT_END + CGDynamicObjectData::DYNAMICOBJECT_RADIUS, 5.0f);
        Ride(s_carried, 0.5f, 1.0f);
        Update update;
        update.Create(s_plain).Create(s_rain).Create(s_carried);

        if (s_spellNewer) {
            s_newer = Area(4, s_spellNewer, 5.0f, 0.0f, ClockNow());
            update.Create(s_newer);
        }

        update.Send();
    });
    script.After(100, "just made", LookAreas);
    Align(script);
    script.After(2000, "two seconds later", [] {
        LookAreas();
        CheckEntities("with the areas");
        Trace("of newer visuals: %u, %u shown", OfAreas(false), OfAreas(true));
        s_plain.SetFloat(F_SCALE, 1.5f);
        Update().Values(s_plain, { F_SCALE }).Send();
    });
    script.After(100, "thrown areas", [] {
        const uint32_t now = ClockNow();
        Update update;

        for (const auto& [spell, area, low] : { std::tuple<uint32_t, Thing*, uint32_t>{ s_spellThrown, &s_thrown, 5 }, { s_spellNewerThrown, &s_newerThrown, 6 } }) {
            if (spell) {
                *area = Area(low, spell, 12.0f, low == 5 ? 2.0f : -2.0f, now);
                const float place[3] = { area->place.x, area->place.y, area->place.z };
                SendGoAt(s_caster.guid, static_cast<uint8_t>(low), spell, {}, {}, place, now);
                update.Create(*area);
            }
        }

        if (update.Count()) {
            update.Send();
        }
    });
    script.After(60, "while they fly", LookAreas);
    script.After(5000, "they landed", [] {
        LookAreas();
        Trace("of newer visuals: %u, %u shown", OfAreas(false), OfAreas(true));
        std::vector<uint64_t> gone = { s_plain.guid, s_rain.guid, s_carried.guid };

        if (s_newer.guid) {
            gone.push_back(s_newer.guid);
        }

        Update().OutOfRange(gone).Send();
    });
    script.After(500, "they are out of range", [] {
        LookAreas();
        TraceOutOfRange(ID_DYNAMICOBJECT);
        CheckEntities("with areas out of range");
        Update update;
        update.Create(s_plain).Create(s_rain).Create(s_carried);

        if (s_newer.guid) {
            update.Create(s_newer);
        }

        update.Send();
    });
    Align(script);
    script.After(0, "they came back", LookAreas);

    // ---- Who cast them goes, then the areas.
    script.After(100, "their caster is destroyed", [] { SendDestroy(s_caster.guid, false); });
    script.After(500, "the areas stay", [] {
        LookAreas();

        for (const Thing* area : { &s_plain, &s_rain, &s_thrown, &s_newerThrown }) {
            if (area->guid) {
                SendDestroy(area->guid, false);
            }
        }
    });
    script.After(100, "the areas are destroyed", LookAreas);
    script.After(6000, "what plays its end is over", LookAreas);

    // ---- A place the character looks from.
    script.After(100, "a place to look from", [] {
        s_focus = Area(7, s_spellPlain, 20.0f, 0.0f, ClockNow());
        s_focus.SetGuid(OBJECT_END + CGDynamicObjectData::DYNAMICOBJECT_CASTER, g_server.player.guid).SetBytes(OBJECT_END + CGDynamicObjectData::DYNAMICOBJECT_BYTES, 2, 0, 0, 0);
        g_server.player.SetGuid(F_PLAYER_FARSIGHT, s_focus.guid);
        Update().Values(g_server.player, { F_PLAYER_FARSIGHT, static_cast<uint16_t>(F_PLAYER_FARSIGHT + 1) }).Create(s_focus).Send();
    });
    Align(script);
    script.After(500, "the character looks from there", [] {
        Look("focus", s_focus.guid);
        Drain();
        g_server.player.SetGuid(F_PLAYER_FARSIGHT, 0);
        Update().Values(g_server.player, { F_PLAYER_FARSIGHT, static_cast<uint16_t>(F_PLAYER_FARSIGHT + 1) }).Send();
        SendDestroy(s_focus.guid, false);
    });
    script.After(3000, "the character looks from itself again", [] {
        Look("focus", s_focus.guid);
        Drain();
    });
}

static bool Present() {
    return InWorld() && HasObject(g_server.player.guid);
}

static void SceneCorpses(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);
    script.After(1000, "the scene listens", Listen);
    StepsCorpses(script);
    StepsAreas(script);

    // ---- The character leaves among them and comes back.
    script.After(100, "the character leaves with corpses and areas around", [] {
        CheckEntities("before the character leaves");
        LookCorpses();
        LookAreas();
        // How long the world takes to load a second time is not the same in two runs, and the client writes its clock
        // in these two.
        LinkTraceWithoutBytes(CMSG_TIME_SYNC_RESPONSE);
        LinkTraceWithoutBytes(MSG_MOVE_FALL_LAND);
    });
    StepsLogout(script);
    script.After(500, "the character comes back", [] {
        CheckNothingLeft();
        RunLua("SelectCharacter(1) EnterWorld()");
    });
    script.When("the character is in the world", Present, 300000, [] {
        s_plain = Thing();
        s_rain = Thing();
        s_thrown = Thing();
        s_newerThrown = Thing();
        s_focus = Thing();
        Listen();
        Update().Create(s_lift).Create(s_caster).Create(s_own).Create(s_bones).Create(s_enemy).Send();
    });
    script.After(500, "a corpse and areas on the lift and beside", [] {
        Update update;
        update.Create(s_rider).Create(s_carried);

        if (s_newer.guid) {
            update.Create(s_newer);
        }

        update.Send();
    });
    Align(script);
    script.After(2000, "they are there again", [] {
        CheckEntities("in the world again");
        LookCorpses();
        LookAreas();
        Drain();
        SendDestroy(s_lift.guid, false);
    });
    script.After(500, "the lift went from under them", [] {
        Look("rider", s_rider.guid);
        Look("carried", s_carried.guid);
        SendDestroy(s_rider.guid, false);
        SendDestroy(s_carried.guid, false);
    });
    script.After(500, "they went too", [] {
        Look("rider", s_rider.guid);
        Look("carried", s_carried.guid);
        CheckEntities("before the end");
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_corpses("corpses", "corpses and areas of spells: near, far, on a lift, under the mouse, changed, out of range and back, destroyed", SceneCorpses);
