// The quads of the particles, made of the records of their emitter. After Tables.hlsli.
//
// The game makes these vertices on the processor. The same is computed in the same order here, and what varies from one particle
// to the next comes from the game's own generator of random numbers: a particle looks the same with both.

/// The 16 bit numbers of the curves, and the seed of a life, are in this unit.
static const float FIXED_UNIT = 0.000030518509;
static const float SMALLEST_LENGTH = 0.00000023841858;
/// A tail that is shorter than this in the picture, squared, is drawn as a head.
static const float SHORTEST_TAIL = 0.00077160494;
static const float SHORTEST_LIFE = 0.001;
static const float SMALLEST_SIZE = 0.0001;

struct ParticleCorner {
    /// In the space of the view.
    float3 position;
    /// That of the particle itself, the same for all of its corners.
    float3 middle;
    float4 color;
    float2 texcoord;
};

// --- The game's random numbers

static const uint RANDOM_WORDS[64] = {
    0x9927148E, 0x08C7AAFD, 0x1F3EE6D5, 0xDA55BBF6, 0x6A4AA075, 0xFF97BDE8, 0x9FBC9BDE, 0x46A18A81,
    0x63E30B6E, 0x5D6C7A76, 0xCA69D388, 0x25B947C3, 0x3FA2AB83, 0xBA7C41A6, 0x0195ACE5, 0xC109CF7E,
    0x717062D9, 0x0205DB8D, 0x54EF8724, 0x3037D4C6, 0x7BCB1BD0, 0xECD8E4B8, 0xDCADCE49, 0xC494A913,
    0x0DAE398F, 0x0EDD5218, 0x85F5FA78, 0x6DAFD258, 0x3B53B2A4, 0xBE50A551, 0x11F42DFC, 0xF1169848,
    0x663DDF86, 0x2F2E445E, 0x176B0736, 0xB64C298B, 0xE75F89E2, 0xE121A7CD, 0xED65C94D, 0x239CEEFE,
    0x04B77D33, 0x402A9A9E, 0xF35B10B3, 0x921C7782, 0x571E4E20, 0x8C067222, 0xFB732C67, 0xBF0AC259,
    0x0CF95C79, 0x68121A28, 0x42193474, 0xF884C0B1, 0x9D15F038, 0x6F3AF260, 0x91EB90B4, 0x61357F1D,
    0x5603325A, 0x932BC5A3, 0x434B0F80, 0x3CE0A8F7, 0x2664D196, 0x4FCC45D7, 0xB5E9B0C8, 0xEA31D600,
};

/// Four places go round the start of the table, each in a circle and with a step of its own.
static const uint4 RANDOM_CIRCLES = uint4(61, 59, 53, 47);
static const uint4 RANDOM_STEPS = uint4(7, 6, 3, 1);

struct RandomNumbers {
    uint4 places;
    uint sum;
};

RandomNumbers SeedRandom(uint seed) {
    RandomNumbers numbers;
    numbers.places = seed % RANDOM_CIRCLES;
    numbers.sum = seed;
    return numbers;
}

uint RotateLeft(uint value, uint bits) {
    return (value << bits) | (value >> (32 - bits));
}

uint NextRandom(inout RandomNumbers numbers) {
    const uint4 places = (numbers.places + RANDOM_CIRCLES - RANDOM_STEPS) % RANDOM_CIRCLES;
    numbers.places = places;
    numbers.sum += RotateLeft(RANDOM_WORDS[places.w], 1) ^ RotateLeft(RANDOM_WORDS[places.z], 2) ^ RotateLeft(RANDOM_WORDS[places.y], 3) ^ RANDOM_WORDS[places.x];
    return numbers.sum;
}

/// From -1 to 1.
float NextSignedRandom(inout RandomNumbers numbers) {
    const uint value = NextRandom(numbers);
    const float size = asfloat((value & 0x7FFFFF) | 0x3F800000);
    return (value >> 31) != 0 ? 2.0 - size : size - 2.0;
}

