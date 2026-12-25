#include "tools/render-bench/ModelReference.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <utility>
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/models/M2BoneError.h"
#include "engine/models/M2Data.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "engine/models/data/ModelTracks.h"

// See ModelReference.h.

namespace {

double Seconds() {
    LARGE_INTEGER now;
    LARGE_INTEGER frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(now.QuadPart) / static_cast<double>(frequency.QuadPart);
}

template <class T>
bool SameBytes(const T& a, const T& b) {
    return !memcmp(&a, &b, sizeof(T));
}

template <class A, class B>
bool SameBytesOf(const A& a, const B& b) {
    static_assert(sizeof(A) == sizeof(B));
    return !memcmp(&a, &b, sizeof(A));
}

/// The text of an array of characters of the client's structures, up to its first zero.
std::string_view Text(const M2Array<char>& array) {
    return array.count ? std::string_view(array.Data(), strnlen(array.Data(), array.count)) : std::string_view();
}

template <class T, class U>
bool SameList(const M2Array<T>& old, std::span<const U> mine) {
    static_assert(sizeof(T) == sizeof(U));
    return old.count == mine.size() && (!old.count || !memcmp(old.Data(), mine.data(), old.count * sizeof(T)));
}

// How the original finds the keys of a track and blends them, for each kind of track.

void FindKey(CM2Model* model, M2ModelBoneSeq* sequence, const M2TrackBase& track, uint32_t& key0, uint32_t& key1, float& ratio) {
    uint32_t time = sequence->m_currentTime;
    uint32_t animIndex = sequence->m_animIndex;
    uint32_t animCount = track.m_sequenceTimes.count;

    if (!animCount) {
        key1 = 0;
        key0 = 0;
        ratio = 0.0f;
        return;
    }

    if (track.m_loopIndex != 0xFFFF) {
        time = model->m_loops[track.m_loopIndex];
        animIndex = 0;
    } else if (animIndex >= animCount) {
        animIndex = 0;
    }

    M2Array<uint32_t>& times = track.m_sequenceTimes[animIndex];
    uint32_t count = times.count;

    if (count <= 1) {
        key1 = 0;
        key0 = 0;
        ratio = 0.0f;
        return;
    }

    if (key0 >= count) {
        key0 = 0;
    }

    uint32_t* keys = times.Data();
    uint32_t key = key0;
    uint32_t delta = time - keys[key];

    if (delta < 500) {
        while (key < count - 1 && keys[key + 1] <= time) {
            key++;
        }
    } else if (delta >= 0xFFFFFE0C) {
        while (key && keys[key] > time) {
            key--;
        }
    } else {
        key = 0;

        if (time < 500) {
            while (key < count - 1 && keys[key + 1] <= time) {
                key++;
            }
        } else {
            uint32_t high = count;

            while (key < high) {
                uint32_t keyIndexMid = (high + key) >> 1;

                if (time < keys[keyIndexMid]) {
                    STORM_ASSERT(keyIndexMid > 0);
                    high = keyIndexMid - 1;
                } else {
                    key = keyIndexMid + 1;

                    if (key >= count || time < keys[key]) {
                        key = keyIndexMid;
                        break;
                    }
                }
            }
        }
    }

    if (key + 1 >= times.count) {
        key1 = key;
        key0 = key;
        ratio = 0.0f;
    } else {
        key0 = key;
        key1 = key + 1;
        ratio = static_cast<float>(time - keys[key]) / static_cast<float>(keys[key + 1] - keys[key]);
    }
}

void Old(CM2Model* model, M2ModelBone* bone, const M2Track<M2CompQuat>& track, M2ModelTrack<C4Quaternion>& modelTrack, const C4Quaternion& defaultValue) {
    uint32_t animIndex = bone->sequence.m_animIndex;
    M2Array<M2CompQuat>& keys = track.m_sequenceKeys[animIndex < track.m_sequenceKeys.count ? animIndex : 0];

    if (keys.count) {
        uint32_t key1;
        float ratio;
        FindKey(model, &bone->sequence, track, modelTrack.m_currentKey, key1, ratio);

        if (track.m_trackType == M2TRACK_NONE) {
            M2CompQuat& key = keys[modelTrack.m_currentKey];
            modelTrack.m_currentValue.x = key.m_values[0] * 0.000030518044f - 1.0f;
            modelTrack.m_currentValue.y = key.m_values[1] * 0.000030518044f - 1.0f;
            modelTrack.m_currentValue.z = key.m_values[2] * 0.000030518044f - 1.0f;
            modelTrack.m_currentValue.w = key.m_values[3] * 0.000030518044f - 1.0f;
            return;
        }

        M2CompQuat& k0 = keys[modelTrack.m_currentKey];
        M2CompQuat& k1 = keys[key1];
        C4Quaternion q0;
        q0.x = k0.m_values[0] * 0.000030518044f - 1.0f;
        q0.y = k0.m_values[1] * 0.000030518044f - 1.0f;
        q0.z = k0.m_values[2] * 0.000030518044f - 1.0f;
        q0.w = k0.m_values[3] * 0.000030518044f - 1.0f;
        C4Quaternion q1;
        q1.x = k1.m_values[0] * 0.000030518044f - 1.0f;
        q1.y = k1.m_values[1] * 0.000030518044f - 1.0f;
        q1.z = k1.m_values[2] * 0.000030518044f - 1.0f;
        q1.w = k1.m_values[3] * 0.000030518044f - 1.0f;
        modelTrack.m_currentValue = C4Quaternion::Nlerp(ratio, q0, q1);
    } else {
        modelTrack.m_currentValue = defaultValue;

        if (track.m_trackType == M2TRACK_NONE) {
            return;
        }
    }

    if (bone->blendFactor != 0.0f && track.m_loopIndex == 0xFFFF) {
        uint32_t blendIndex = bone->secondarySequence.m_animIndex;
        M2Array<M2CompQuat>& blendKeys = track.m_sequenceKeys[blendIndex < track.m_sequenceKeys.count ? blendIndex : 0];
        C4Quaternion blend;

        if (blendKeys.count) {
            uint32_t key1;
            float ratio;
            FindKey(model, &bone->secondarySequence, track, modelTrack.m_secondaryKey, key1, ratio);
            M2CompQuat& k0 = blendKeys[modelTrack.m_secondaryKey];
            M2CompQuat& k1 = blendKeys[key1];
            C4Quaternion q0;
            q0.x = k0.m_values[0] * 0.000030518044f - 1.0f;
            q0.y = k0.m_values[1] * 0.000030518044f - 1.0f;
            q0.z = k0.m_values[2] * 0.000030518044f - 1.0f;
            q0.w = k0.m_values[3] * 0.000030518044f - 1.0f;
            C4Quaternion q1;
            q1.x = k1.m_values[0] * 0.000030518044f - 1.0f;
            q1.y = k1.m_values[1] * 0.000030518044f - 1.0f;
            q1.z = k1.m_values[2] * 0.000030518044f - 1.0f;
            q1.w = k1.m_values[3] * 0.000030518044f - 1.0f;
            blend = C4Quaternion::Nlerp(ratio, q0, q1);
        } else {
            blend = defaultValue;
        }

        modelTrack.m_currentValue = C4Quaternion::Slerp(bone->blendFactor, modelTrack.m_currentValue, blend);
    }
}

void Old(CM2Model* model, M2ModelBone* bone, const M2Track<C4Quaternion>& track, M2ModelTrack<C4Quaternion>& modelTrack, const C4Quaternion& defaultValue) {
    uint32_t animIndex = bone->sequence.m_animIndex;
    M2Array<C4Quaternion>& keys = track.m_sequenceKeys[animIndex < track.m_sequenceKeys.count ? animIndex : 0];

    if (keys.count) {
        uint32_t key1;
        float ratio;
        FindKey(model, &bone->sequence, track, modelTrack.m_currentKey, key1, ratio);

        if (track.m_trackType == M2TRACK_NONE) {
            modelTrack.m_currentValue = keys[modelTrack.m_currentKey];
            return;
        }

        modelTrack.m_currentValue = C4Quaternion::Nlerp(ratio, keys[modelTrack.m_currentKey], keys[key1]);
    } else {
        modelTrack.m_currentValue = defaultValue;

        if (track.m_trackType == M2TRACK_NONE) {
            return;
        }
    }

    if (bone->blendFactor != 0.0f && track.m_loopIndex == 0xFFFF) {
        uint32_t blendIndex = bone->secondarySequence.m_animIndex;
        M2Array<C4Quaternion>& blendKeys = track.m_sequenceKeys[blendIndex < track.m_sequenceKeys.count ? blendIndex : 0];
        C4Quaternion blend;

        if (blendKeys.count) {
            uint32_t key1;
            float ratio;
            FindKey(model, &bone->secondarySequence, track, modelTrack.m_secondaryKey, key1, ratio);
            blend = C4Quaternion::Nlerp(ratio, blendKeys[modelTrack.m_secondaryKey], blendKeys[key1]);
        } else {
            blend = defaultValue;
        }

        modelTrack.m_currentValue = C4Quaternion::Slerp(bone->blendFactor, modelTrack.m_currentValue, blend);
    }
}

void Old(CM2Model* model, M2ModelBone* bone, const M2Track<fixed16>& track, M2ModelTrack<float>& modelTrack, const float& defaultValue) {
    uint32_t animIndex = bone->sequence.m_animIndex;
    M2Array<fixed16>& keys = track.m_sequenceKeys[animIndex < track.m_sequenceKeys.count ? animIndex : 0];

    if (keys.count) {
        uint32_t key1;
        float ratio;
        FindKey(model, &bone->sequence, track, modelTrack.m_currentKey, key1, ratio);

        if (track.m_trackType == M2TRACK_NONE) {
            modelTrack.m_currentValue = keys[modelTrack.m_currentKey].m_value * 0.000030518509f;
            return;
        }

        float value0 = keys[modelTrack.m_currentKey].m_value * 0.000030518509f;
        modelTrack.m_currentValue = value0 + (keys[key1].m_value * 0.000030518509f - value0) * ratio;
    } else {
        modelTrack.m_currentValue = defaultValue;

        if (track.m_trackType == M2TRACK_NONE) {
            return;
        }
    }

    if (bone->blendFactor != 0.0f && track.m_loopIndex == 0xFFFF) {
        uint32_t blendIndex = bone->secondarySequence.m_animIndex;
        M2Array<fixed16>& blendKeys = track.m_sequenceKeys[blendIndex < track.m_sequenceKeys.count ? blendIndex : 0];
        float blend;

        if (blendKeys.count) {
            uint32_t key1;
            float ratio;
            FindKey(model, &bone->secondarySequence, track, modelTrack.m_secondaryKey, key1, ratio);
            float value0 = blendKeys[modelTrack.m_secondaryKey].m_value * 0.000030518509f;
            blend = value0 + (blendKeys[key1].m_value * 0.000030518509f - value0) * ratio;
        } else {
            blend = defaultValue;
        }

        modelTrack.m_currentValue = modelTrack.m_currentValue + (blend - modelTrack.m_currentValue) * bone->blendFactor;
    }
}

void Old(CM2Model* model, M2ModelBone* bone, const M2Track<C3Vector>& track, M2ModelTrack<C3Vector>& modelTrack, const C3Vector& defaultValue) {
    uint32_t animIndex = bone->sequence.m_animIndex;
    M2Array<C3Vector>& keys = track.m_sequenceKeys[animIndex < track.m_sequenceKeys.count ? animIndex : 0];

    if (keys.count) {
        uint32_t key1;
        float ratio;
        FindKey(model, &bone->sequence, track, modelTrack.m_currentKey, key1, ratio);

        if (track.m_trackType == M2TRACK_NONE) {
            modelTrack.m_currentValue = keys[modelTrack.m_currentKey];
            return;
        }

        C3Vector& value0 = keys[modelTrack.m_currentKey];
        C3Vector& value1 = keys[key1];
        modelTrack.m_currentValue.x = (value1.x - value0.x) * ratio + value0.x;
        modelTrack.m_currentValue.y = (value1.y - value0.y) * ratio + value0.y;
        modelTrack.m_currentValue.z = ratio * (value1.z - value0.z) + value0.z;
    } else {
        modelTrack.m_currentValue = defaultValue;

        if (track.m_trackType == M2TRACK_NONE) {
            return;
        }
    }

    if (bone->blendFactor != 0.0f && track.m_loopIndex == 0xFFFF) {
        uint32_t blendIndex = bone->secondarySequence.m_animIndex;
        M2Array<C3Vector>& blendKeys = track.m_sequenceKeys[blendIndex < track.m_sequenceKeys.count ? blendIndex : 0];
        C3Vector blend;

        if (blendKeys.count) {
            uint32_t key1;
            float ratio;
            FindKey(model, &bone->secondarySequence, track, modelTrack.m_secondaryKey, key1, ratio);
            C3Vector& value0 = blendKeys[modelTrack.m_secondaryKey];
            C3Vector& value1 = blendKeys[key1];
            blend.x = (value1.x - value0.x) * ratio + value0.x;
            blend.y = (value1.y - value0.y) * ratio + value0.y;
            blend.z = ratio * (value1.z - value0.z) + value0.z;
        } else {
            blend = defaultValue;
        }

        float factor = bone->blendFactor;
        modelTrack.m_currentValue.x = (blend.x - modelTrack.m_currentValue.x) * factor + modelTrack.m_currentValue.x;
        modelTrack.m_currentValue.y = (blend.y - modelTrack.m_currentValue.y) * factor + modelTrack.m_currentValue.y;
        modelTrack.m_currentValue.z = factor * (blend.z - modelTrack.m_currentValue.z) + modelTrack.m_currentValue.z;
    }
}

void Old(CM2Model* model, M2ModelBone* bone, const M2Track<uint8_t>& track, M2ModelTrack<uint8_t>& modelTrack, const uint8_t& defaultValue) {
    uint32_t animIndex = bone->sequence.m_animIndex;
    M2Array<uint8_t>& keys = track.m_sequenceKeys[animIndex < track.m_sequenceKeys.count ? animIndex : 0];
    uint32_t key1;
    float ratio;

    if (keys.count) {
        FindKey(model, &bone->sequence, track, modelTrack.m_currentKey, key1, ratio);

        if (track.m_trackType == M2TRACK_NONE) {
            modelTrack.m_currentValue = keys[modelTrack.m_currentKey];
            return;
        }

        modelTrack.m_currentValue = keys[modelTrack.m_currentKey];
    } else {
        modelTrack.m_currentValue = defaultValue;

        if (track.m_trackType == M2TRACK_NONE) {
            return;
        }
    }

    if (bone->blendFactor != 0.0f && track.m_loopIndex == 0xFFFF) {
        uint32_t blendIndex = bone->secondarySequence.m_animIndex;

        if (track.m_sequenceKeys[blendIndex < track.m_sequenceKeys.count ? blendIndex : 0].count) {
            FindKey(model, &bone->secondarySequence, track, modelTrack.m_secondaryKey, key1, ratio);
        }
    }
}

void Old(CM2Model* model, M2ModelBone* bone, const M2Track<float>& track, M2ModelTrack<float>& modelTrack, const float& defaultValue) {
    uint32_t animIndex = bone->sequence.m_animIndex;
    M2Array<float>& keys = track.m_sequenceKeys[animIndex < track.m_sequenceKeys.count ? animIndex : 0];
    uint32_t key1;
    float ratio;

    if (keys.count) {
        FindKey(model, &bone->sequence, track, modelTrack.m_currentKey, key1, ratio);

        if (track.m_trackType == M2TRACK_NONE) {
            modelTrack.m_currentValue = keys[modelTrack.m_currentKey];
            return;
        }

        float value0 = keys[modelTrack.m_currentKey];
        modelTrack.m_currentValue = value0 + (keys[key1] - value0) * ratio;
    } else {
        modelTrack.m_currentValue = defaultValue;

        if (track.m_trackType == M2TRACK_NONE) {
            return;
        }
    }

    if (bone->blendFactor != 0.0f && track.m_loopIndex == 0xFFFF) {
        uint32_t blendIndex = bone->secondarySequence.m_animIndex;
        M2Array<float>& blendKeys = track.m_sequenceKeys[blendIndex < track.m_sequenceKeys.count ? blendIndex : 0];
        float blend;

        if (blendKeys.count) {
            FindKey(model, &bone->secondarySequence, track, modelTrack.m_secondaryKey, key1, ratio);
            float value0 = blendKeys[modelTrack.m_secondaryKey];
            blend = value0 + (blendKeys[key1] - value0) * ratio;
        } else {
            blend = defaultValue;
        }

        modelTrack.m_currentValue = modelTrack.m_currentValue + (blend - modelTrack.m_currentValue) * bone->blendFactor;
    }
}

void Old(CM2Model* model, M2ModelBone* bone, const M2Track<M2SplineKey<C3Vector> >& track, M2ModelTrack<C3Vector>& modelTrack, const C3Vector& defaultValue) {
    uint32_t animIndex = bone->sequence.m_animIndex;
    M2Array<M2SplineKey<C3Vector> >& keys = track.m_sequenceKeys[animIndex < track.m_sequenceKeys.count ? animIndex : 0];
    uint32_t key1;
    float ratio;

    if (keys.count) {
        FindKey(model, &bone->sequence, track, modelTrack.m_currentKey, key1, ratio);

        if (track.m_trackType == M2TRACK_NONE) {
            modelTrack.m_currentValue = keys[modelTrack.m_currentKey].m_value;
            return;
        }

        M2SplineKey<C3Vector>& k0 = keys[modelTrack.m_currentKey];
        M2SplineKey<C3Vector>& k1 = keys[key1];

        switch (track.m_trackType) {
            case M2TRACK_LINEAR: {
                modelTrack.m_currentValue.x = (k1.m_value.x - k0.m_value.x) * ratio + k0.m_value.x;
                modelTrack.m_currentValue.y = (k1.m_value.y - k0.m_value.y) * ratio + k0.m_value.y;
                modelTrack.m_currentValue.z = ratio * (k1.m_value.z - k0.m_value.z) + k0.m_value.z;
                break;
            }

            case M2TRACK_BEZIER: {
                float r2 = ratio * ratio;
                float r3 = ratio * ratio * ratio;
                float b0 = ratio * ratio * 3.0f - r3 - ratio * 3.0f + 1.0f;
                float b1 = ratio * 3.0f + 3.0f * r3 - r2 * 6.0f;
                float b2 = ratio * ratio * 3.0f - 3.0f * r3;
                modelTrack.m_currentValue.x = k0.m_outTan.x * b1 + k1.m_value.x * r3 + k1.m_inTan.x * b2 + k0.m_value.x * b0;
                modelTrack.m_currentValue.y = k1.m_inTan.y * b2 + k0.m_outTan.y * b1 + k0.m_value.y * b0 + k1.m_value.y * r3;
                modelTrack.m_currentValue.z = b0 * k0.m_value.z + (b1 * k0.m_outTan.z + b2 * k1.m_inTan.z) + r3 * k1.m_value.z;
                break;
            }

            case M2TRACK_HERMITE: {
                float r2 = ratio * ratio;
                float r2x3 = ratio * ratio * 3.0f;
                float r3 = ratio * ratio * ratio;
                float h3 = ratio + r3 - 2.0f * (ratio * ratio);
                float h4 = r3 - r2;
                float h1 = r3 * 2.0f - r2x3 + 1.0f;
                float h2 = r2x3 - r3 * 2.0f;
                modelTrack.m_currentValue.x = k0.m_outTan.x * h3 + k1.m_inTan.x * h4 + k1.m_value.x * h2 + k0.m_value.x * h1;
                modelTrack.m_currentValue.y = k1.m_inTan.y * h4 + k0.m_outTan.y * h3 + k1.m_value.y * h2 + k0.m_value.y * h1;
                modelTrack.m_currentValue.z = h1 * k0.m_value.z + (h2 * k1.m_value.z + (h3 * k0.m_outTan.z + h4 * k1.m_inTan.z));
                break;
            }
        }
    } else {
        modelTrack.m_currentValue = defaultValue;

        if (track.m_trackType == M2TRACK_NONE) {
            return;
        }
    }

    if (bone->blendFactor != 0.0f && track.m_loopIndex == 0xFFFF) {
        uint32_t blendIndex = bone->secondarySequence.m_animIndex;
        M2Array<M2SplineKey<C3Vector> >& blendKeys = track.m_sequenceKeys[blendIndex < track.m_sequenceKeys.count ? blendIndex : 0];
        C3Vector blend;

        if (blendKeys.count) {
            FindKey(model, &bone->secondarySequence, track, modelTrack.m_secondaryKey, key1, ratio);
            M2SplineKey<C3Vector>& k0 = blendKeys[modelTrack.m_secondaryKey];
            M2SplineKey<C3Vector>& k1 = blendKeys[key1];

            if (track.m_trackType == M2TRACK_BEZIER) {
                float r2 = ratio * ratio;
                float r3 = ratio * ratio * ratio;
                float b0 = ratio * ratio * 3.0f - r3 - ratio * 3.0f + 1.0f;
                float b1 = ratio * 3.0f + 3.0f * r3 - r2 * 6.0f;
                float b2 = ratio * ratio * 3.0f - 3.0f * r3;
                blend.x = k1.m_value.x * r3 + k0.m_value.x * b0 + b1 * k0.m_outTan.x + b2 * k1.m_inTan.x;
                blend.y = k1.m_inTan.y * b2 + k0.m_outTan.y * b1 + k0.m_value.y * b0 + k1.m_value.y * r3;
                blend.z = r3 * k1.m_value.z + (b0 * k0.m_value.z + b1 * k0.m_outTan.z + b2 * k1.m_inTan.z);
            } else if (track.m_trackType == M2TRACK_HERMITE) {
                float r2 = ratio * ratio;
                float r2x3 = ratio * ratio * 3.0f;
                float r3 = ratio * ratio * ratio;
                float h3 = ratio + r3 - 2.0f * (ratio * ratio);
                float h4 = r3 - r2;
                float h1 = r3 * 2.0f - r2x3 + 1.0f;
                float h2 = r2x3 - r3 * 2.0f;
                blend.x = k1.m_value.x * h2 + k1.m_inTan.x * h4 + k0.m_outTan.x * h3 + k0.m_value.x * h1;
                blend.y = k0.m_outTan.y * h3 + k1.m_inTan.y * h4 + k1.m_value.y * h2 + k0.m_value.y * h1;
                blend.z = h1 * k0.m_value.z + h2 * k1.m_value.z + (h4 * k1.m_inTan.z + h3 * k0.m_outTan.z);
            } else {
                blend.x = (k1.m_value.x - k0.m_value.x) * ratio + k0.m_value.x;
                blend.y = (k1.m_value.y - k0.m_value.y) * ratio + k0.m_value.y;
                blend.z = ratio * (k1.m_value.z - k0.m_value.z) + k0.m_value.z;
            }
        } else {
            blend = defaultValue;
        }

        float factor = bone->blendFactor;
        modelTrack.m_currentValue.x = (blend.x - modelTrack.m_currentValue.x) * factor + modelTrack.m_currentValue.x;
        modelTrack.m_currentValue.y = (blend.y - modelTrack.m_currentValue.y) * factor + modelTrack.m_currentValue.y;
        modelTrack.m_currentValue.z = factor * (blend.z - modelTrack.m_currentValue.z) + modelTrack.m_currentValue.z;
    }
}

void Old(CM2Model* model, M2ModelBone* bone, const M2Track<M2SplineKey<float> >& track, M2ModelTrack<float>& modelTrack, const float& defaultValue) {
    uint32_t animIndex = bone->sequence.m_animIndex;
    M2Array<M2SplineKey<float> >& keys = track.m_sequenceKeys[animIndex < track.m_sequenceKeys.count ? animIndex : 0];
    uint32_t key1;
    float ratio;

    if (keys.count) {
        FindKey(model, &bone->sequence, track, modelTrack.m_currentKey, key1, ratio);

        if (track.m_trackType == M2TRACK_NONE) {
            modelTrack.m_currentValue = keys[modelTrack.m_currentKey].m_value;
            return;
        }

        M2SplineKey<float>& k0 = keys[modelTrack.m_currentKey];
        M2SplineKey<float>& k1 = keys[key1];

        switch (track.m_trackType) {
            case M2TRACK_LINEAR: {
                modelTrack.m_currentValue = k0.m_value + (k1.m_value - k0.m_value) * ratio;
                break;
            }

            case M2TRACK_BEZIER: {
                float r3 = ratio * ratio * ratio;
                modelTrack.m_currentValue = r3 * k1.m_value + (r3 * 3.0f - ratio * ratio * 6.0f + ratio * 3.0f) * k0.m_outTan + (3.0f * (ratio * ratio) - r3 * 3.0f) * k1.m_inTan + (3.0f * (ratio * ratio) - r3 - ratio * 3.0f + 1.0f) * k0.m_value;
                break;
            }

            case M2TRACK_HERMITE: {
                float r3 = ratio * ratio * ratio;
                modelTrack.m_currentValue = (ratio + r3 - 2.0f * (ratio * ratio)) * k0.m_outTan + (r3 - ratio * ratio) * k1.m_inTan + (r3 * 2.0f - ratio * ratio * 3.0f + 1.0f) * k0.m_value + (ratio * ratio * 3.0f - r3 * 2.0f) * k1.m_value;
                break;
            }
        }
    } else {
        modelTrack.m_currentValue = defaultValue;

        if (track.m_trackType == M2TRACK_NONE) {
            return;
        }
    }

    if (bone->blendFactor != 0.0f && track.m_loopIndex == 0xFFFF) {
        uint32_t blendIndex = bone->secondarySequence.m_animIndex;
        M2Array<M2SplineKey<float> >& blendKeys = track.m_sequenceKeys[blendIndex < track.m_sequenceKeys.count ? blendIndex : 0];
        float blend;

        if (blendKeys.count) {
            FindKey(model, &bone->secondarySequence, track, modelTrack.m_secondaryKey, key1, ratio);
            M2SplineKey<float>& k0 = blendKeys[modelTrack.m_secondaryKey];
            M2SplineKey<float>& k1 = blendKeys[key1];

            if (track.m_trackType == M2TRACK_BEZIER) {
                float r3 = ratio * ratio * ratio;
                blend = r3 * k1.m_value + (r3 * 3.0f - ratio * ratio * 6.0f + ratio * 3.0f) * k0.m_outTan + (3.0f * (ratio * ratio) - r3 * 3.0f) * k1.m_inTan + (3.0f * (ratio * ratio) - r3 - ratio * 3.0f + 1.0f) * k0.m_value;
            } else if (track.m_trackType == M2TRACK_HERMITE) {
                float r3 = ratio * ratio * ratio;
                blend = (ratio + r3 - 2.0f * (ratio * ratio)) * k0.m_outTan + (r3 - ratio * ratio) * k1.m_inTan + (r3 * 2.0f - ratio * ratio * 3.0f + 1.0f) * k0.m_value + (ratio * ratio * 3.0f - r3 * 2.0f) * k1.m_value;
            } else {
                blend = k0.m_value + (k1.m_value - k0.m_value) * ratio;
            }
        } else {
            blend = defaultValue;
        }

        modelTrack.m_currentValue = modelTrack.m_currentValue + (blend - modelTrack.m_currentValue) * bone->blendFactor;
    }
}

void Old(CM2Model* model, M2ModelBone* bone, const M2Track<uint16_t>& track, M2ModelTrack<uint16_t>& modelTrack, const uint16_t& defaultValue) {
    uint32_t animIndex = bone->sequence.m_animIndex;
    M2Array<uint16_t>& keys = track.m_sequenceKeys[animIndex < track.m_sequenceKeys.count ? animIndex : 0];
    uint32_t key1;
    float ratio;

    if (keys.count) {
        FindKey(model, &bone->sequence, track, modelTrack.m_currentKey, key1, ratio);

        if (track.m_trackType == M2TRACK_NONE) {
            modelTrack.m_currentValue = keys[modelTrack.m_currentKey];
            return;
        }

        modelTrack.m_currentValue = keys[modelTrack.m_currentKey];
    } else {
        modelTrack.m_currentValue = defaultValue;

        if (track.m_trackType == M2TRACK_NONE) {
            return;
        }
    }

    if (bone->blendFactor != 0.0f && track.m_loopIndex == 0xFFFF) {
        uint32_t blendIndex = bone->secondarySequence.m_animIndex;

        if (track.m_sequenceKeys[blendIndex < track.m_sequenceKeys.count ? blendIndex : 0].count) {
            FindKey(model, &bone->secondarySequence, track, modelTrack.m_secondaryKey, key1, ratio);
        }
    }
}

class Random {
    public:
    explicit Random(uint64_t seed) : m_state(seed * 2 + 1) {}

