#include "game/network/battlenet/bsn/Protocol.h"

uint32_t BSN::Protocol::Meta::PeekHeaderEnum(const Protocol* protocol, uint32_t typeId) {
    return *protocol->TypeInfo(typeId) & BSN::META_HEADER_TYPE_MASK;
}

BSN::Protocol::Meta::Base::Base(const Protocol* protocol, uint32_t typeId) {
    this->m_protocol = protocol;
    this->m_typeId = typeId;
    this->m_typeInfo = protocol->TypeInfo(typeId);
    this->m_dumpInfo = protocol->DumpInfo(typeId);

    const void* const* codeInfo = protocol->codeInfo;
    uintptr_t index = reinterpret_cast<uintptr_t>(codeInfo[typeId + 1]);
    this->m_codeInfo = index ? &codeInfo[index] : nullptr;

    this->m_header = *this->m_typeInfo++;
}

BSN::Protocol::Meta::Array::Array(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
    BSN::Protocol::Type::Bounds::Get((this->m_header & BSN::META_HEADER_FIXED) != 0, this->m_typeInfo, this->m_bounds);
    BSN::Protocol::Type::GetTypeId(this->m_typeInfo, this->m_elementTypeId);
}

BSN::Protocol::Meta::BitArray::BitArray(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
    BSN::Protocol::Type::Bounds::Get((this->m_header & BSN::META_HEADER_FIXED) != 0, this->m_typeInfo, this->m_bounds);
}

BSN::Protocol::Meta::Blob::Blob(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
    BSN::Protocol::Type::Bounds::Get((this->m_header & BSN::META_HEADER_FIXED) != 0, this->m_typeInfo, this->m_bounds);
}

bool BSN::Protocol::Meta::Choice::GetTagField(uint64_t tag, uint32_t& field) const {
    if (!(this->m_header & BSN::META_HEADER_FIXED)) {
        uint32_t size = BSN::Protocol::Type::Int::ByteSize(this->bounds.m_intType);
        field = 0;

        if (this->count) {
            do {
                const uint8_t* cursor = &this->m_typeInfo[size * field];
                uint64_t value;
                BSN::Protocol::Type::Int::Get(this->bounds.m_intType, cursor, value);

                if (tag == value) {
                    return true;
                }
            } while (++field < this->count);
        }
    } else if (this->bounds.Contains(tag)) {
        field = static_cast<uint32_t>(tag - this->bounds.m_min);
        return true;
    }

    return false;
}

bool BSN::Protocol::Meta::Choice::GetFieldTag(uint32_t field, uint64_t& tag) const {
    if (!(this->m_header & BSN::META_HEADER_FIXED)) {
        if (field < this->count) {
            const uint8_t* cursor = &this->m_typeInfo[field * BSN::Protocol::Type::Int::ByteSize(this->bounds.m_intType)];
            BSN::Protocol::Type::Int::Get(this->bounds.m_intType, cursor, tag);
            return true;
        }
    } else {
        tag = field + this->bounds.m_min;

        if (this->bounds.Contains(tag)) {
            return true;
        }
    }

    return false;
}

bool BSN::Protocol::Meta::Choice::GetFieldTypeId(uint32_t field, uint32_t& typeId) const {
    if (field >= this->count) {
        return false;
    }

    const uint8_t* cursor;

    if (!(this->m_header & BSN::META_HEADER_FIXED)) {
        cursor = &this->m_typeInfo[this->count * BSN::Protocol::Type::Int::ByteSize(this->bounds.m_intType) + 4 * field];
    } else {
        cursor = &this->m_typeInfo[4 * field];
    }

    BSN::Protocol::Type::GetTypeId(cursor, typeId);
    return true;
}

bool BSN::Protocol::Meta::Enum::GetEnumField(uint64_t value, uint32_t& field) const {
    if (!(this->m_header & BSN::META_HEADER_FIXED)) {
        const uint8_t* cursor = this->m_typeInfo;
        field = 0;

        if (this->count) {
            do {
                uint64_t entry;
                BSN::Protocol::Type::Int::Get(this->bounds.m_intType, cursor, entry);

                if (value == entry) {
                    return true;
                }
            } while (++field < this->count);
        }
    } else if (this->bounds.Contains(value)) {
        field = static_cast<uint32_t>(value - this->bounds.m_min);
        return true;
    }

    return false;
}

BSN::Protocol::Meta::Int::Int(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
    BSN::Protocol::Type::Bounds::Get(false, this->m_typeInfo, this->bounds);
}

