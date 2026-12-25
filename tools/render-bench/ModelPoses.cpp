#include "tools/render-bench/ModelPoses.h"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <type_traits>
#include <vector>
#include "engine/graphics/camera/Camera.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/math/geometry/CFacet.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2ModelLight.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/data/ModelData.h"
#include "engine/services/AsyncFile.h"
#include "tools/render-bench/Clock.h"
#include "tools/render-bench/Startup.h"

// See ModelPoses.h.

namespace {

/// Of the sequences of a model, played one after the other.
constexpr size_t MOST_SEQUENCES = 48;
/// The steps of time a sequence plays, in milliseconds: they cross its events, its end and the blend into it.
constexpr uint32_t STEPS[] = { 0, 1, 33, 140, 700, 2600 };
constexpr uint32_t FRAMES_TIMED = 100;

class Hash {
    public:
    template <class T>
    void Add(const T& value) {
        static_assert(std::is_standard_layout_v<T>);
        unsigned char bytes[sizeof(T)];
        memcpy(bytes, static_cast<const void*>(&value), sizeof(T));

        for (const unsigned char byte : bytes) {
            this->m_value = (this->m_value ^ byte) * 1099511628211ull;
        }
    }

    template <class T>
    void Add(const M2ModelTrack<T>& track) {
        this->Add(track.m_currentValue);
    }

    uint64_t Value() const {
        return this->m_value;
    }