    uint32_t Next() {
        m_state = m_state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<uint32_t>(m_state >> 32);
    }

    uint32_t Below(uint64_t bound) {
        return bound ? static_cast<uint32_t>(this->Next() % bound) : 0;
    }

    private:
    uint64_t m_state;
};

struct Point {
    uint32_t sequence;
    uint32_t time;
};

/** What a program of vertices of the game gives each texture. */
struct VertexProgram {
    std::string_view name;
    uint8_t coordinates[2];
};

constexpr uint8_t SPHERE = ModelTextureStage::ENVIRONMENT;

/// Read in the code of the game's own files (Shaders\Vertex\vs_2_0 and vs_3_0, every permutation): the set of
/// coordinates each output is made from.
constexpr VertexProgram VERTEX_PROGRAMS[] = {
    { "Diffuse_T1Combiners_", { 0, 0 } },
    { "Diffuse_T2Combiners_", { 1, 0 } },
    { "Diffuse_EnvCombiners_", { SPHERE, 0 } },
    { "Diffuse_T1_T2Combiners_", { 0, 1 } },
    { "Diffuse_T1_EnvCombiners_", { 0, SPHERE } },
    { "Diffuse_Env_T2Combiners_", { SPHERE, 0 } },
    { "Diffuse_Env_EnvCombiners_", { SPHERE, SPHERE } },
};

/// The program of a batch the client chooses, by its own function: null when it is none of those above.
const VertexProgram* ProgramOf(CM2Shared& shared, M2Batch& batch) {
    // Without shaders an effect is its name alone: the names of its two programs, one after the other.
    const BOOL shaders = std::exchange(CShaderEffect::s_enableShaders, FALSE);
    const CShaderEffect* const effect = shared.GetEffect(&batch);
    CShaderEffect::s_enableShaders = shaders;
    const std::string_view name = effect ? effect->m_key.m_str : "";
    const auto found = std::ranges::find_if(VERTEX_PROGRAMS, [&](const VertexProgram& program) { return name.starts_with(program.name); });
    return found == std::end(VERTEX_PROGRAMS) ? nullptr : &*found;
}

} // namespace