/// @param sides  under 65536: the high half of a product of 64 bits is made of two of 32
uint NextDice(inout RandomNumbers numbers, uint sides) {
    const uint value = NextRandom(numbers);
    return (sides * (value >> 16) + ((sides * (value & 0xFFFF)) >> 16)) >> 16;
}

// --- The style and its curves

ParticleStyleGpu GetParticleStyle(uint number) {
    const uint4 cells = GetStyleRow(number);
    const float4 sizes = asfloat(GetStyleRow(number + 1));
    const float4 spins = asfloat(GetStyleRow(number + 2));
    const float4 twinkle = asfloat(GetStyleRow(number + 3));
    const uint4 rest = GetStyleRow(number + 4);
    const uint4 keys = GetStyleRow(number + 5);

    ParticleStyleGpu style;
    style.flags = cells.x;
    style.columns = cells.y;
    style.cellShift = cells.z;
    style.cells = cells.w;
    style.cellSize = sizes.xy;
    style.sizeVariation = sizes.zw;
    style.spin = spins.xy;
    style.spinRate = spins.zw;
    style.twinkleRate = twinkle.x;
    style.twinkleOn = twinkle.y;
    style.twinkleBase = twinkle.z;
    style.twinkleSpan = twinkle.w;
    style.tailLength = asfloat(rest.x);
    style.lifeVariation = asfloat(rest.y);
    style.midTime = asfloat(rest.z);
    style.tailKeys = rest.w;
    style.colorKeys = keys.x;
    style.alphaKeys = keys.y;
    style.sizeKeys = keys.z;
    style.headKeys = keys.w;
    return style;
}

bool HasStyle(ParticleStyleGpu style, uint flag) {
    return (style.flags & flag) != 0;
}

float GetKeyTime(uint row) {
    return asfloat(GetStyleRow(row).x);
}

/// Two keys of a curve, and how far an age is from the first to the second.
struct KeyPair {
    float3 from;
    float3 to;
    float blend;
};

/// The key before an age, among four or more: found as the game does, which matters for two keys at one time.
uint FindKey(uint first, uint count, float time) {
    uint low = 0;
    uint high = count - 1;

    while (low < high) {
        const uint middle = (low + high) >> 1;

        if (GetKeyTime(first + middle) * FIXED_UNIT <= time) {
            low = middle + 1;

            if (low >= count - 1 || GetKeyTime(first + low) * FIXED_UNIT > time) {
                return middle;
            }
        } else {
            high = max(middle, 1) - 1;
        }
    }

    return min(low, count - 2);
}

/// How far a time is from one to another. Two that are one leave nothing between them: the second has been reached.
float GetShare(float time, float from, float to) {
    return to > from ? (time - from) / (to - from) : 1.0;
}

/// @param number  of the style
/// @param keys  as the style names those of a curve; there has to be one
KeyPair GetKeys(uint number, uint keys, float time) {
    const uint first = number + (keys & 0xFFFF);
    const uint count = keys >> 16;
    KeyPair pair;

    if (count == 1) {
        pair.from = asfloat(GetStyleRow(first)).yzw;
        pair.to = pair.from;
        pair.blend = 0.0;
        return pair;
    }

    uint key = 0;

    if (count == 3) {
        key = time >= GetKeyTime(first + 1) * FIXED_UNIT ? 1 : 0;
    } else if (count > 3) {
        key = FindKey(first, count, time);
    }

    const float4 from = asfloat(GetStyleRow(first + key));
    const float4 to = asfloat(GetStyleRow(first + key + 1));
    pair.from = from.yzw;
    pair.to = to.yzw;

    // With two or three keys the game takes the first for a birth and the last for a death, whatever their times.
    if (count == 2) {
        pair.blend = time;
    } else if (count == 3) {
        const float middle = (key != 0 ? from.x : to.x) * FIXED_UNIT;
        pair.blend = key != 0 ? GetShare(time, middle, 1.0) : time / middle;
    } else {
        // A product of the difference, as the game has it, and not a difference of products.
        pair.blend = to.x > from.x ? (time - from.x * FIXED_UNIT) / (FIXED_UNIT * (to.x - from.x)) : 1.0;
    }

    return pair;
}

