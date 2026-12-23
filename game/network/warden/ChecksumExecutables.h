#pragma once

#include <cstdint>

void ChecksumExecutables(const uint8_t* challenge, uint32_t challengeLength, uint8_t* checksum);
