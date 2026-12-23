#include "tools/scripted-world/ScriptedWorld.h"

#include <cmath>
#include "engine/storm/storm.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/objects/Types.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include "game/network/Types.h"
#include "tools/scripted-world/Fields.h"

// The messages of the server. Each layout is the one its handler in the client reads; the handler is named.

Out& Out::Str(const char* text) {
    return this->Raw(text, strlen(text) + 1);
}

Out& Out::Raw(const void* data, size_t size) {
    const uint8_t* raw = static_cast<const uint8_t*>(data);
    this->bytes.insert(this->bytes.end(), raw, raw + size);
    return *this;
}

// operator>>(CDataStore&, SmartGUID&): a mask byte, then the bytes of the GUID that are not zero.
Out& Out::Packed(uint64_t guid) {
    size_t maskAt = this->bytes.size();
    this->bytes.push_back(0);

    for (uint32_t i = 0; i < 8; i++) {
        uint8_t byte = static_cast<uint8_t>(guid >> (8 * i));

        if (byte) {
            this->bytes[maskAt] |= 1 << i;
            this->bytes.push_back(byte);
        }
    }

    return *this;
}

void Out::Send(uint16_t opcode) const {
    LinkDeliver(opcode, this->bytes.data(), static_cast<uint32_t>(this->bytes.size()));
}

uint64_t In::Packed() {
    uint8_t mask = this->Get<uint8_t>();
    uint64_t guid = 0;

    for (uint32_t i = 0; i < 8; i++) {
        if (mask & (1 << i)) {
            guid |= static_cast<uint64_t>(this->Get<uint8_t>()) << (8 * i);
        }
    }

    return guid;
}

std::string In::Str() {
    std::string text;

    while (this->read < this->size && this->data[this->read]) {
        text += static_cast<char>(this->data[this->read++]);
    }

    this->read++;
    return text;
}

// ---- Objects

Thing& Thing::Set(uint16_t field, uint32_t value) {
    this->fields[field] = value;
    return *this;
}

Thing& Thing::SetFloat(uint16_t field, float value) {
    uint32_t raw;
    memcpy(&raw, &value, sizeof(raw));
    return this->Set(field, raw);
}

Thing& Thing::SetGuid(uint16_t field, uint64_t value) {
    this->Set(field, static_cast<uint32_t>(value));
    return this->Set(field + 1, static_cast<uint32_t>(value >> 32));
}

Thing& Thing::SetBytes(uint16_t field, uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
    return this->Set(field, a | (b << 8) | (c << 16) | (d << 24));
}

uint32_t Thing::Get(uint16_t field) const {
    auto found = this->fields.find(field);
    return found == this->fields.end() ? 0 : found->second;
}

// ExtractDirtyMasks, then one word for each bit set: the count of mask words, the masks, the values in field order.
static void PutValues(Out& out, const std::map<uint16_t, uint32_t>& fields) {
    uint32_t blocks = fields.empty() ? 0 : fields.rbegin()->first / 32 + 1;
    std::vector<uint32_t> masks(blocks, 0);

    for (const auto& field : fields) {
        masks[field.first / 32] |= 1u << (field.first % 32);
    }

    out.U8(static_cast<uint8_t>(blocks));

    for (uint32_t mask : masks) {
        out.U32(mask);
    }

    for (const auto& field : fields) {
        out.U32(field.second);
    }
}

// operator>>(CDataStore&, CMovementStatus&).
static void PutMovementStatus(Out& out, uint32_t moveFlags, const Place& place) {
    if (place.transport) {
        moveFlags |= MOVEMENTFLAG_ONTRANSPORT;
    }

    out.U32(moveFlags).U16(0).U32(ClockNow());
    out.F32(place.x).F32(place.y).F32(place.z).F32(place.facing);

    if (place.transport) {
        out.Packed(place.transport);
        out.F32(place.tx).F32(place.ty).F32(place.tz).F32(place.tfacing);
        out.U32(ClockNow()).U8(static_cast<uint8_t>(place.seat));
    }

    out.U32(0); // fall time
}