float3 Blend(KeyPair pair) {
    precise const float3 value = (pair.to - pair.from) * pair.blend + pair.from;
    return value;
}

/// The nearest whole number, of which 8 bits are kept, as on the processor.
float ToByte(float value) {
    return float(uint(int(round(value))) & 0xFF);
}

/// What the curves give at an age.
struct ParticleLook {
    /// Whole numbers from 0 to 255.
    float4 color;
    float2 size;
    int headCell;
    int tailCell;
};

/// The curves of most particles: three keys at most, at the same ages for all the curves, and of whole numbers.
ParticleLook GetShortLook(uint number, ParticleStyleGpu style, float alphaScale, float time) {
    const bool second = time >= style.midTime;
    const float blend = second ? GetShare(time, style.midTime, 1.0) : time / style.midTime;
    const uint row = number + (style.colorKeys & 0xFFFF) + (second ? GXVK_SHORT_KEY_ROWS : 0);
    const float4 color = asfloat(GetStyleRow(row));
    const float4 colorChange = asfloat(GetStyleRow(row + 1));
    const float4 sizeHead = asfloat(GetStyleRow(row + 2));
    const float4 tail = asfloat(GetStyleRow(row + 3));
    precise const float4 blended = colorChange * blend + color;
    precise const float3 others = float3(sizeHead.yw, tail.y) * blend + float3(sizeHead.xz, tail.x);

    ParticleLook look;
    look.color = float4(ToByte(blended.r), ToByte(blended.g), ToByte(blended.b), ToByte(blended.a * alphaScale));
    look.size = others.xx;
    look.headCell = int(round(others.y));
    look.tailCell = int(round(others.z));
    return look;
}

/// All the others: as many keys as the file has, and for each particle a size and a cell of its own.
ParticleLook GetLongLook(uint number, ParticleStyleGpu style, float alphaScale, float time, uint seed) {
    RandomNumbers random = SeedRandom(seed);
    const float3 color = Blend(GetKeys(number, style.colorKeys, time));
    const KeyPair alphaKeys = GetKeys(number, style.alphaKeys, time);
    precise const float alpha = alphaKeys.blend * (FIXED_UNIT * alphaKeys.to.x - alphaKeys.from.x * FIXED_UNIT) + alphaKeys.from.x * FIXED_UNIT;

    ParticleLook look;
    look.color = float4(ToByte(color.r), ToByte(color.g), ToByte(color.b), ToByte(alpha * alphaScale * 255.0));
    look.size = Blend(GetKeys(number, style.sizeKeys, time)).xy;
    look.headCell = 0;
    look.tailCell = 0;

    if (style.headKeys != 0) {
        look.headCell = int(round(Blend(GetKeys(number, style.headKeys, time)).x));
    } else if (HasStyle(style, GXVK_STYLE_RANDOM_CELL)) {
        look.headCell = int(NextDice(random, style.cells));
    }

    if (style.tailKeys != 0) {
        look.tailCell = int(round(Blend(GetKeys(number, style.tailKeys, time)).x));
    }

    // The number of the height is drawn before that of the width.
    float2 variation = NextSignedRandom(random);
    float2 most = style.sizeVariation.x;

    if (HasStyle(style, GXVK_STYLE_SIZES_APART)) {
        variation.x = NextSignedRandom(random);
        most.y = style.sizeVariation.y;
    }

    look.size *= max(variation * most + 1.0, SMALLEST_SIZE);
    return look;
}

// --- The quads

float3 GetColumn(float3x4 rows, uint column) {
    return float3(rows[0][column], rows[1][column], rows[2][column]);
}

