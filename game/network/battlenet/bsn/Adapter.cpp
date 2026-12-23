#include "game/network/battlenet/bsn/Adapter.h"

uint32_t BSN::Adapter::Array::GetLength(const void* data) {
    return *static_cast<const uint32_t*>(data);
}

uint32_t BSN::Adapter::AsciiString::GetLength(const void* data) {
    return *static_cast<const uint32_t*>(data);
}

const void* BSN::Adapter::AsciiString::GetElements(const void* data) {
    return static_cast<const uint8_t*>(data) + 4;
}

uint32_t BSN::Adapter::Blob::GetLength(const void* data) {
    return *static_cast<const uint32_t*>(data);
}

const void* BSN::Adapter::Blob::GetElements(const void* data) {
    return static_cast<const uint8_t*>(data) + 4;
}

const void* BSN::Adapter::FixedBlob::GetElements(const void* data) {
    return data;
}

const void* BSN::Adapter::FixedBitArray::GetElements(const void* data) {
    return data;
}

uint32_t BSN::Adapter::String::GetSize(const void* data) {
    return static_cast<const uint32_t*>(data)[1];
}

const void* BSN::Adapter::String::GetElements(const void* data) {
    return static_cast<const uint8_t*>(data) + 8;
}

void BSN::Adapter::String::SetLength(void* data, uint32_t length) {
    *static_cast<uint32_t*>(data) = length;
}

uint32_t BSN::Adapter::FourCC::GetValue(const void* data) {
    return *static_cast<const uint32_t*>(data);
}

void BSN::Adapter::FourCC::SetValue(void* data, uint32_t value) {
    *static_cast<uint32_t*>(data) = value;
}

int32_t BSN::Adapter::Choice::GetTag(const void* data) {
    return *static_cast<const int32_t*>(data);
}

const void* BSN::Adapter::Choice::GetElement(const void* data) {
    return static_cast<const uint8_t*>(data) + 4;
}

void* BSN::Adapter::Choice::SetTag(void* data, int32_t tag) {
    *static_cast<int32_t*>(data) = tag;
    return static_cast<uint8_t*>(data) + 4;
}

bool BSN::Adapter::Optional::GetExists(const void* data) {
    return *static_cast<const uint8_t*>(data) != 0;
}
