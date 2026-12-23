#ifndef WOW_SOURCE_BATTLENET_BSN_ADAPTER_H
#define WOW_SOURCE_BATTLENET_BSN_ADAPTER_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include "engine/storm/storm.h"
#include "game/network/battlenet/bsn/Types.h"

namespace BSN {
namespace Adapter {
namespace Array {
uint32_t GetLength(const void* data);
template <uint32_t OFFSET>
const void* GetElements(const void* data);
template <uint32_t SIZE, uint32_t OFFSET, uint32_t TSIZE>
void* SetLength(void* data, uint32_t newCount);
}

namespace AsciiString {
uint32_t GetLength(const void* data);
const void* GetElements(const void* data);
template <uint32_t TCHARS>
void* SetLength(void* data, uint32_t bytes);
}

namespace Blob {
uint32_t GetLength(const void* data);
const void* GetElements(const void* data);
template <uint32_t TSIZE>
void* SetLength(void* data, uint32_t c);
}

namespace FixedBlob {
template <uint32_t N>
uint32_t GetLength(const void* data);
const void* GetElements(const void* data);
template <uint32_t N>
void* SetLength(void* data, uint32_t length);
}

namespace FixedBitArray {
template <uint32_t N>
uint32_t GetLength(const void* data);
const void* GetElements(const void* data);
template <uint32_t N>
void* SetLength(void* data, uint32_t length);
}

namespace String {
uint32_t GetSize(const void* data);
const void* GetElements(const void* data);
template <uint32_t TCHARS>
void* SetSize(void* data, uint32_t bytes);
void SetLength(void* data, uint32_t length);
}

namespace FourCC {
uint32_t GetValue(const void* data);
void SetValue(void* data, uint32_t value);
}

namespace Choice {
int32_t GetTag(const void* data);
const void* GetElement(const void* data);
void* SetTag(void* data, int32_t tag);
}

namespace Optional {
bool GetExists(const void* data);
template <uint32_t OFFSET>
const void* GetElement(const void* data);
template <uint32_t OFFSET>
void* SetExists(void* data, bool exists);
}
}
}

template <uint32_t OFFSET>
const void* BSN::Adapter::Array::GetElements(const void* data) {
    return static_cast<const uint8_t*>(data) + OFFSET;
}

// TSIZE is the array's capacity (its type's bytecode bound). 12213 asserts it at BSN/Types.h:32; the release
// drops the check, so instantiations that differ only in TSIZE fold into the per-<SIZE, OFFSET> copies above.
template <uint32_t SIZE, uint32_t OFFSET, uint32_t TSIZE>
void* BSN::Adapter::Array::SetLength(void* data, uint32_t newCount) {
    STORM_ASSERT(newCount <= TSIZE);
    uint32_t* count = static_cast<uint32_t*>(data);
    uint8_t* elements = static_cast<uint8_t*>(data) + OFFSET;

    if (newCount > *count) {
        memset(&elements[SIZE * *count], 0, SIZE * (newCount - *count));
    }

    *count = newCount;
    return elements;
}

// One body for every TCHARS in 3.3.5a (identical code folding); 12213 keeps a copy per size and asserts at
// BSN/Types.h:229.
template <uint32_t TCHARS>
void* BSN::Adapter::AsciiString::SetLength(void* data, uint32_t bytes) {
    STORM_ASSERT(bytes <= TCHARS);
    char* elements = static_cast<char*>(data) + 4;
    memset(elements, 0, bytes);
    elements[bytes] = '\0';
    *static_cast<uint32_t*>(data) = bytes;
    return elements;
}

// Folded with Choice::SetTag in 3.3.5a; 12213 asserts the capacity at BSN/Types.h:390.
template <uint32_t TSIZE>
void* BSN::Adapter::Blob::SetLength(void* data, uint32_t c) {
    STORM_ASSERT(c <= TSIZE);
    *static_cast<uint32_t*>(data) = c;
    return static_cast<uint8_t*>(data) + 4;
}

// 12213 asserts "length == c->SIZE" (BSN/Types.h:764).
template <uint32_t N>
void* BSN::Adapter::FixedBlob::SetLength(void* data, uint32_t length) {
    const BSN::FixedBlob<N>* c = static_cast<const BSN::FixedBlob<N>*>(data);
    STORM_ASSERT(length == c->SIZE);
    return data;
}

// 12213 asserts "length == c->SIZE" (BSN/Types.h:682).
template <uint32_t N>
void* BSN::Adapter::FixedBitArray::SetLength(void* data, uint32_t length) {
    const BSN::FixedBitArray<N>* c = static_cast<const BSN::FixedBitArray<N>*>(data);
    STORM_ASSERT(length == c->SIZE);
    return data;
}

// One body for every TCHARS in 3.3.5a; 12213 asserts the byte count (up to 4 per UTF-8 char) at BSN/Types.h:290.
template <uint32_t TCHARS>
void* BSN::Adapter::String::SetSize(void* data, uint32_t bytes) {
    STORM_ASSERT(bytes <= TCHARS * 4);
    char* elements = static_cast<char*>(data) + 8;
    memset(elements, 0, bytes);
    elements[bytes] = '\0';
    static_cast<uint32_t*>(data)[1] = bytes;
    static_cast<uint32_t*>(data)[0] = bytes;
    return elements;
}

template <uint32_t N>
uint32_t BSN::Adapter::FixedBlob::GetLength(const void* data) {
    return N;
}

template <uint32_t N>
uint32_t BSN::Adapter::FixedBitArray::GetLength(const void* data) {
    return N;
}

template <uint32_t OFFSET>
const void* BSN::Adapter::Optional::GetElement(const void* data) {
    return static_cast<const uint8_t*>(data) + OFFSET;
}

template <uint32_t OFFSET>
void* BSN::Adapter::Optional::SetExists(void* data, bool exists) {
    *static_cast<bool*>(data) = exists;

    if (!exists) {
        return nullptr;
    }

    return static_cast<uint8_t*>(data) + OFFSET;
}

#endif