void ModelDifferences::Print() const {
    printf("compared with the client's reading: %llu members and lists, %llu lists of keys, %llu bytes of keys; %llu values of tracks, %llu not the same bits\n",
        static_cast<unsigned long long>(fieldsCompared), static_cast<unsigned long long>(listsCompared), static_cast<unsigned long long>(keyBytesCompared), static_cast<unsigned long long>(valuesCompared),
        static_cast<unsigned long long>(valuesDifferent));

    for (const auto& [what, entry] : found) {
        printf("  differs: %s: %llu times, first in %s\n", what.c_str(), static_cast<unsigned long long>(entry.first), entry.second.c_str());
    }

    for (const auto& [what, entry] : explained) {
        printf("  explained: %s: %llu times, first in %s\n", what.c_str(), static_cast<unsigned long long>(entry.first), entry.second.c_str());
    }

    printf("differences with the client's reading: %zu kinds\n", found.size());
}

/** Walks the client's structures and the reader's side by side, in the order the reader reads the tracks. */
struct ModelReference::Walk {
    enum MODE { HELD, LATE, VALUES };

    MODE mode;
    ModelDifferences& d;
    const M2Data& old;
    const ModelData& model;
    /// LATE, and VALUES after a file of keys: the sequence, and its keys as the readers gave them.
    int64_t sequence = -1;
    const ModelSequenceKeys* modelKeys = nullptr;
    const ModelSequenceKeys* skeletonKeys = nullptr;
    /// The tracks walked now are of the skeleton.
    bool skeletonPart = false;
    std::vector<uint32_t> cursors[2];
    // VALUES.
    CM2Model* instance = nullptr;
    std::span<const Point> points;
    std::span<const uint32_t> loops;
    M2ModelBone bone;