/// In the order of the processor: far from the origin of its space, a particle would move otherwise.
float3 ToViewDirection(float3x4 toView, float3 direction) {
    precise const float3 turned = GetColumn(toView, 2) * direction.z + GetColumn(toView, 1) * direction.y + GetColumn(toView, 0) * direction.x;
    return turned;
}

float3 ToViewPosition(float3x4 toView, float3 position) {
    precise const float3 moved = ToViewDirection(toView, position) + GetColumn(toView, 3);
    return moved;
}

/// Those of the language may be off by a two thousandth, which shows on a large quad, and promise nothing for a large angle.
float2 GetSineCosine(float angle) {
    // The whole quarters of a turn are taken away in three parts, for what is left to be exact.
    const float quarters = round(angle * 0.63661977);
    precise const float rest = ((angle - quarters * 1.5703125) - quarters * 0.0004837512969970703125) - quarters * 0.0000000754978995489188;
    const float squared = rest * rest;
    const float sine = rest + rest * squared * (-0.16666654611 + squared * (0.0083321608736 + squared * -0.00019515295891));
    const float cosine = 1.0 - 0.5 * squared + squared * squared * (0.041666645683 + squared * (-0.0013887316255 + squared * 0.00002443315711));

    switch (uint(int(quarters)) & 3) {
        case 0: return float2(sine, cosine);
        case 1: return float2(cosine, -sine);
        case 2: return float2(-sine, -cosine);
        default: return float2(-cosine, sine);
    }
}

float GetSpinAngle(ParticleStyleGpu style, float age, uint seed) {
    RandomNumbers random = SeedRandom(seed);
    precise float spin = style.spin.x;
    precise float spinRate = style.spinRate.x;

    if (style.spin.y != 0.0) {
        spin += NextSignedRandom(random) * style.spin.y;
    }

    if (style.spinRate.y != 0.0) {
        spinRate += NextSignedRandom(random) * style.spinRate.y;
    }

    precise const float angle = age * spinRate + spin;
    return HasStyle(style, GXVK_STYLE_SPINS_BOTH_WAYS) && (seed & 1) != 0 ? -angle : angle;
}

/// @param axis  of length 1
float3 TurnAround(float3 axis, float angle, float3 vector) {
    const float2 sineCosine = GetSineCosine(angle);
    return vector * sineCosine.y + cross(axis, vector) * sineCosine.x + axis * (dot(axis, vector) * (1.0 - sineCosine.y));
}

/// From the middle of a particle to a corner of its head.
/// @param corner  -1 or 1 on each axis
float3 GetHeadCorner(ParticleEmitterGpu emitter, ParticleStyleGpu style, ParticleGpu particle, float2 size, float2 corner) {
    if (HasStyle(style, GXVK_STYLE_ALONG_VELOCITY) && dot(particle.velocity, particle.velocity) > SMALLEST_LENGTH) {
        const float3 direction = ToViewDirection(emitter.toView, -particle.velocity);
        const float flatSquared = dot(direction.xy, direction.xy);

        // Straight to the eye or away from it, nothing shows.
        if (flatSquared <= SMALLEST_LENGTH) {
            return float3(0.0, 0.0, 0.0);
        }

        const float flatLength = sqrt(flatSquared);
        const float2 axis = direction.xy / flatLength;
        const float2 offset = corner * size * float2(flatLength / sqrt(dot(direction, direction)), 1.0);
        return float3(offset.x * axis.x - offset.y * axis.y, offset.x * axis.y + offset.y * axis.x, 0.0);
    }

    float3 offset = float3(corner * size, 0.0);
    // The game turns the tilted ones the other way.
    float3 axis = float3(0.0, 0.0, 1.0);

    if (HasStyle(style, GXVK_STYLE_TILTED)) {
        offset = (GetColumn(emitter.toView, 0) * offset.x + GetColumn(emitter.toView, 1) * offset.y) * emitter.planeScale;
        axis = GetColumn(emitter.toView, 2) * -emitter.planeScale;
        // A bone may be scaled to nothing: there is no direction then, and no quad either.
        const float squared = dot(axis, axis);
        axis = squared > SMALLEST_LENGTH ? axis / sqrt(squared) : axis;
    }

    return HasStyle(style, GXVK_STYLE_SPINS) ? TurnAround(axis, GetSpinAngle(style, particle.age, particle.seeds >> 16), offset) : offset;
}