    private:
    uint64_t m_value = 14695981039346656037ull;
};

/** What is computed of one model, by kind. */
struct Poses {
    Hash bones;
    Hash play;
    Hash colors;
    Hash textures;
    Hash lights;
    Hash cameras;
    Hash emitters;
    Hash attachments;
    Hash events;
    Hash calls;
    Hash bounds;
    Hash collision;
    Hash sequences;
    uint32_t eventCount = 0;
};

Poses* s_poses;

void OnEvent(CM2Model*, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t) {
    s_poses->calls.Add(boneId);
    s_poses->calls.Add(eventId);
    s_poses->calls.Add(data);
    s_poses->calls.Add(*position);
    s_poses->calls.Add(time);
    s_poses->eventCount++;
}

void OnSequence(CM2Model*, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t) {
    s_poses->calls.Add(boneId);
    s_poses->calls.Add(sequenceId);
    s_poses->calls.Add(interrupted);
    s_poses->calls.Add(time);
}

void FinishReads() {
    do {
        AsyncFileReadPollHandler(nullptr, nullptr);

        if (AsyncFileReadIsReading()) {
            AsyncFileReadWaitForRead(1);
        }
    } while (AsyncFileReadIsReading());
}

void AddBox(Hash& hash, const CAaBox& box) {
    hash.Add(box.b);
    hash.Add(box.t);
}

void AddSphere(Hash& hash, const CAaSphere& sphere) {
    hash.Add(sphere.c);
    hash.Add(sphere.r);
}

void AddPlay(Hash& hash, const M2ModelBoneSeq& play) {
    hash.Add(play.m_currentTime);
    hash.Add(play.m_animIndex);
    hash.Add(play.m_sourceBoneIndex);
    hash.Add(play.m_sequenceIndex);
    hash.Add(play.m_finished);
    hash.Add(play.m_startTime);
    hash.Add(play.m_endTime);
    hash.Add(play.m_speed);
    hash.Add(play.m_startOffset);
    hash.Add(play.m_repeatCount);
}

/// The state of a model after a frame.
void AddFrame(Poses& poses, CM2Model& model, const ModelData& data) {
    const SkeletonData& skeleton = *data.skeleton;

    for (uint32_t i = 0; i < skeleton.bones.Count(); i++) {
        const M2ModelBone& bone = model.m_bones[i];
        poses.bones.Add(model.m_boneMatrices[i]);
        poses.bones.Add(bone.translation);
        poses.bones.Add(bone.rotation);
        poses.bones.Add(bone.scale);
        AddPlay(poses.play, bone.sequence);
        AddPlay(poses.play, bone.secondarySequence);
        poses.play.Add(bone.blendFactor);
        poses.play.Add(bone.blendEndTime);
    }

    poses.bones.Add(model.m_matrixF4);

    for (uint32_t i = 0; i < data.colors.size(); i++) {
        poses.colors.Add(model.m_colors[i].m_colorTrack);
        poses.colors.Add(model.m_colors[i].m_alphaTrack);
    }

    for (uint32_t i = 0; i < data.textureWeights.size(); i++) {
        poses.colors.Add(model.m_textureWeights[i]);
    }

    for (uint32_t i = 0; i < data.textureTransforms.size(); i++) {
        poses.textures.Add(model.m_textureMatrices[i]);
    }

    for (uint32_t i = 0; i < data.lights.size(); i++) {
        const M2ModelLight& light = model.m_lights[i];
        poses.lights.Add(light.m_visibilityTrack);
        poses.lights.Add(light.m_light.m_type);
        poses.lights.Add(light.m_light.m_pos);
        poses.lights.Add(light.m_light.m_dir);
        poses.lights.Add(light.m_light.m_ambColor);
        poses.lights.Add(light.m_light.m_dirColor);
        poses.lights.Add(light.m_light.m_specColor);
        poses.lights.Add(light.m_light.m_constantAttenuation);
        poses.lights.Add(light.m_light.m_linearAttenuation);
        poses.lights.Add(light.m_light.m_quadraticAttenuation);
        poses.lights.Add(light.m_light.m_visible);
    }

    for (uint32_t i = 0; i < data.cameras.size(); i++) {
        const HCAMERA camera = model.m_cameras[i].m_camera;
        poses.cameras.Add(model.m_cameras[i].m_positionTrack);
        poses.cameras.Add(model.m_cameras[i].m_targetTrack);
        poses.cameras.Add(model.m_cameras[i].m_rollTrack);

        if (camera) {
            const HDATAMGR manager = std::bit_cast<HDATAMGR>(camera);
            C3Vector position;
            C3Vector target;
            DataMgrGetCoord(manager, 7, &position);
            DataMgrGetCoord(manager, 8, &target);
            poses.cameras.Add(position);
            poses.cameras.Add(target);

            for (uint32_t field = 1; field < 6; field++) {
                poses.cameras.Add(DataMgrGetFloat(manager, field));
            }
        }
    }

    for (uint32_t i = 0; i < data.ribbons.size(); i++) {
        const M2ModelRibbon& ribbon = model.m_ribbons[i];
        poses.emitters.Add(ribbon.m_colorTrack);
        poses.emitters.Add(ribbon.m_alphaTrack);
        poses.emitters.Add(ribbon.m_heightAboveTrack);
        poses.emitters.Add(ribbon.m_heightBelowTrack);
        poses.emitters.Add(ribbon.m_textureSlotTrack);
        poses.emitters.Add(ribbon.m_visibilityTrack);
    }

    for (uint32_t i = 0; i < data.emitters.size(); i++) {
        const M2ModelParticle& particle = model.m_particles[i];
        poses.emitters.Add(particle.m_speedTrack);
        poses.emitters.Add(particle.m_variationTrack);
        poses.emitters.Add(particle.m_latitudeTrack);
        poses.emitters.Add(particle.m_longitudeTrack);
        poses.emitters.Add(particle.m_gravityTrack);
        poses.emitters.Add(particle.m_lifeTrack);
        poses.emitters.Add(particle.m_emissionRateTrack);
        poses.emitters.Add(particle.m_widthTrack);
        poses.emitters.Add(particle.m_lengthTrack);
        poses.emitters.Add(particle.m_zsourceTrack);
        poses.emitters.Add(particle.m_visibilityTrack);
        poses.emitters.Add(particle.m_emitting);
        // Not whether it is active: that is so as long as a particle lives, which chance decides.
        poses.emitters.Add(particle.m_burstFired);
    }

    for (uint32_t i = 0; i < skeleton.attachments.size(); i++) {
        const uint32_t id = skeleton.attachments[i].id;
        poses.attachments.Add(model.m_attachments[i]);

        // Two may have one id: the first is found.
        if (model.HasAttachment(id)) {
            poses.attachments.Add(model.GetAttachmentPosition(id));
            poses.attachments.Add(model.GetAttachmentWorldTransform(id));
            poses.attachments.Add(model.GetAttachmentWorldScale(id));
        }
    }

    for (const ModelEvent& event : data.events) {
        poses.events.Add(model.GetEventPosition(event.id));
        poses.events.Add(model.GetEventWorldTransform(event.id));
    }

    AddBox(poses.bounds, model.GetCurrentBoundingBox());
    AddSphere(poses.bounds, model.GetCurrentBoundingSphere());
}

/// Whether an event comes in every sequence of an id, in the keys that are here.
bool HasMoments(const CM2Shared& shared, const ModelData& data, uint32_t sequenceId, uint32_t eventId) {
    const auto event = std::find_if(data.events.begin(), data.events.end(), [eventId](const ModelEvent& one) { return one.id == eventId; });
    const std::span<const ModelSequence> sequences = data.skeleton->sequences;

    for (uint32_t i = 0; i < sequences.size(); i++) {
        if (sequences[i].id != sequenceId) {
            continue;
        }

        const ModelSequenceKeys* const late = shared.GetSequenceKeys(i);

        if (event->enabled.loop != ModelTrackBase::NO_LOOP || i >= event->enabled.sequences.size() || (late ? late->times[event->enabled.slot] : event->enabled.sequences[i]).empty()) {
            return false;
        }
    }

    return true;
}

/// What does not change with the time.
void AddStill(Poses& poses, CM2Model& model, const ModelData& data) {
    const SkeletonData& skeleton = *data.skeleton;
    AddBox(poses.bounds, model.GetBoundingBox());
    AddSphere(poses.bounds, model.GetBoundingSphere());
    AddBox(poses.bounds, model.GetMaxBoundingBoxPlusAttachments());
    AddSphere(poses.bounds, model.GetMaxBoundingSpherePlusAttachments());

    C44Matrix turned;
    turned.Translate(C3Vector(3.0f, -2.0f, 0.5f));
    const float sizes[] = { 0.6f, 4.0f, 1000.0f };

    for (const float size : sizes) {
        CAaBox box;
        box.b = C3Vector(-size, -size, -size);
        box.t = C3Vector(size, size, size);
        TSGrowableArray<CFacet> facets;
        model.GetCollisionFacets(box, turned, facets);
        poses.collision.Add(facets.m_count);

        for (uint32_t i = 0; i < facets.m_count; i++) {
            for (const C3Vector& vertex : facets.m_data[i].vertices) {
                poses.collision.Add(vertex);
            }
        }
    }

    for (uint32_t id = 0; id < 40; id++) {
        poses.play.Add(model.HasBone(id));

        if (model.HasBone(id)) {
            poses.bones.Add(model.GetBonePivot(id));
        }

        poses.attachments.Add(model.HasAttachment(id));

        if (model.HasAttachment(id)) {
            poses.attachments.Add(model.GetAttachmentPivot(id));
        }

        poses.cameras.Add(model.HasCamera(id));
    }

    for (uint32_t id = 0; id < 510; id++) {
        poses.sequences.Add(model.HasSequence(id));
        poses.sequences.Add(model.ResolveSequenceFallback(id));
        poses.sequences.Add(model.GetSequenceVariationCount(id));
    }

    for (const ModelSequence& sequence : skeleton.sequences) {
        M2SequenceInfo info = {};
        model.GetSequenceInfo(sequence.id, sequence.variation, info);
        // Without the bits that say whether its keys are there.
        poses.sequences.Add(info.m_flags & ~0x30u);
        poses.sequences.Add(info.m_duration);
        poses.sequences.Add(info.m_moveSpeed);
        AddBox(poses.sequences, info.m_bounds);
        poses.sequences.Add(info.m_center);
        poses.sequences.Add(info.m_radius);
        poses.sequences.Add(info.m_animId);
        poses.sequences.Add(info.m_fallbackMode);

        for (const ModelEvent& event : data.events) {
            // The original reads what lies there for an event that never comes in the sequence, or whose moments are not read yet.
            if (HasMoments(*model.m_shared, data, sequence.id, event.id)) {
                poses.events.Add(model.GetEventSequenceTime(sequence.id, event.id));
            }
        }
    }

    for (const ModelEvent& event : data.events) {
        poses.events.Add(model.HasEvent(event.id));
        poses.events.Add(model.GetEventPivot(event.id));
    }
}

void Step(CM2Scene& scene, CM2Model& model, uint32_t delta) {
    model.SetAnimating(1);
    scene.AdvanceTime(delta);
    scene.Animate(C3Vector(0.0f, 0.0f, 0.0f));
}

/// Plays the model and writes its line. @return    seconds of its frames alone, without what is asked of it
double Play(CM2Scene& scene, CM2Model& model, const std::string& name, FILE* file) {
    const ModelData& data = *model.m_shared->GetModelData();
    const std::span<const ModelSequence> sequences = data.skeleton->sequences;
    Poses poses;
    s_poses = &poses;
    model.SetEventCallback(OnEvent, 0);
    model.SetSequenceCallback(OnSequence, 0);
    model.SetWorldTransform(C3Vector(12.0f, -7.0f, 3.0f), 0.7f, 1.3f);
    AddStill(poses, model, data);
    Step(scene, model, 10);
    AddFrame(poses, model, data);
    const size_t every = std::max<size_t>((sequences.size() + MOST_SEQUENCES - 1) / MOST_SEQUENCES, 1);

    for (size_t i = 0; i < sequences.size(); i += every) {
        const ModelSequence& sequence = sequences[i];
        const uint32_t start = i % 3 == 2 ? sequence.duration / 2 : 0;
        const float speed = i % 5 == 4 ? 0.7f : 1.0f;
        model.SetBoneSequence(M2_KEY_BONE_NONE, sequence.id, sequence.variation, start, speed, 1, 1);

        // The upper body plays another one meanwhile.
        if (i % 4 == 1 && model.HasBone(KEY_BONE_SPINE_LOW)) {
            // Two files on their way at once may arrive in any order.
            FinishReads();
            const ModelSequence& other = sequences[(i * 7 + 3) % sequences.size()];
            model.SetBoneSequence(KEY_BONE_SPINE_LOW, other.id, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
        } else if (i % 4 == 3 && model.HasBone(KEY_BONE_SPINE_LOW)) {
            model.UnsetBoneSequence(KEY_BONE_SPINE_LOW, 1, 1);
        }

        if (i % 6 == 5 && model.HasBone(KEY_BONE_HEAD)) {
            C44Matrix turn;
            turn.Translate(C3Vector(0.0f, 0.1f, 0.0f));
            model.SetBoneProceduralTransform(KEY_BONE_HEAD, turn);
        }

        for (size_t k = 0; k < std::size(STEPS); k++) {
            // The keys of the sequence arrive after it has begun, as in the game, and always at the same moment.
            if (k == 2) {
                FinishReads();
            }

            Step(scene, model, STEPS[k]);
            AddFrame(poses, model, data);
        }

        M2BoneSequenceInfo info = {};
        poses.sequences.Add(model.GetBoneSequenceInfo(M2_KEY_BONE_NONE, info));
        poses.sequences.Add(info.m_sequenceId);
        poses.sequences.Add(info.m_time);
        poses.sequences.Add(info.m_startTime);
        poses.sequences.Add(info.m_endTime);
        poses.sequences.Add(info.m_finished);
    }

    AddStill(poses, model, data);
    const double begin = ClockRealSeconds();

    for (uint32_t i = 0; i < FRAMES_TIMED; i++) {
        Step(scene, model, 17);
    }

    const double seconds = ClockRealSeconds() - begin;
    const std::pair<const char*, const Hash*> parts[] = {
        { "bones", &poses.bones }, { "play", &poses.play }, { "colors", &poses.colors }, { "textures", &poses.textures },
        { "lights", &poses.lights }, { "cameras", &poses.cameras }, { "emitters", &poses.emitters }, { "attachments", &poses.attachments },
        { "events", &poses.events }, { "calls", &poses.calls }, { "bounds", &poses.bounds }, { "collision", &poses.collision },
        { "sequences", &poses.sequences },
    };
    fprintf(file, "%s\t%u bones\t%zu sequences\t%u events", name.c_str(), data.skeleton->bones.Count(), sequences.size(), poses.eventCount);

    for (const auto& [kind, hash] : parts) {
        fprintf(file, "\t%s %016llx", kind, static_cast<unsigned long long>(hash->Value()));
    }

    fprintf(file, "\n");
    model.SetEventCallback(nullptr, 0);
    model.SetSequenceCallback(nullptr, 0);
    return seconds;
}

} // namespace

bool ModelPosesPaint(uint32_t every, const std::string& out) {
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, { 0x40, 0x40, 0x40, 0xFF });
    FILE* const file = fopen(out.c_str(), "wb");

