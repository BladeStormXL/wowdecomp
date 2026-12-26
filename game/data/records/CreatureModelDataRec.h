#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class CreatureModelDataRec {
    public:
    enum MODEL_FLAGS : int32_t {
        NO_FOOTPRINT_PARTICLES = 0x1,
        NO_BREATH_PARTICLES = 2,
        IS_PLAYER_MODEL = 0x4,
        NO_TORSO_SPLIT = 0x8,
        NO_ATTACHED_WEAPONS = 0x10, // Also gates hand-bound spell effects.
        NO_FOOTPRINT_TRAIL_TEXTURES = 0x20,
        DISABLE_HIGHLIGHT = 0x40,
        CAN_MOUNT_WHILE_TRANSFORMED = 0x80,
        // UNKNOWN_100 = 0x100, // Reference: DisableScaleInterpolation; current use unconfirmed.
        FORCE_PROJECTED_TEXTURES = 0x200,
        CAN_JUMP_IN_PLACE_AS_MOUNT = 0x400,
        // UNKNOWN_800 = 0x800, // Unused by client.
    };

    int32_t m_ID;
    MODEL_FLAGS m_flags;
    const char* m_ModelName; // max 259 bytes: strcpy into a 260-byte path
    int32_t m_sizeClass;
    float m_modelScale;
    int32_t m_bloodID;
    int32_t m_footprintTextureID;
    float m_footprintTextureLength;
    float m_footprintTextureWidth;
    float m_footprintParticleScale;
    int32_t m_foleyMaterialID;
    int32_t m_footstepShakeSize;
    int32_t m_deathThudShakeSize;
    int32_t m_soundID;
    float m_collisionWidth;
    float m_collisionHeight;
    float m_mountHeight;
    float m_geoBoxMinX;
    float m_geoBoxMinY;
    float m_geoBoxMinZ;
    float m_geoBoxMaxX;
    float m_geoBoxMaxY;
    float m_geoBoxMaxZ;
    float m_worldEffectScale;
    float m_attachedEffectScale;
    float m_missileCollisionRadius;
    float m_missileCollisionPush;
    float m_missileCollisionRaise;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CreatureModelData.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CreatureModelDataRec::m_ID),
            &CreatureModelDataRec::m_flags,
            &CreatureModelDataRec::m_ModelName,
            &CreatureModelDataRec::m_sizeClass,
            &CreatureModelDataRec::m_modelScale,
            &CreatureModelDataRec::m_bloodID,
            &CreatureModelDataRec::m_footprintTextureID,
            &CreatureModelDataRec::m_footprintTextureLength,
            &CreatureModelDataRec::m_footprintTextureWidth,
            &CreatureModelDataRec::m_footprintParticleScale,
            &CreatureModelDataRec::m_foleyMaterialID,
            &CreatureModelDataRec::m_footstepShakeSize,
            &CreatureModelDataRec::m_deathThudShakeSize,
            &CreatureModelDataRec::m_soundID,
            &CreatureModelDataRec::m_collisionWidth,
            &CreatureModelDataRec::m_collisionHeight,
            &CreatureModelDataRec::m_mountHeight,
            &CreatureModelDataRec::m_geoBoxMinX,
            &CreatureModelDataRec::m_geoBoxMinY,
            &CreatureModelDataRec::m_geoBoxMinZ,
            &CreatureModelDataRec::m_geoBoxMaxX,
            &CreatureModelDataRec::m_geoBoxMaxY,
            &CreatureModelDataRec::m_geoBoxMaxZ,
            &CreatureModelDataRec::m_worldEffectScale,
            &CreatureModelDataRec::m_attachedEffectScale,
            &CreatureModelDataRec::m_missileCollisionRadius,
            &CreatureModelDataRec::m_missileCollisionPush,
            &CreatureModelDataRec::m_missileCollisionRaise);
    }
};