/// From the middle of a particle to a corner of its tail, which goes from there to where the particle comes from.
float3 GetTailCorner(ParticleEmitterGpu emitter, ParticleStyleGpu style, ParticleGpu particle, float2 size, float2 corner) {
    const float length = HasStyle(style, GXVK_STYLE_YOUNG_TAIL_SHORT) ? min(style.tailLength, particle.age) : style.tailLength;
    const float3 tail = ToViewDirection(emitter.toView, -particle.velocity) * length;
    const float flatSquared = dot(tail.xy, tail.xy);

    if (flatSquared < SHORTEST_TAIL) {
        return float3(corner * size, 0.0);
    }

    const float2 side = tail.xy * (size / sqrt(flatSquared)) * corner.y;
    return float3(-side.y, side.x, 0.0) + (corner.x > 0.0 ? tail : float3(0.0, 0.0, 0.0));
}

/// @param vertex  4 a quad, from the first quad of the emitter on
ParticleCorner GetParticleCorner(ParticleEmitterGpu emitter, uint vertex) {
    ParticleCorner result = (ParticleCorner)0;

    // Without a style there is no curve to read, and nothing shows.
    if (emitter.style == 0) {
        return result;
    }

    const ParticleStyleGpu style = GetParticleStyle(emitter.style);
    const uint quad = vertex / 4;
    const bool both = HasStyle(style, GXVK_STYLE_HEAD) && HasStyle(style, GXVK_STYLE_TAIL);
    const bool head = both ? (quad & 1) == 0 : HasStyle(style, GXVK_STYLE_HEAD);
    const ParticleGpu particle = GetParticle(emitter.firstParticle + (both ? quad / 2 : quad));
    const uint seed = particle.seeds >> 16;
    float twinkle = 0.0;

    if (HasStyle(style, GXVK_STYLE_TWINKLES)) {
        const uint place = ((uint(int(round(style.twinkleRate * particle.age))) & 0xFF) + seed) % (GXVK_TWINKLE_ROWS * 4);
        twinkle = asfloat(GetStyleRow(emitter.style + GXVK_STYLE_ROWS + place / 4)[place % 4]);
    }

    result.position = ToViewPosition(emitter.toView, particle.position);
    result.middle = result.position;

    // Hidden: a quad without a surface.
    if (style.twinkleOn < 1.0 && style.twinkleOn < twinkle) {
        return result;
    }

    const int lifeSeed = int(particle.seeds << 16) >> 16;
    precise const float life = max(float(lifeSeed) * style.lifeVariation * FIXED_UNIT + emitter.life, SHORTEST_LIFE);
    const float time = particle.age / life;
    ParticleLook look;

    if (HasStyle(style, GXVK_STYLE_SHORT_CURVES)) {
        look = GetShortLook(emitter.style, style, emitter.alphaScale, time);
    } else {
        look = GetLongLook(emitter.style, style, emitter.alphaScale, time, seed);
    }

    const float2 size = look.size * (twinkle * style.twinkleSpan + style.twinkleBase) * emitter.sizeScale;
    // The first corner is up on the left, the second under it.
    const float2 texel = float2((vertex >> 1) & 1, vertex & 1);
    const float2 corner = float2(texel.x * 2.0 - 1.0, 1.0 - texel.y * 2.0);
    const int cell = head ? look.headCell : look.tailCell;
    result.position += head ? GetHeadCorner(emitter, style, particle, size, corner) : GetTailCorner(emitter, style, particle, size, corner);
    result.color = look.color / 255.0;
    result.texcoord = (float2(cell & int(style.columns - 1), cell >> int(style.cellShift)) + texel) * style.cellSize;
    return result;
}
