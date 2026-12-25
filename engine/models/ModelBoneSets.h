#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>
#include "engine/math/C44Matrix.h"

class CAsyncObject;

/**
 * A file of poses of bones (.bone), as the bones of a model use it: a matrix by the number of a bone in its skeleton. It is
 * read once for all the models that wear it, and goes with the last of them.
 *
 * A matrix is the scale, the rotation and the move of the bone about its own pivot, along the axes of the model. It comes
 * after the scale and the rotation that the bone is animated with, and its move is added to theirs. A bone that hangs
 * from a posed one follows it.
 */
class ModelBoneSetFile {
    public:
    /**
     * The file of a number. On the main thread; the file is read on another one.
     *
     * @return    never null: one that is missing or refused moves no bone, and is said in the log of the device each time it is read:
     *            when a model wears it and none did
     */
    static std::shared_ptr<ModelBoneSetFile> Of(uint32_t number);

    explicit ModelBoneSetFile(uint32_t number);
    ~ModelBoneSetFile();
    ModelBoneSetFile(const ModelBoneSetFile&) = delete;
    ModelBoneSetFile& operator=(const ModelBoneSetFile&) = delete;

    uint32_t Number() const {
        return this->m_number;
    }

    /** Whether the read is over, for good or not. Never changes while bones are animated. */
    bool IsRead() const {
        return !this->m_reading;
    }

    /** Waits for the read. On the main thread. */
    void Wait() const;

    /** The matrix of a bone, or null for one the file leaves as it is. Any number may be asked for. */
    const C44Matrix* Find(uint32_t bone) const {
        const uint16_t place = bone < this->m_places.size() ? this->m_places[bone] : 0;
        return place ? &this->m_matrices[place - 1] : nullptr;
    }

    private:
    struct Load;

    const uint32_t m_number;
    CAsyncObject* m_reading = nullptr;
    /// By bone: 0, or one more than the place of its matrix.
    std::vector<uint16_t> m_places;
    std::vector<C44Matrix> m_matrices;

    void Start(const std::shared_ptr<ModelBoneSetFile>& self);
    /// On a thread that parses: touches nothing but the load.
    static void Parse(void* load);
    /// On the main thread, once the read is over.
    static void Finish(void* load);
};

/**
 * The poses that a look gives to the bones of one model: a list of files, in their order. While the files of another list
 * are read, those the model has stay.
 */
class ModelBoneSets {
    public:
    /** Asks for a list of files. On the main thread. Costs nothing when it is the one that was asked for last. */
    void Ask(std::span<const uint32_t> files);

    /** Takes the list that was asked for last, once all its files are read. Before the bones are animated, on their thread. */
    void Update();

    /**
     * Whether the files that were asked for last are read.
     *
     * @param wait    waits for them; on the main thread
     */
    bool AreRead(bool wait) const;

    /** The matrix of a bone, or null. The last file of the list that has one for the bone gives it. */
    const C44Matrix* Find(uint32_t bone) const {
        for (size_t i = this->m_worn.size(); i--;) {
            if (const C44Matrix* matrix = this->m_worn[i]->Find(bone)) {
                return matrix;
            }
        }

        return nullptr;
    }

    private:
    using Files = std::vector<std::shared_ptr<ModelBoneSetFile>>;

    Files m_worn;
    /// Those that take their place once they are read; empty when there are none.
    Files m_next;
};