    Walk(MODE mode, ModelDifferences& d, const M2Data& old, const ModelData& model) : mode(mode), d(d), old(old), model(model) {
        cursors[0].resize(old.sequences.count);
        cursors[1].resize(old.sequences.count);
    }

    const ModelSequenceKeys* Keys() const {
        return skeletonPart ? skeletonKeys : modelKeys;
    }

    std::span<const std::span<const ModelLateKeys>> Late() const {
        return skeletonPart ? model.skeleton->lateKeys : model.lateKeys;
    }

    bool HeldByClient(const M2TrackBase& track, uint32_t list) const {
        return track.m_loopIndex != 0xFFFF || (list < old.sequences.count && (old.sequences[list].flags & M2Sequence::FLAGS::LOADED));
    }

    void LateEntry(uint32_t list, uint8_t kind, uint32_t slot, const M2Array<uint32_t>& times, uint32_t valueCount, uint32_t valueOffset) {
        if (!times.count && !valueCount) {
            return;
        }

        const auto table = this->Late();
        uint32_t& cursor = cursors[skeletonPart][list];

        if (list >= table.size() || cursor >= table[list].size()) {
            d.Same(false, "late keys: a list the client reads later is not noted");
            return;
        }

        const ModelLateKeys& entry = table[list][cursor++];
        d.Same(entry.kind == kind && entry.slot == slot && entry.timeCount == times.count && entry.timeOffset == times.offset && entry.valueCount == valueCount && entry.valueOffset == valueOffset,
            "late keys: where a list is in its file");
    }

    template <class T, class U>
    void List(const M2Array<uint32_t>& oldTimes, const M2Array<T>& oldValues, const ModelKeys<U>& mine) {
        static_assert(sizeof(T) == sizeof(U));
        const uint32_t times = std::min(oldTimes.count, oldValues.count);

        if (oldTimes.count != oldValues.count) {
            d.Explain("a list with more times than values, or fewer: the times past the values are left out");
        }

        d.Same(mine.times.size() == times && (!times || !memcmp(mine.times.data(), oldTimes.Data(), times * sizeof(uint32_t))), "the times of a list of keys");
        d.Same(mine.values.size() == oldValues.count && (!oldValues.count || !memcmp(mine.values.data(), oldValues.Data(), oldValues.count * sizeof(T))), "the values of a list of keys");
        d.listsCompared++;
        d.keyBytesCompared += times * sizeof(uint32_t) + oldValues.count * sizeof(T);
    }

