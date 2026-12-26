#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct SkeletonData;

/// A texture given to an extra model.
struct ExtraModelTexture {
    /// ModelTexture::kind.
    uint32_t kind = 0;
    /// The path of its file. Empty: the look has none for this kind, and it is `plain` all over.
    std::string file;
    /// All channels of the texture, without a file: 0 where the model adds it, 128 where it multiplies twice by it, 255 where it multiplies by
    /// it leaves what it is laid over as it is.
    uint8_t plain = 0;

    bool operator==(const ExtraModelTexture&) const = default;
};

/**
 * A model that the look of a character adds to its body: horns, a blindfold, a piece of armour. The bones of the body move it.
 */
struct ExtraModel {
    /// The number of its file: WorldFileNames.
    uint32_t file = 0;
    /// The sections it shows, by ModelSection::id. The others are hidden; one the file does not have shows nothing.
    std::vector<uint32_t> sections;
    /// The other kinds it needs are those of the body.
    std::vector<ExtraModelTexture> textures;

    /// Whether the same model may show both: only the sections may differ.
    bool IsSameModel(const ExtraModel& other) const {
        return this->file == other.file && this->textures == other.textures;
    }
};

/**
 * The bones of an extra model, by their numbers, as bones of a body.
 *
 * The files number the bones of one skeleton in other orders and leave some out, but keep their names. A bone takes the matrix
 * of the bone with its name whole: that matrix moves a point from where it is in the model at rest, where the two files have
 * both the bone and what hangs on it.
 */
struct ExtraModelBones {
    /// Follows the body itself.
    static constexpr uint16_t BODY = 0xFFFF;

    /// A bone the body does not have goes with the nearest of its parents that the body has.
    std::vector<uint16_t> ofBody;
    /// Every bone has the number it has in the body.
    bool isSameOrder = false;

    /**
     * Matches the bones by name. Done once for all the models of the same two files. On the main thread.
     */
    static std::shared_ptr<const ExtraModelBones> Of(const SkeletonData& model, const SkeletonData& body);
};

/** What a model has while it is an extra one of another: CM2Model::SetExtraModels. */
struct ExtraModelOnBody {
    ExtraModel model;
    /// Null until the files of both are read.
    std::shared_ptr<const ExtraModelBones> bones;
};