// CClientObjCreate::Get.
static void PutCreate(Out& out, const Thing& thing) {
    uint16_t flags = thing.extraFlags;
    bool living = thing.typeId == ID_UNIT || thing.typeId == ID_PLAYER;

    if (living) {
        flags |= OBJECT_UPDATE_FLAGS::UPDATEFLAG_LIVING | OBJECT_UPDATE_FLAGS::UPDATEFLAG_STATIONARY_POSITION;
    } else if (thing.typeId == ID_GAMEOBJECT || thing.typeId == ID_DYNAMICOBJECT || thing.typeId == ID_CORPSE) {
        flags |= OBJECT_UPDATE_FLAGS::UPDATEFLAG_LOWGUID | OBJECT_UPDATE_FLAGS::UPDATEFLAG_STATIONARY_POSITION | OBJECT_UPDATE_FLAGS::UPDATEFLAG_POSITION;

        if (thing.typeId == ID_GAMEOBJECT) {
            flags |= OBJECT_UPDATE_FLAGS::UPDATEFLAG_ROTATION;
        }
    }

    if (thing.self) {
        flags |= OBJECT_UPDATE_FLAGS::UPDATEFLAG_SELF;
    }

    out.U16(flags);

    if (flags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_LIVING) {
        PutMovementStatus(out, 0, thing.place);
        // CClientMoveUpdate: walk, run, run back, swim, swim back, flight, flight back, turn rate, pitch rate.
        out.F32(2.5f).F32(7.0f).F32(4.5f).F32(4.722222f).F32(2.5f).F32(7.0f).F32(4.5f).F32(3.141594f).F32(3.141594f);
    } else if (flags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_POSITION) {
        out.Packed(thing.place.transport);
        out.F32(thing.place.x).F32(thing.place.y).F32(thing.place.z);

        if (thing.place.transport) {
            out.F32(thing.place.tx).F32(thing.place.ty).F32(thing.place.tz);
        } else {
            out.F32(thing.place.x).F32(thing.place.y).F32(thing.place.z);
        }

        out.F32(thing.place.facing).F32(thing.place.tfacing);
    } else if (flags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_STATIONARY_POSITION) {
        out.F32(thing.place.x).F32(thing.place.y).F32(thing.place.z).F32(thing.place.facing);
    }

    if (flags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_UNKNOWN) {
        out.U32(0);
    }

    if (flags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_LOWGUID) {
        out.U32(static_cast<uint32_t>(thing.guid));
    }

    if (flags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_HAS_TARGET) {
        out.Packed(0);
    }

    if (flags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_TRANSPORT) {
        out.U32(thing.transportTime);
    }

    if (flags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_VEHICLE) {
        out.U32(0).F32(0.0f);
    }

    if (flags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_ROTATION) {
        out.U64(thing.rotation);
    }
}

// The objects made by messages the client has not read yet: those written since the last frame, and those the client
// was handed at the start of this frame and reads before the next.
static std::set<uint64_t> s_createdNotRead;
static std::set<uint64_t> s_createdHanded;

void ServerFrame() {
    s_createdHanded.swap(s_createdNotRead);
    s_createdNotRead.clear();
}


// A unit or a player, by the high part of its GUID: their health is the word the tool observes in the client.
static void CountHealth(uint64_t guid, const std::map<uint16_t, uint32_t>& fields) {
    uint32_t high = static_cast<uint32_t>(guid >> 48);

    if ((high == 0xF130 || high == 0) && fields.count(F_UNIT_HEALTH)) {
        g_server.healthSent[guid]++;
    }
}

Update& Update::OutOfRange(const std::vector<uint64_t>& guids) {
    for (uint64_t guid : guids) {
        g_server.inRange.erase(guid);
    }

    if (g_server.drop == "destroy") {
        return *this;
    }

    this->outOfRange.insert(this->outOfRange.end(), guids.begin(), guids.end());
    return *this;
}

// CreateObject and PostInitObject: block type 2 or 3, the GUID, the type, the creation data, the fields.
Update& Update::Create(const Thing& thing, bool again) {
    g_server.inRange.insert(thing.guid);
    this->created.push_back(thing.guid);

    // The client fills an object it still holds, in range or kept aside, as it does for new values, and calls the
    // observers; a new object is made without them. One made by a message the client has not read yet will be held.
    if (HasObject(thing.guid) || InLazyList(thing.guid) || s_createdNotRead.count(thing.guid) || s_createdHanded.count(thing.guid)) {
        CountHealth(thing.guid, thing.fields);
    }

    s_createdNotRead.insert(thing.guid);
    this->blocks.U8(again ? 3 : 2).Packed(thing.guid).U8(thing.typeId);
    PutCreate(this->blocks, thing);
    PutValues(this->blocks, thing.fields);
    this->count++;
    return *this;
}

// PartialUpdateFromFullUpdate and CallMirrorHandlers: block type 0, the GUID, the fields.
Update& Update::Values(uint64_t guid, const std::map<uint16_t, uint32_t>& fields) {
    if (g_server.drop == "values") {
        return *this;
    }

    CountHealth(guid, fields);
    this->blocks.U8(0).Packed(guid);
    PutValues(this->blocks, fields);
    this->count++;
    return *this;
}

Update& Update::Values(const Thing& thing, std::initializer_list<uint16_t> fields) {
    std::map<uint16_t, uint32_t> values;

    for (uint16_t field : fields) {
        values[field] = thing.Get(field);
    }

    return this->Values(thing.guid, values);
}

Update& Update::Block(const Out& block) {
    this->blocks.Raw(block.bytes.data(), block.bytes.size());
    this->count++;
    return *this;
}