BSN::Protocol::Meta::AsciiString::AsciiString(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
    BSN::Protocol::Type::Bounds::Get(false, this->m_typeInfo, this->m_bounds);
}

BSN::Protocol::Meta::User::User(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
    BSN::Protocol::Type::GetTypeId(this->m_typeInfo, this->m_userTypeId);
}

BSN::Protocol::Meta::Optional::Optional(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
    BSN::Protocol::Type::GetTypeId(this->m_typeInfo, this->m_elementTypeId);
}

BSN::Protocol::Meta::Bool::Bool(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
}

BSN::Protocol::Meta::FourCC::FourCC(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
}

BSN::Protocol::Meta::Null::Null(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
}

BSN::Protocol::Meta::Real32::Real32(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
}

BSN::Protocol::Meta::Real64::Real64(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
}

BSN::Protocol::Meta::Enum::Enum(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
    BSN::Protocol::Type::Bounds::Get(false, this->m_typeInfo, this->bounds);

    if (!(this->m_header & BSN::META_HEADER_FIXED)) {
        BSN::Protocol::Type::Int::GetSize(this->m_typeInfo, this->count);
    } else {
        this->count = static_cast<uint32_t>(this->bounds.m_max) - static_cast<uint32_t>(this->bounds.m_min) + 1;
    }
}

BSN::Protocol::Meta::Choice::Choice(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
    BSN::Protocol::Type::Bounds::Get(false, this->m_typeInfo, this->bounds);

    if (!(this->m_header & BSN::META_HEADER_FIXED)) {
        BSN::Protocol::Type::Int::GetSize(this->m_typeInfo, this->count);
    } else {
        this->count = static_cast<uint32_t>(this->bounds.m_max) - static_cast<uint32_t>(this->bounds.m_min) + 1;
    }
}

BSN::Protocol::Meta::Struct::Struct(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
    BSN::Protocol::Type::Bounds::Get(false, this->m_typeInfo, this->bounds);

    if (!(this->m_header & BSN::META_HEADER_FIXED)) {
        BSN::Protocol::Type::Int::GetSize(this->m_typeInfo, this->fieldCount);
    } else {
        this->fieldCount = static_cast<uint32_t>(this->bounds.m_max) - static_cast<uint32_t>(this->bounds.m_min) + 1;
    }
}

bool BSN::Protocol::Meta::Struct::GetMember(uint32_t index, uint32_t& offset, uint32_t& typeId) const {
    if (index >= this->fieldCount) {
        return false;
    }

    offset = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this->m_codeInfo[index + 1]));

    const uint8_t* cursor;

    if (!(this->m_header & BSN::META_HEADER_FIXED)) {
        cursor = &this->m_typeInfo[4 * index + this->fieldCount * BSN::Protocol::Type::Int::ByteSize(this->bounds.m_intType)];
    } else {
        cursor = &this->m_typeInfo[4 * index];
    }

    BSN::Protocol::Type::GetTypeId(cursor, typeId);
    return true;
}

BSN::Protocol::Meta::String::String(const Protocol* protocol, uint32_t typeId) : Base(protocol, typeId) {
    BSN::Protocol::Type::Bounds::Get(false, this->m_typeInfo, this->charBounds);
    this->bounds = this->charBounds;
    this->bounds.m_bits += 2;
    this->bounds.m_max *= 4;
}

bool BSN::Protocol::Meta::String::IsValid(uint32_t length, const uint8_t* data, uint32_t& count) {
    uint32_t position = 0;
    count = 0;

    if (!length) {
        return true;
    }

    do {
        const uint8_t* sequence = &data[position];
        uint32_t index = 0;

        while (*sequence < BSN::s_utf8Sequences[index].m_ranges[0][0] || *sequence > BSN::s_utf8Sequences[index].m_ranges[0][1]) {
            if (++index >= 9) {
                return false;
            }
        }

        uint32_t sequenceLength = BSN::s_utf8Sequences[index].m_length;

        if (length - position < sequenceLength) {
            return false;
        }

        for (uint32_t i = 1; i < sequenceLength; i++) {
            if (sequence[i] < BSN::s_utf8Sequences[index].m_ranges[i][0] || sequence[i] > BSN::s_utf8Sequences[index].m_ranges[i][1]) {
                return false;
            }
        }

        position += sequenceLength;
        count++;
    } while (position < length);

    return true;
}