    if (!file) {
        printf("cannot write %s\n", out.c_str());
        return false;
    }

    CM2Scene* const scene = M2CreateScene();
    // One thread: the numbers the game draws by chance come from a row each thread has of its own.
    scene->m_cache->m_flags &= ~CM2Cache::CACHE_FLAGS::CACHE_ANIMATION_THREADS;
    std::vector<std::string> names;
    StartupListFiles(".m2", names);
    std::sort(names.begin(), names.end());
    uint32_t played = 0;
    uint32_t newer = 0;
    uint32_t refused = 0;
    double seconds = 0.0;

    for (size_t i = 0; i < names.size(); i += every) {
        // The emitters take their numbers when the file is ready: they must not depend on the model before.
        srand(static_cast<unsigned>(i));
        CM2Model* const model = scene->CreateModel(names[i].c_str(), 0);

        if (!model) {
            continue;
        }

        FinishReads();

        if (model->m_shared->GetLoadState() != ModelLoadState::Ready) {
            refused++;
            fprintf(file, "%s\trefused\n", names[i].c_str());
        } else if (!model->m_shared->Model().skeleton->bones.Count()) {
            newer++;
        } else {
            srand(static_cast<unsigned>(i));
            seconds += Play(*scene, *model, names[i], file);
            played++;
        }

        model->Release();
        FinishReads();
        scene->m_cache->GarbageCollect(TRUE);

        if (played % 500 == 0) {
            fflush(file);
        }
    }

    fclose(file);
    printf("%zu models: %u played, %u refused, %u newer or without bones; %.3f s to animate each %u times\n", names.size(), played, refused, newer, seconds, FRAMES_TIMED);
    return true;
}