    template <class T, class U, class V>
    void Track(const M2Track<T>& o, const ModelTrack<U>& n, const V& defaultValue) {
        const uint32_t count = o.m_sequenceTimes.count;
        const bool loop = o.m_loopIndex != 0xFFFF;

        if (mode == HELD) {
            d.Same(o.m_trackType == n.interpolation && o.m_loopIndex == n.loop, "the interpolation and the loop of a track");

            if (!d.Same(count == n.sequences.size() && o.m_sequenceKeys.count == count, "the count of lists of a track")) {
                return;
            }

            for (uint32_t i = 0; i < count; i++) {
                if (!loop && i >= old.sequences.count) {
                    d.Same(n.sequences[i].times.empty() && n.sequences[i].values.empty(), "a list past the sequences is not empty");
                    d.Explain("a list of keys past the sequences: no sequence plays it, it is left empty");
                } else if (this->HeldByClient(o, i)) {
                    this->List(o.m_sequenceTimes[i], o.m_sequenceKeys[i], n.sequences[i]);
                } else {
                    d.Same(n.sequences[i].times.empty() && n.sequences[i].values.empty(), "a list the client reads later is not empty");
                    this->LateEntry(i, static_cast<uint8_t>(ModelKeyKindOf<U>::KIND), n.slot, o.m_sequenceTimes[i], o.m_sequenceKeys[i].count, o.m_sequenceKeys[i].offset);
                }
            }

            return;
        }

        if (o.m_sequenceKeys.count != count || n.sequences.size() != count) {
            return;
        }

        if (mode == LATE) {
            if (sequence >= count) {
                return;
            }

            if (loop) {
                d.Explain("a list of a track that follows a loop: the client moves it again when a file of keys arrives");
                return;
            }

            this->List(o.m_sequenceTimes[static_cast<uint32_t>(sequence)], o.m_sequenceKeys[static_cast<uint32_t>(sequence)], this->Keys() ? this->Keys()->Keys(n) : ModelKeys<U>());
            return;
        }

        // VALUES.
        if (loop && (count > 1 || sequence >= 0)) {
            // The client reads the times of the first list and the values of another, or moved the list twice.
            d.Explain("values not compared: a track that follows a loop with several lists, or after a file of keys");
            return;
        }

        M2ModelTrack<V> state;
        uint32_t key = 0;

        for (const Point& point : points) {
            const uint32_t list = point.sequence < count ? point.sequence : 0;

            if (count && !loop && (list >= old.sequences.count || !(old.sequences[list].flags & M2Sequence::FLAGS::LOADED))) {
                continue;
            }

            if (count && o.m_sequenceTimes[list].count > o.m_sequenceKeys[list].count && o.m_sequenceKeys[list].count) {
                d.Explain("values not compared: a list with more times than values, where the client reads past the values");
                continue;
            }

            bone.sequence.m_animIndex = static_cast<uint16_t>(point.sequence);
            bone.sequence.m_currentTime = point.time;
            Old(instance, &bone, o, state, defaultValue);
            ModelTrackTime at;
            at.sequence = point.sequence;
            at.time = point.time;
            at.loopTimes = loops;
            at.late = sequence >= 0 ? this->Keys() : nullptr;
            const V mine = ModelSampleTrack(n, at, key, defaultValue);
            d.valuesCompared++;

            if (!SameBytes(mine, state.m_currentValue)) {
                d.valuesDifferent++;
                d.Same(false, "the value of a track at a time");
            }
        }
    }

    void Times(const M2TrackBase& o, const ModelTimeTrack& n) {
        const uint32_t count = o.m_sequenceTimes.count;
        const bool loop = o.m_loopIndex != 0xFFFF;

        if (mode == HELD) {
            d.Same(o.m_trackType == n.interpolation && o.m_loopIndex == n.loop, "the interpolation and the loop of a track");

            if (!d.Same(count == n.sequences.size(), "the count of lists of a track")) {
                return;
            }

            for (uint32_t i = 0; i < count; i++) {
                if (!loop && i >= old.sequences.count) {
                    d.Same(n.sequences[i].empty(), "a list past the sequences is not empty");
                    d.Explain("a list of keys past the sequences: no sequence plays it, it is left empty");
                } else if (this->HeldByClient(o, i)) {
                    d.Same(SameList(o.m_sequenceTimes[i], n.sequences[i]), "the times of a list of keys");
                    d.listsCompared++;
                    d.keyBytesCompared += o.m_sequenceTimes[i].count * sizeof(uint32_t);
                } else {
                    d.Same(n.sequences[i].empty(), "a list the client reads later is not empty");
                    this->LateEntry(i, ModelLateKeys::TIMES_ALONE, n.slot, o.m_sequenceTimes[i], 0, 0);
                }
            }
        } else if (mode == LATE && sequence < count && n.sequences.size() == count) {
            if (loop) {
                d.Explain("a list of a track that follows a loop: the client moves it again when a file of keys arrives");
                return;
            }

            const ModelSequenceKeys* keys = this->Keys();
            d.Same(SameList(o.m_sequenceTimes[static_cast<uint32_t>(sequence)], keys && n.slot < keys->times.size() ? keys->times[n.slot] : std::span<const uint32_t>()), "the times of a list of keys");
            d.listsCompared++;
        }
    }

    template <class T, class U>
    void Life(const M2PartTrack<T>& o, const ModelLifeTrack<U>& n) {
        static_assert(sizeof(T) == sizeof(U));

        if (mode != HELD) {
            return;
        }

        const uint32_t count = std::min(o.m_times.count, o.m_values.count);

        if (o.m_times.count != o.m_values.count) {
            d.Explain("a value over the life of a particle with more times than values, or fewer: the shorter count is kept");
        }

        d.Same(n.times.size() == count && n.values.size() == count && (!count || (!memcmp(n.times.data(), o.m_times.Data(), count * sizeof(fixed16)) && !memcmp(n.values.data(), o.m_values.Data(), count * sizeof(T)))),
            "a value over the life of a particle");
    }

    void All();
    void Members();
};

