#include "game/network/login/BigInteger.h"
#include <cstring>
#include "engine/storm/storm.h"

BigInteger BigIntegerFromInt(uint32_t value) {
    BigInteger num;
    SBigNew(&num);
    SBigFromUnsigned(num, value);

    return num;
}

BigInteger BigIntegerFromBytes(const void* data, uint32_t bytes) {
    BigInteger num;
    SBigNew(&num);
    SBigFromBinary(num, data, bytes);

    return num;
}

uint32_t BigIntegerToBytes(BigInteger a, uint8_t* data, uint32_t maxBytes) {
    uint32_t bytes;
    SBigToBinaryBuffer(a, data, maxBytes, &bytes);

    if (bytes < maxBytes) {
        memset(&data[bytes], 0, maxBytes - bytes);
    }

    return bytes;
}

int32_t BigIntegerCmp(BigInteger a, BigInteger b) {
    return SBigCompare(a, b);
}

int32_t BigIntegerCmpInt(BigInteger a, uint32_t value) {
    BigInteger num;
    SBigNew(&num);
    SBigFromUnsigned(num, value);

    int32_t result = SBigCompare(a, num);
    SBigDel(num);

    return result;
}

void BigIntegerAdd(BigInteger a, BigInteger b, BigInteger c) {
    SBigAdd(a, b, c);
}

void BigIntegerAddInt(BigInteger a, BigInteger b, uint32_t value) {
    BigInteger num;
    SBigNew(&num);
    SBigFromUnsigned(num, value);
    SBigAdd(a, b, num);
    SBigDel(num);
}

void BigIntegerSub(BigInteger a, BigInteger b, BigInteger c) {
    SBigSub(a, b, c);
}

void BigIntegerMul(BigInteger a, BigInteger b, BigInteger c) {
    SBigMul(a, b, c);
}

void BigIntegerMod(BigInteger a, BigInteger b, BigInteger c) {
    SBigMod(a, b, c);
}

void BigIntegerModExp(BigInteger a, BigInteger b, BigInteger c, BigInteger d) {
    SBigPowMod(a, b, c, d);
}

void BigIntegerFree(BigInteger a) {
    SBigDel(a);
}

uint32_t BigIntegerBitLen(BigInteger a) {
    uint32_t bits;
    SBigBitLen(a, &bits);

    return bits;
}
