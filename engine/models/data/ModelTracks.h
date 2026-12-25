#pragma once

#include <type_traits>
#include "engine/models/data/ModelData.h"

/**
 * The value of a track at a time, from the keys of ModelData.h. The numbers are those the client has always made:
 * the same key for a time, the same sums in the same order.
 *
 * A caller keeps the key a track was at (`key`) from one frame to the next: the search starts there, as time mostly
 * moves a little forward. Any number is a valid start.
 */

/**
 * Where a track is read: the sequence that plays and its time, or for a track that follows a loop the time of that
 * loop. In milliseconds.
 */
struct ModelTrackTime {
    uint32_t sequence = 0;
    uint32_t time = 0;
    /// The time of each loop of the skeleton now; a track that follows a loop reads its own.
    std::span<const uint32_t> loopTimes;
    /// The keys of `sequence` when its file was read later, for the tracks of the asset the track is of; else null.
    const ModelSequenceKeys* late = nullptr;
    /// The same for the first sequence: a track without a list for `sequence` plays it.
    const ModelSequenceKeys* lateFirst = nullptr;
    /// The sequence is the one that goes out of a blend. Its curves are the same sums made in another order, as the
    /// client has always made them.
    bool outgoing = false;
};

/**
 * Finds the key at or before `time`, and how far the time is on the way to the next one.
 *
 * @param key0     in: where to start; out: the key at or before the time
 * @param key1     the key after, or key0 at the end
 * @param ratio    0 at key0, towards 1 at key1
 */
inline void ModelFindKey(std::span<const uint32_t> times, uint32_t time, uint32_t& key0, uint32_t& key1, float& ratio) {
    const uint32_t count = static_cast<uint32_t>(times.size());

    if (count <= 1) {
        key0 = 0;
        key1 = 0;
        ratio = 0.0f;
        return;
    }

    if (key0 >= count) {
        key0 = 0;
    }

    uint32_t key = key0;
    const uint32_t delta = time - times[key];

    if (delta < 500) {
        // A little later than the last time: forward from there.
        while (key < count - 1 && times[key + 1] <= time) {
            key++;
        }
    } else if (delta >= 0xFFFFFE0C) {
        // A little earlier: backward.
        while (key && times[key] > time) {
            key--;
        }
    } else {
        key = 0;

        if (time < 500) {
            while (key < count - 1 && times[key + 1] <= time) {
                key++;
            }
        } else {
            uint32_t high = count;

            while (key < high) {
                const uint32_t middle = (high + key) >> 1;

                if (time < times[middle]) {
                    // Times that do not go up can bring the middle to the first key.
                    high = middle ? middle - 1 : 0;
                } else {
                    key = middle + 1;

                    if (key >= count || time < times[key]) {
                        key = middle;
                        break;
                    }
                }
            }
        }
    }

    if (key + 1 >= count) {
        key0 = key;
        key1 = key;
        ratio = 0.0f;
    } else {
        key0 = key;
        key1 = key + 1;
        ratio = static_cast<float>(time - times[key]) / static_cast<float>(times[key + 1] - times[key]);
    }
}

/// The keys a track is read from at a time, and the time to read them at.
template <class T>
ModelKeys<T> ModelKeysAt(const ModelTrack<T>& track, const ModelTrackTime& at, uint32_t& time) {
    const size_t count = track.sequences.size();
    time = at.time;

    if (!count) {
        return {};
    }

    if (track.loop != ModelTrackBase::NO_LOOP) {
        // A track that follows a loop has one list of keys, whatever sequence plays.
        time = track.loop < at.loopTimes.size() ? at.loopTimes[track.loop] : 0;
        return track.sequences[0];
    }

    // A sequence the track has no list for plays the first one.
    const size_t list = at.sequence < count ? at.sequence : 0;

    for (const ModelSequenceKeys* const late : { at.late, at.lateFirst }) {
        if (late && late->sequence == list) {
            return late->Keys(track);
        }
    }

    return track.sequences[list];
}