void ModelReference::Walk::Members() {
    const SkeletonData& skeleton = *model.skeleton;
    d.Same(Text(old.name) == model.names.data() + model.name, "the name");
    d.Same(old.flags == model.flags && old.numSkinProfiles == model.skinCount && old.vertices.count == model.vertexCount, "the flags, the count of skins, the count of vertices");
    d.Same(SameList(old.loops, skeleton.globalLoops), "the loops");
    d.Same(SameList(old.sequenceIdxHashById, skeleton.sequenceLookup), "the lookup of the sequences");
    d.Same(SameList(old.boneIndicesById, skeleton.keyBones), "the lookup of the bones");
    d.Same(SameList(old.attachmentIndicesById, skeleton.attachmentLookup), "the lookup of the attachments");
    d.Same(SameList(old.textureIndicesById, model.textureReplacements), "the textures the game replaces");
    d.Same(SameList(old.cameraIndicesById, model.cameraLookup), "the lookup of the cameras");
    d.Same(SameList(old.collisionIndices, model.collisionIndices) && SameList(old.collisionPositions, model.collisionPositions) && SameList(old.collisionFaceNormals, model.collisionNormals),
        "the collision");
    d.Same(SameBytesOf(old.bounds.m_extent, model.bounds) && SameBytes(old.bounds.m_radius, model.radius) && SameBytesOf(old.collisionBounds.m_extent, model.collisionBounds)
               && SameBytes(old.collisionBounds.m_radius, model.collisionRadius), "the bounds");

    if (old.flags & M2Data::FLAGS::HAS_TEXTURE_COMBINER_COMBOS) {
        d.Same(SameList(old.textureCombinerCombos, model.textureCombiners), "the combiners");
    } else {
        d.Same(model.textureCombiners.empty(), "the combiners");
    }

    if (d.Same(old.sequences.count == skeleton.sequences.size(), "the count of sequences")) {
        for (uint32_t i = 0; i < old.sequences.count; i++) {
            const M2Sequence& o = old.sequences[i];
            const ModelSequence& n = skeleton.sequences[i];
            d.Same(o.id == n.id && o.variationIndex == n.variation && o.duration == n.duration && SameBytes(o.moveSpeed, n.moveSpeed) && o.flags == n.flags && o.frequency == n.frequency
                       && static_cast<uint32_t>(o.replay.l) == n.replayMin && static_cast<uint32_t>(o.replay.h) == n.replayMax && o.blendTime == n.blendTimeIn && o.blendTime == n.blendTimeOut
                       && SameBytesOf(o.bounds.m_extent, n.bounds) && SameBytes(o.bounds.m_radius, n.radius) && o.variationNext == n.variationNext && o.aliasNext == n.aliasNext,
                "a sequence");
        }
    }

    uint32_t driven = 0;

    if (d.Same(old.bones.count == skeleton.bones.Count(), "the count of bones")) {
        for (uint32_t i = 0; i < old.bones.count; i++) {
            const M2CompBone& o = old.bones[i];
            const ModelBones& n = skeleton.bones;
            driven += (o.flags & M2CompBone::FLAGS::DYNAMIC_TRANSFORM_MASK) != 0;
            d.Same(static_cast<int32_t>(o.boneId) == n.keyBone[i] && static_cast<uint32_t>(o.flags) == n.flags[i] && o.parentIndex == n.parent[i] && o.uDistToParent == n.distanceToParent[i]
                       && o.boneNameCRC == n.nameHash[i] && SameBytes(o.pivot, n.pivot[i]), "a bone");
        }

        d.Same(driven == skeleton.drivenBones, "the count of bones that move without a key");
    }

    if (d.Same(old.attachments.count == skeleton.attachments.size(), "the count of attachments")) {
        for (uint32_t i = 0; i < old.attachments.count; i++) {
            const M2Attachment& o = old.attachments[i];
            const ModelAttachment& n = skeleton.attachments[i];
            d.Same(o.id == n.id && o.boneIndex == n.bone && o.unused_0006 == n.unknown && SameBytes(o.position, n.position), "an attachment");
        }
    }

    if (d.Same(old.textures.count == model.textures.size(), "the count of textures")) {
        for (uint32_t i = 0; i < old.textures.count; i++) {
            const M2Texture& o = old.textures[i];
            const ModelTexture& n = model.textures[i];
            d.Same(static_cast<uint32_t>(o.m_type) == n.kind && o.m_flags == n.flags && !n.file.id && Text(o.m_filename) == model.Name(n.file), "a texture");
        }
    }

    if (d.Same(old.materials.count == model.materials.size(), "the count of materials")) {
        for (uint32_t i = 0; i < old.materials.count; i++) {
            const M2Material& o = old.materials[i];
            // The client sets the flag when it has read the model.
            const uint16_t flags = static_cast<uint16_t>(o.m_flags | (o.m_blendMode >= M2BLEND_MOD ? M2Material::FLAGS::UNLIT : 0));
            d.Same(flags == model.materials[i].flags && static_cast<uint16_t>(o.m_blendMode) == model.materials[i].blend, "a material");
        }
    }

    if (d.Same(old.events.count == model.events.size(), "the count of events")) {
        for (uint32_t i = 0; i < old.events.count; i++) {
            const M2Event& o = old.events[i];
            const ModelEvent& n = model.events[i];
            d.Same(o.m_eventId == n.id && o.m_data == n.data && o.m_bone == n.bone && o.unused_000A == n.unknown && SameBytes(o.m_position, n.position), "an event");
        }
    }

    if (d.Same(old.lights.count == model.lights.size(), "the count of lights")) {
        for (uint32_t i = 0; i < old.lights.count; i++) {
            const M2Light& o = old.lights[i];
            const ModelLight& n = model.lights[i];
            d.Same(o.m_type == n.type && o.m_bone == n.bone && SameBytes(o.m_position, n.position), "a light");
        }
    }

    if (d.Same(old.cameras.count == model.cameras.size(), "the count of cameras")) {
        for (uint32_t i = 0; i < old.cameras.count; i++) {
            const M2Camera& o = old.cameras[i];
            const ModelCamera& n = model.cameras[i];
            d.Same(o.m_type == n.type && SameBytes(o.m_fieldOfView, n.fieldOfView) && SameBytes(o.m_farClip, n.farClip) && SameBytes(o.m_nearClip, n.nearClip)
                       && SameBytes(o.m_positionBase, n.positionBase) && SameBytes(o.m_targetPositionBase, n.targetPositionBase) && n.fieldOfViewTrack.sequences.empty(), "a camera");
        }
    }

    if (d.Same(old.ribbons.count == model.ribbons.size(), "the count of ribbons")) {
        for (uint32_t i = 0; i < old.ribbons.count; i++) {
            const M2Ribbon& o = old.ribbons[i];
            const ModelRibbon& n = model.ribbons[i];
            d.Same(o.m_ribbonId == n.id && o.m_boneIndex == n.bone && o.unused_0006 == n.unknown && SameBytes(o.m_position, n.position) && SameList(o.m_textureIndices, n.textures)
                       && SameList(o.m_materialIndices, n.materials) && SameBytes(o.m_edgesPerSecond, n.edgesPerSecond) && SameBytes(o.m_edgeLifetime, n.edgeLifetime)
                       && SameBytes(o.m_gravity, n.gravity) && o.m_textureRows == n.textureRows && o.m_textureCols == n.textureCols && o.m_priorityPlane == n.priorityPlane
                       && !n.colorNumber && n.textureTransform == 0xFFFF, "a ribbon");
        }
    }

    if (d.Same(old.particles.count == model.emitters.size(), "the count of emitters")) {
        for (uint32_t i = 0; i < old.particles.count; i++) {
            const M2Particle& o = old.particles[i];
            const ModelEmitter& n = model.emitters[i];
            d.Same(o.m_particleId == n.id && static_cast<uint32_t>(o.m_flags) == n.flags && SameBytes(o.m_position, n.position) && o.m_boneIndex == n.bone && o.m_textureIndex == n.textures[0]
                       && n.textureCount == 1 && Text(o.m_geometryMdl) == model.Name(n.geometryModel) && Text(o.m_recursionMdl) == model.Name(n.recursionModel)
                       && static_cast<uint8_t>(o.m_blendMode) == n.blend && static_cast<uint8_t>(o.m_emitterType) == n.emitterType && o.m_colorIndex == n.color
                       && o.unused_002C == static_cast<uint16_t>(n.textureScale[0] | n.textureScale[1] << 8) && o.m_priorityPlane == n.priorityPlane && o.m_rows == n.rows && o.m_cols == n.cols,
                "an emitter: its first members");
            d.Same(SameBytes(o.m_lifeVariation, n.lifeVariation) && SameBytes(o.m_emissionRateVariation, n.emissionRateVariation) && SameBytes(o.m_scaleVariation, n.scaleVariation)
                       && SameBytes(o.m_tailLength, n.tailLength) && SameBytes(o.m_twinkleFPS, n.twinkleSpeed) && SameBytes(o.m_twinkleOnOff, n.twinklePercent)
                       && SameBytes(o.m_twinkleScale.l, n.twinkleScaleMin) && SameBytes(o.m_twinkleScale.h, n.twinkleScaleMax) && SameBytes(o.m_ivelScale, n.inheritVelocityScale)
                       && SameBytes(o.m_drag, n.drag) && SameBytes(o.m_initialSpin, n.baseSpin) && SameBytes(o.m_initialSpinVariation, n.baseSpinVariation) && SameBytes(o.m_spin, n.spin)
                       && SameBytes(o.m_spinVariation, n.spinVariation) && SameBytesOf(o.m_tumble, n.tumble) && SameBytes(o.m_windVector, n.wind) && SameBytes(o.m_windTime, n.windTime)
                       && SameBytes(o.m_followSpeed1, n.followSpeed1) && SameBytes(o.m_followScale1, n.followScale1) && SameBytes(o.m_followSpeed2, n.followSpeed2)
                       && SameBytes(o.m_followScale2, n.followScale2) && SameList(o.m_spline, n.spline),
                "an emitter: its numbers");
            d.Same(n.extraZSource == 0.0f && n.colorScale == 1.0f && n.alphaScale == 1.0f && n.alphaCutoff.times.empty() && !n.geoset && !n.geometryModel.id && !n.recursionModel.id,
                "an emitter: what only a newer file has");
        }
    }

    d.Same(model.colors.size() == old.colors.count && model.textureWeights.size() == old.textureWeights.count && model.textureTransforms.size() == old.textureTransforms.count,
        "the counts of colours, of texture weights and of texture transforms");
    d.Same(!model.filesByNumber && !model.skeletonFile && model.ownSkeleton && model.skinFiles.empty() && model.keysFiles.empty() && model.boneSetFiles.empty() && !model.extras && model.materialExtras.empty(),
        "what only a newer file has");
}

