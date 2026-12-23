#pragma once

#include <cstdint>

uint32_t OsTlsAlloc();
void OsTlsFree(uint32_t index);
void* OsTlsGetValue(uint32_t index);
int32_t OsTlsSetValue(uint32_t index, void* value);