namespace ModelTrackValues {

inline C3Vector Between(const C3Vector& a, const C3Vector& b, float ratio) {
    C3Vector value;
    value.x = (b.x - a.x) * ratio + a.x;
    value.y = (b.y - a.y) * ratio + a.y;
    value.z = ratio * (b.z - a.z) + a.z;
    return value;
}

inline float Between(float a, float b, float ratio) {
    return a + (b - a) * ratio;
}

inline float Unpack(ModelFixed16 value) {
    return value.value * 0.000030518509f;
}

inline C4Quaternion Unpack(const ModelPackedQuaternion& packed) {
    C4Quaternion value;
    value.x = packed.values[0] * 0.000030518044f - 1.0f;
    value.y = packed.values[1] * 0.000030518044f - 1.0f;
    value.z = packed.values[2] * 0.000030518044f - 1.0f;
    value.w = packed.values[3] * 0.000030518044f - 1.0f;
    return value;
}

/// The curve of the sequence that goes out of a blend: ModelTrackTime::outgoing.
inline C3Vector OutgoingCurve(const ModelSplineKey<C3Vector>& k0, const ModelSplineKey<C3Vector>& k1, float ratio, uint16_t interpolation) {
    const float r2 = ratio * ratio;
    const float r3 = ratio * ratio * ratio;
    C3Vector value;

    if (interpolation == ModelTrackBase::BEZIER) {
        const float b0 = ratio * ratio * 3.0f - r3 - ratio * 3.0f + 1.0f;
        const float b1 = ratio * 3.0f + 3.0f * r3 - r2 * 6.0f;
        const float b2 = ratio * ratio * 3.0f - 3.0f * r3;
        value.x = k1.value.x * r3 + k0.value.x * b0 + b1 * k0.outTan.x + b2 * k1.inTan.x;
        value.y = k1.inTan.y * b2 + k0.outTan.y * b1 + k0.value.y * b0 + k1.value.y * r3;
        value.z = r3 * k1.value.z + (b0 * k0.value.z + b1 * k0.outTan.z + b2 * k1.inTan.z);
    } else if (interpolation == ModelTrackBase::HERMITE) {
        const float r2x3 = ratio * ratio * 3.0f;
        const float h3 = ratio + r3 - 2.0f * (ratio * ratio);
        const float h4 = r3 - r2;
        const float h1 = r3 * 2.0f - r2x3 + 1.0f;
        const float h2 = r2x3 - r3 * 2.0f;
        value.x = k1.value.x * h2 + k1.inTan.x * h4 + k0.outTan.x * h3 + k0.value.x * h1;
        value.y = k0.outTan.y * h3 + k1.inTan.y * h4 + k1.value.y * h2 + k0.value.y * h1;
        value.z = h1 * k0.value.z + h2 * k1.value.z + (h4 * k1.inTan.z + h3 * k0.outTan.z);
    } else {
        value = Between(k0.value, k1.value, ratio);
    }

    return value;
}

inline C3Vector Curve(const ModelSplineKey<C3Vector>& k0, const ModelSplineKey<C3Vector>& k1, float ratio, uint16_t interpolation) {
    C3Vector value;

    if (interpolation == ModelTrackBase::BEZIER) {
        const float r2 = ratio * ratio;
        const float r3 = ratio * ratio * ratio;
        const float b0 = ratio * ratio * 3.0f - r3 - ratio * 3.0f + 1.0f;
        const float b1 = ratio * 3.0f + 3.0f * r3 - r2 * 6.0f;
        const float b2 = ratio * ratio * 3.0f - 3.0f * r3;
        value.x = k0.outTan.x * b1 + k1.value.x * r3 + k1.inTan.x * b2 + k0.value.x * b0;
        value.y = k1.inTan.y * b2 + k0.outTan.y * b1 + k0.value.y * b0 + k1.value.y * r3;
        value.z = b0 * k0.value.z + (b1 * k0.outTan.z + b2 * k1.inTan.z) + r3 * k1.value.z;
    } else if (interpolation == ModelTrackBase::HERMITE) {
        const float r2 = ratio * ratio;
        const float r2x3 = ratio * ratio * 3.0f;
        const float r3 = ratio * ratio * ratio;
        const float h3 = ratio + r3 - 2.0f * (ratio * ratio);
        const float h4 = r3 - r2;
        const float h1 = r3 * 2.0f - r2x3 + 1.0f;
        const float h2 = r2x3 - r3 * 2.0f;
        value.x = k0.outTan.x * h3 + k1.inTan.x * h4 + k1.value.x * h2 + k0.value.x * h1;
        value.y = k1.inTan.y * h4 + k0.outTan.y * h3 + k1.value.y * h2 + k0.value.y * h1;
        value.z = h1 * k0.value.z + (h2 * k1.value.z + (h3 * k0.outTan.z + h4 * k1.inTan.z));
    } else {
        value = Between(k0.value, k1.value, ratio);
    }

    return value;
}

inline float Curve(const ModelSplineKey<float>& k0, const ModelSplineKey<float>& k1, float ratio, uint16_t interpolation) {
    const float r3 = ratio * ratio * ratio;

    if (interpolation == ModelTrackBase::BEZIER) {
        return r3 * k1.value + (r3 * 3.0f - ratio * ratio * 6.0f + ratio * 3.0f) * k0.outTan + (3.0f * (ratio * ratio) - r3 * 3.0f) * k1.inTan + (3.0f * (ratio * ratio) - r3 - ratio * 3.0f + 1.0f) * k0.value;
    }

    if (interpolation == ModelTrackBase::HERMITE) {
        return (ratio + r3 - 2.0f * (ratio * ratio)) * k0.outTan + (r3 - ratio * ratio) * k1.inTan + (r3 * 2.0f - ratio * ratio * 3.0f + 1.0f) * k0.value + (ratio * ratio * 3.0f - r3 * 2.0f) * k1.value;
    }

    return Between(k0.value, k1.value, ratio);
}

// What a key is worth alone, and what two keys are worth at a ratio between them.
inline C3Vector One(const C3Vector& key) { return key; }
inline float One(float key) { return key; }
inline float One(ModelFixed16 key) { return Unpack(key); }
inline C4Quaternion One(const C4Quaternion& key) { return key; }
inline C4Quaternion One(const ModelPackedQuaternion& key) { return Unpack(key); }
inline uint8_t One(uint8_t key) { return key; }
inline uint16_t One(uint16_t key) { return key; }
inline C3Vector One(const ModelSplineKey<C3Vector>& key) { return key.value; }
inline float One(const ModelSplineKey<float>& key) { return key.value; }

inline C3Vector Two(const C3Vector& a, const C3Vector& b, float ratio, uint16_t) { return Between(a, b, ratio); }
inline float Two(float a, float b, float ratio, uint16_t) { return Between(a, b, ratio); }
inline float Two(ModelFixed16 a, ModelFixed16 b, float ratio, uint16_t) { return Between(Unpack(a), Unpack(b), ratio); }
inline C4Quaternion Two(const C4Quaternion& a, const C4Quaternion& b, float ratio, uint16_t) { return C4Quaternion::Nlerp(ratio, a, b); }
inline C4Quaternion Two(const ModelPackedQuaternion& a, const ModelPackedQuaternion& b, float ratio, uint16_t) { return C4Quaternion::Nlerp(ratio, Unpack(a), Unpack(b)); }
// A whole number does not go from one key to the next: it is the key at or before the time.
inline uint8_t Two(uint8_t a, uint8_t, float, uint16_t) { return a; }
inline uint16_t Two(uint16_t a, uint16_t, float, uint16_t) { return a; }
inline C3Vector Two(const ModelSplineKey<C3Vector>& a, const ModelSplineKey<C3Vector>& b, float ratio, uint16_t interpolation) { return Curve(a, b, ratio, interpolation); }
inline float Two(const ModelSplineKey<float>& a, const ModelSplineKey<float>& b, float ratio, uint16_t interpolation) { return Curve(a, b, ratio, interpolation); }

} // namespace ModelTrackValues

/**
 * The value of a track at a time.
 *
 * @param key             where the search starts and where it ended: kept by the caller for the next time
 * @param defaultValue    the value of a track without keys at that time
 */
template <class T, class V>
V ModelSampleTrack(const ModelTrack<T>& track, const ModelTrackTime& at, uint32_t& key, const V& defaultValue) {
    uint32_t time;
    const ModelKeys<T> keys = ModelKeysAt(track, at, time);

    if (keys.values.empty()) {
        return defaultValue;
    }

    uint32_t key1;
    float ratio;
    ModelFindKey(keys.times, time, key, key1, ratio);

    if (track.interpolation == ModelTrackBase::STEP) {
        return ModelTrackValues::One(keys.values[key]);
    }

    if constexpr (std::is_same_v<T, ModelSplineKey<C3Vector>>) {
        if (at.outgoing) {
            return ModelTrackValues::OutgoingCurve(keys.values[key], keys.values[key1], ratio, track.interpolation);
        }
    }

    return ModelTrackValues::Two(keys.values[key], keys.values[key1], ratio, track.interpolation);
}