void ModelReference::Walk::All() {
    const SkeletonData& skeleton = *model.skeleton;
    const C3Vector zero(0.0f, 0.0f, 0.0f);
    const C3Vector one(1.0f, 1.0f, 1.0f);
    C4Quaternion identity;
    identity.x = identity.y = identity.z = 0.0f;
    identity.w = 1.0f;

    if (mode == HELD) {
        this->Members();
    }

    skeletonPart = true;

    if (old.bones.count == skeleton.bones.Count()) {
        for (uint32_t i = 0; i < old.bones.count; i++) {
            const M2CompBone& o = old.bones[i];
            this->Track(o.translationTrack, skeleton.bones.translation[i], zero);
            this->Track(o.rotationTrack, skeleton.bones.rotation[i], identity);
            this->Track(o.scaleTrack, skeleton.bones.scale[i], one);
        }
    }

    if (old.attachments.count == skeleton.attachments.size()) {
        for (uint32_t i = 0; i < old.attachments.count; i++) {
            this->Track(old.attachments[i].animateAttached, skeleton.attachments[i].visible, uint8_t(1));
        }
    }

    skeletonPart = false;

    if (old.colors.count == model.colors.size()) {
        for (uint32_t i = 0; i < old.colors.count; i++) {
            this->Track(old.colors[i].m_color, model.colors[i].color, zero);
            this->Track(old.colors[i].m_alpha, model.colors[i].alpha, 1.0f);
        }
    }

    if (old.textureWeights.count == model.textureWeights.size()) {
        for (uint32_t i = 0; i < old.textureWeights.count; i++) {
            this->Track(old.textureWeights[i].m_weight, model.textureWeights[i], 1.0f);
        }
    }

    if (old.textureTransforms.count == model.textureTransforms.size()) {
        for (uint32_t i = 0; i < old.textureTransforms.count; i++) {
            const M2TextureTransform& o = old.textureTransforms[i];
            this->Track(o.m_translation, model.textureTransforms[i].translation, zero);
            this->Track(o.m_rotation, model.textureTransforms[i].rotation, identity);
            this->Track(o.m_scaling, model.textureTransforms[i].scale, one);
        }
    }

    if (old.events.count == model.events.size()) {
        for (uint32_t i = 0; i < old.events.count; i++) {
            this->Times(old.events[i].m_enabled, model.events[i].enabled);
        }
    }

    if (old.lights.count == model.lights.size()) {
        for (uint32_t i = 0; i < old.lights.count; i++) {
            const M2Light& o = old.lights[i];
            const ModelLight& n = model.lights[i];
            this->Track(o.m_ambientColor, n.ambientColor, zero);
            this->Track(o.m_ambientIntensity, n.ambientIntensity, 0.0f);
            this->Track(o.m_diffuseColor, n.diffuseColor, zero);
            this->Track(o.m_diffuseIntensity, n.diffuseIntensity, 0.0f);
            this->Track(o.m_attenuationStart, n.attenuationStart, 0.0f);
            this->Track(o.m_attenuationEnd, n.attenuationEnd, 0.0f);
            this->Track(o.m_visibility, n.visible, uint8_t(1));
        }
    }

    if (old.cameras.count == model.cameras.size()) {
        for (uint32_t i = 0; i < old.cameras.count; i++) {
            const M2Camera& o = old.cameras[i];
            const ModelCamera& n = model.cameras[i];
            this->Track(o.m_positions, n.positions, zero);
            this->Track(o.m_targetPositions, n.targetPositions, zero);
            this->Track(o.m_roll, n.roll, 0.0f);
        }
    }

    if (old.ribbons.count == model.ribbons.size()) {
        for (uint32_t i = 0; i < old.ribbons.count; i++) {
            const M2Ribbon& o = old.ribbons[i];
            const ModelRibbon& n = model.ribbons[i];
            this->Track(o.m_colorTrack, n.color, zero);
            this->Track(o.m_alphaTrack, n.alpha, 1.0f);
            this->Track(o.m_heightAboveTrack, n.heightAbove, 0.0f);
            this->Track(o.m_heightBelowTrack, n.heightBelow, 0.0f);
            this->Track(o.m_textureSlotTrack, n.textureSlot, uint16_t(0));
            this->Track(o.m_visibilityTrack, n.visible, uint8_t(1));
        }
    }

    if (old.particles.count == model.emitters.size()) {
        for (uint32_t i = 0; i < old.particles.count; i++) {
            const M2Particle& o = old.particles[i];
            const ModelEmitter& n = model.emitters[i];
            this->Track(o.m_speedTrack, n.speed, 0.0f);
            this->Track(o.m_variationTrack, n.variation, 0.0f);
            this->Track(o.m_latitudeTrack, n.latitude, 0.0f);
            this->Track(o.m_longitudeTrack, n.longitude, 0.0f);
            this->Track(o.m_gravityTrack, n.gravity, 0.0f);
            this->Track(o.m_lifeTrack, n.life, 0.0f);
            this->Track(o.m_emissionRateTrack, n.emissionRate, 0.0f);
            this->Track(o.m_widthTrack, n.width, 0.0f);
            this->Track(o.m_lengthTrack, n.length, 0.0f);
            this->Track(o.m_zsourceTrack, n.zSource, 0.0f);
            this->Life(o.m_colorTrack, n.colorTrack);
            this->Life(o.m_alphaTrack, n.alphaTrack);
            this->Life(o.m_scaleTrack, n.scaleTrack);
            this->Life(o.m_headCellTrack, n.headCells);
            this->Life(o.m_tailCellTrack, n.tailCells);
            this->Track(o.m_visibilityTrack, n.visible, uint8_t(1));
        }
    }

    if (mode == HELD) {
        // Every list noted for later was met.
        for (uint32_t part = 0; part < 2; part++) {
            const auto table = part ? skeleton.lateKeys : model.lateKeys;

            for (uint32_t i = 0; i < table.size(); i++) {
                d.Same(i < cursors[part].size() && cursors[part][i] == table[i].size(), "late keys: a list is noted that the client does not read later");
            }
        }
    }
}

ModelReference::ModelReference() {
    m_shared = new CM2Shared(nullptr);
    m_instance = new CM2Model();
}

// The two objects of the client are left as they are: their destructors expect a cache and a scene.
ModelReference::~ModelReference() = default;

bool ModelReference::Load(Bytes file, size_t roomForKeys) {
    m_fileSize = file.size();
    m_keysAt = (file.size() + 15) & ~size_t(15);
    m_bytes.assign(m_keysAt + roomForKeys + 16, std::byte(0));
    memcpy(m_bytes.data(), file.data(), file.size());
    m_data = static_cast<M2Data*>(static_cast<void*>(m_bytes.data()));
    m_skin = nullptr;

    if (file.size() < sizeof(M2Data)) {
        return false;
    }

    const double start = Seconds();
    const int32_t read = M2Init(static_cast<uint8_t*>(static_cast<void*>(m_bytes.data())), static_cast<uint32_t>(m_fileSize), *m_data);
    seconds = Seconds() - start;
    m_shared->m_data = m_data;
    m_shared->m_fileSize = static_cast<uint32_t>(m_fileSize);
    return read != 0;
}

void ModelReference::Compare(const ModelData& model, ModelDifferences& differences) {
    Walk walk(Walk::HELD, differences, *m_data, model);
    walk.All();
}

bool ModelReference::LoadSkin(Bytes file, const char*& why) {
    m_skinBytes.assign(file.begin(), file.end());
    m_skin = nullptr;
    why = "the file is shorter than its header";

    if (file.size() < sizeof(M2SkinProfile)) {
        return false;
    }

    M2SkinProfile* const skin = static_cast<M2SkinProfile*>(static_cast<void*>(m_skinBytes.data()));
    const size_t size = file.size();
    // What the loading of a skin does to each of its arrays.
    const auto place = [&](auto& array, size_t stride) {
        if (array.offset > size || array.offset + stride * array.count > size) {
            return false;
        }

        array.Relocate(m_skinBytes.data());
        return true;
    };
    why = "an array runs past the end of the file";

    if (!place(skin->vertices, 2) || !place(skin->indices, 2) || !place(skin->bones, 4) || !place(skin->skinSections, sizeof(M2SkinSection)) || !place(skin->batches, sizeof(M2Batch))) {
        return false;
    }

    uint32_t number;
    why = M2FindBoneError(*m_data, *skin, number);

    if (why) {
        return false;
    }

    m_skin = skin;
    return true;
}