// Packet_SMSG_UPDATE_OBJECT: the count of blocks, then the blocks; the block of objects out of range (type 4, a count,
// the GUIDs) is only looked for in the first place. Packet_SMSG_COMPRESSED_UPDATE_OBJECT: the size, then the same
// message deflated.
void Update::SendBlocks(bool compressed) const {
    // Nothing left to say (-drop took it all): a message without a block is not one a server sends.
    if (!this->Count()) {
        return;
    }

    Out out;
    out.U32(this->Count());

    if (!this->outOfRange.empty()) {
        out.U8(4).U32(static_cast<uint32_t>(this->outOfRange.size()));

        for (uint64_t guid : this->outOfRange) {
            out.Packed(guid);
        }
    }

    out.Raw(this->blocks.bytes.data(), this->blocks.bytes.size());

    if (!compressed) {
        out.Send(SMSG_UPDATE_OBJECT);
        return;
    }

    uint32_t size = static_cast<uint32_t>(out.bytes.size());
    uint32_t packedSize = size + size / 8 + 64;
    std::vector<uint8_t> packed(packedSize);
    zlib_compress(packed.data(), &packedSize, out.bytes.data(), size, 1);

    Out message;
    message.U32(size).Raw(packed.data(), packedSize);
    message.Send(SMSG_COMPRESSED_UPDATE_OBJECT);
}

// An object that is made again gets its auras again, as a server does.

void Update::Send(bool compressed) const {
    this->SendBlocks(compressed);

    for (uint64_t guid : this->created) {
        auto found = g_server.auras.find(guid);

        if (found == g_server.auras.end() || found->second.empty()) {
            continue;
        }

        std::vector<AuraSlot> auras;

        for (const auto& slot : found->second) {
            auras.push_back(slot.second);
        }

        SendAuras(guid, auras, true);
    }
}

void ServerForgetAuras() {
    g_server.auras.clear();
}

// Packet_SMSG_DESTROY_OBJECT.
void SendDestroy(uint64_t guid, bool death) {
    g_server.inRange.erase(guid);
    g_server.auras.erase(guid);

    if (g_server.drop == "destroy") {
        return;
    }

    Out out;
    out.U64(guid).U8(death ? 1 : 0);
    out.Send(SMSG_DESTROY_OBJECT);
}

// CGUnit_C::HandleMonsterMovePacket and OnMonsterMove: the GUID, a byte, the start, the spline id, the facing type (0:
// none), the spline flags (0: a run on the ground, straight lines), the time, the count of points, the end.
void SendMonsterMove(const Thing& unit, float fromX, float fromY, float fromZ, float x, float y, float z, uint32_t durationMs, uint32_t splineId) {
    if (g_server.drop == "moves") {
        return;
    }

    Out out;
    out.Packed(unit.guid).U8(0);
    out.F32(fromX).F32(fromY).F32(fromZ);
    out.U32(splineId).U8(0).U32(0).U32(durationMs).U32(1);
    out.F32(x).F32(y).F32(z);
    out.Send(SMSG_ON_MONSTER_MOVE);
}

// CGUnit_C::HandleMovementPacket and OnMoveEvent: the GUID, then a movement status.
void SendPlayerMove(uint16_t opcode, const Thing& player, uint32_t moveFlags, float x, float y, float z, float facing) {
    if (g_server.drop == "moves") {
        return;
    }

    Place place = player.place;
    place.x = x;
    place.y = y;
    place.z = z;
    place.facing = facing;

    Out out;
    out.Packed(player.guid);
    PutMovementStatus(out, moveFlags, place);
    out.Send(opcode);
}

// Packet_AuraUpdate and AuraData::Unpack: the GUID, then for each slot the slot, the spell (0: the slot is empty), the
// flags, the level, the stacks, the caster unless the flags say it is the unit, the duration and what is left of it when
// the flags say it has one.
void SendAuras(uint64_t unit, const std::vector<AuraSlot>& auras, bool all) {
    std::map<uint8_t, AuraSlot>& known = g_server.auras[unit];

    if (all) {
        known.clear();
    }

    for (const AuraSlot& aura : auras) {
        if (aura.spell) {
            known[aura.slot] = aura;
        } else {
            known.erase(aura.slot);
        }
    }

    if (g_server.drop == "auras") {
        return;
    }

    Out out;
    out.Packed(unit);

    for (const AuraSlot& aura : auras) {
        out.U8(aura.slot).U32(aura.spell);

        if (!aura.spell) {
            continue;
        }

        out.U8(aura.flags).U8(aura.level).U8(aura.stacks);

        if (!(aura.flags & AURA_FLAG_SELF_CAST)) {
            out.Packed(aura.caster);
        }

        if (aura.flags & AURA_FLAG_HAS_DURATION) {
            out.U32(aura.durationMs).U32(aura.durationMs);
        }
    }

    out.Send(all ? SMSG_AURA_UPDATE_ALL : SMSG_AURA_UPDATE);
}