void ModelReference::CompareSkin(const ModelSkin& skin, const ModelSkinGeometry& geometry, const ModelData& model, ModelDifferences& d) {
    const M2Data& data = *m_data;
    const M2SkinProfile& old = *m_skin;
    d.Same(old.vertices.count == skin.vertexCount && old.boneCountMax == skin.boneCountMax && !skin.firstModelVertex && skin.shadowBatches.empty(), "a skin: its counts");

    if (!d.Same(old.skinSections.count == skin.sections.size() && old.batches.count == skin.batches.size() && geometry.vertices.size() == old.vertices.count, "a skin: its counts")) {
        return;
    }

    // The vertices and the indices as the client sends them: CM2Shared::SetVertices and SetIndices.
    std::vector<M2Vertex> vertices(old.vertices.count);
    std::vector<bool> inSection(old.vertices.count);
    std::vector<uint16_t> indices;
    uint32_t indexStart = 0;
    bool indicesInRange = true;

    for (uint32_t i = 0; i < old.skinSections.count; i++) {
        const M2SkinSection& section = old.skinSections[i];
        const ModelSection& mine = skin.sections[i];
        const uint32_t end = section.vertexStart + section.vertexCount;

        for (uint32_t j = section.vertexStart; j < end && j < old.vertices.count; j++) {
            memcpy(&vertices[j], &data.vertices[old.vertices[j]], sizeof(M2Vertex));
            inSection[j] = true;

            for (uint32_t k = 0; k < 4; k++) {
                const uint32_t combo = section.boneComboIndex + old.bones[j].b[k];
                const uint16_t bone = combo < data.boneCombos.count ? data.boneCombos[combo] : 0;
                const bool there = bone < std::min<uint32_t>(data.bones.count, 256);

                if (!there && bone) {
                    d.Explain("a vertex names, without a weight, a bone that is none of the model: read as bone 0");
                }

                vertices[j].m_indices.b[k] = there ? static_cast<uint8_t>(bone) : 0;
            }
        }

        for (uint32_t j = 0; j < section.indexCount; j++) {
            if (section.indexStart + j >= old.indices.count) {
                indicesInRange = false;
                break;
            }

            indices.push_back(old.indices[section.indexStart + j]);
        }

        d.Same((section.skinSectionId & 0xFFFF) == mine.id && section.vertexStart == mine.firstVertex && section.vertexCount == mine.vertexCount && section.indexCount == mine.indexCount
                   && section.boneCount == mine.boneCount && section.boneComboIndex == mine.boneListPlace && section.boneInfluences == mine.boneInfluences && section.centerBoneIndex == mine.centerBone
                   // The bone a section without influences follows, looked up as CM2Model::PlaceBones does.
                   && mine.bone == (section.boneInfluences ? 0 : data.boneCombos[section.boneComboIndex])
                   && SameBytes(section.centerPosition, mine.center) && SameBytes(section.sortCenterPosition, mine.sortCenter) && SameBytes(section.sortRadius, mine.sortRadius),
            "a section");

        // The client keeps where a section starts in 16 bits.
        if (static_cast<uint16_t>(indexStart) != mine.firstIndex) {
            if (indexStart == mine.firstIndex) {
                d.Explain("a section that starts past index 65,535: the client keeps the low 16 bits of its start, the reader all of it");
            } else {
                d.Same(false, "a section: where its indices start");
            }
        }

        if (section.skinSectionId >> 16) {
            d.Explain("a section of a stock skin with a level: the client reads its first index in 16 bits, and so does the reader");
        }

        indexStart += section.indexCount;
    }

    d.Same(indicesInRange && indices.size() == geometry.indices.size() && (indices.empty() || !memcmp(indices.data(), geometry.indices.data(), indices.size() * sizeof(uint16_t))), "a skin: its indices");
    bool sameVertices = true;

    for (uint32_t j = 0; j < old.vertices.count; j++) {
        // The client leaves a vertex outside every section as the memory was.
        sameVertices = sameVertices && (!inSection[j] || !memcmp(&vertices[j], &geometry.vertices[j], sizeof(M2Vertex)));
    }

    d.Same(sameVertices, "a skin: its vertices");
    d.keyBytesCompared += old.vertices.count * sizeof(M2Vertex) + indices.size() * sizeof(uint16_t);

    // The effects as the client computes them when it loads a skin: its own function, on its own structures.
    m_shared->m_skinData = m_skin;
    m_shared->SubstituteSimpleShaders();
    m_shared->m_skinData = nullptr;

    for (uint32_t i = 0; i < old.batches.count; i++) {
        M2Batch& o = m_skin->batches[i];
        const ModelBatch& n = skin.batches[i];
        const uint16_t flags = o.m_flags | ModelBatch::F_STOCK_EFFECT;
        // The client draws a batch without a colour when the number is past the colours.
        const uint16_t color = o.m_colorIndex < data.colors.count ? o.m_colorIndex : ModelBatch::NONE;
        d.Same(flags == n.flags && o.m_priorityPlane == n.priority && o.m_shader == n.effect && o.m_skinSectionIndex == n.section && color == n.color && o.m_materialIndex == n.material
                   && o.m_materialLayer == n.layer && o.m_textureCount == n.stageCount, "a batch");

        if (o.m_textureCount != n.stageCount || n.firstStage + n.stageCount > skin.stages.size()) {
            continue;
        }

        // The coordinates are those of the program the client draws the batch with.
        const VertexProgram* const program = o.m_textureCount && o.m_textureCount <= 2 ? ProgramOf(*m_shared, o) : nullptr;
        d.Same(program || !o.m_textureCount, "a batch the client has no known program for");

        for (uint32_t k = 0; k < o.m_textureCount; k++) {
            const ModelTextureStage& stage = skin.stages[n.firstStage + k];
            const uint16_t texture = data.textureCombos[o.m_textureComboIndex + k];
            const uint16_t weight = data.textureWeightCombos[o.m_textureWeightComboIndex];
            const uint16_t transform = data.textureTransformCombos[o.m_textureTransformComboIndex + k];
            const uint8_t wrap = texture < data.textures.count ? static_cast<uint8_t>(data.textures[texture].m_flags & 3) : 0;
            d.Same(stage.texture == texture && stage.wrap == wrap && stage.weight == (weight < data.textureWeights.count ? weight : ModelTextureStage::NONE)
                       && stage.transform == (transform < data.textureTransforms.count ? transform : ModelTextureStage::NONE), "a texture of a batch");
            d.Same(!program || stage.coordinates == program->coordinates[k], "the coordinates of a texture of a batch");
        }
    }

    (void)model;
}

void ModelReference::CompareKeys(uint32_t sequence, Bytes file, const ModelData& model, const ModelSequenceKeys* modelKeys, const ModelSequenceKeys* skeletonKeys, ModelDifferences& differences) {
    if (m_keysAt + file.size() > m_bytes.size() || sequence >= m_data->sequences.count) {
        differences.Same(false, "keys: no room for the file of a sequence");
        return;
    }

    memcpy(m_bytes.data() + m_keysAt, file.data(), file.size());
    differences.Same(m_shared->UseStockKeys(sequence, std::span<std::byte>(m_bytes).subspan(m_keysAt, file.size())), "keys: the original reads the file of a sequence");
    Walk walk(Walk::LATE, differences, *m_data, model);
    walk.sequence = sequence;
    walk.modelKeys = modelKeys;
    walk.skeletonKeys = skeletonKeys;
    walk.All();
}

void ModelReference::CompareValues(const ModelData& model, int64_t sequence, const ModelSequenceKeys* modelKeys, const ModelSequenceKeys* skeletonKeys, ModelDifferences& differences) {
    const M2Data& data = *m_data;
    Random random(data.sequences.count * 977 + data.bones.count * 31 + static_cast<uint64_t>(sequence + 1));
    std::vector<uint32_t> sequences;

    if (sequence >= 0) {
        sequences.push_back(static_cast<uint32_t>(sequence));
    } else {
        std::vector<uint32_t> held;

        for (uint32_t i = 0; i < data.sequences.count; i++) {
            if (data.sequences[i].flags & M2Sequence::FLAGS::LOADED) {
                held.push_back(i);
            }
        }

        if (!held.empty()) {
            sequences.push_back(held.front());
            sequences.push_back(held.back());

            for (uint32_t i = 0; i < 3; i++) {
                sequences.push_back(held[random.Below(held.size())]);
            }
        }

        // A sequence the model does not have plays the first lists.
        sequences.push_back(data.sequences.count + 3);
    }

    std::vector<Point> points;

    for (const uint32_t index : sequences) {
        const uint32_t duration = index < data.sequences.count ? data.sequences[index].duration : 1000;

        for (const uint32_t time : { 0u, 1u, 33u, 499u, 500u, 501u, duration / 2, duration ? duration - 1 : 0, duration, duration + 1, duration / 3, 0xFFFFFF00u, 0u }) {
            points.push_back({ index, time });
        }

        for (uint32_t i = 0; i < 6; i++) {
            points.push_back({ index, random.Below(static_cast<uint64_t>(duration) * 2 + 2) });
        }
    }

    m_loops.assign(data.loops.count + 1, 0);

    for (uint32_t i = 0; i < data.loops.count; i++) {
        m_loops[i] = random.Below(data.loops[i].m_length + 1);
    }

    m_instance->m_loops = m_loops.data();
    Walk walk(Walk::VALUES, differences, data, model);
    walk.sequence = sequence;
    walk.modelKeys = modelKeys;
    walk.skeletonKeys = skeletonKeys;
    walk.instance = m_instance;
    walk.points = points;
    walk.loops = { m_loops.data(), data.loops.count };
    walk.bone.blendFactor = 0.0f;
    walk.All();
}
