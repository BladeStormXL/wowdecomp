#include "tools/render-bench/Entities.h"

#include <cstdio>
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/data/db/DBClient.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/entities/objects/Object_C.h"
#include "game/world/lighting/PlayerLamp.h"
#include "game/world/map/CMap.h"
#include "game/world/map/MapEntity.h"
#include "game/world/map/Types.h"
#include "game/world/World.h"

// See Entities.h.

struct Entity {
    Creature creature;
    float scale;
    float height;
    CM2Model* model;
    CMapEntity* object;
    bool placed; // The world knows where it is.
};

/** How far above and under the given height the ground is looked for. */
static const float GROUND_RANGE = 2.5f;

static std::vector<Entity> s_entities;
static uint32_t s_drawn;
static uint32_t s_culled;
static LampBearer s_bearer = LampBearer::None;

/** The part of CGWorldFrame::ObjectEnumProc that every object has: its transform, visible or not. */
static int32_t UpdateEntity(void* param, uint32_t flags, uint64_t param64, uintptr_t param32) {
    const Entity& entity = s_entities[param32];
    entity.model->SetWorldTransform(entity.creature.position, entity.creature.facing, entity.scale);

    if (flags & MAP_OBJECT_FUNC_VISIBLE) {
        s_drawn++;
    } else {
        s_culled++;
    }

    return 1;
}

void EntitiesBearLamp(LampBearer bearer) {
    s_bearer = bearer;
}

bool EntitiesCreate(const std::vector<Creature>& creatures) {
    // Their indices are the callback's parameters.
    s_entities.reserve(creatures.size());

    for (const Creature& creature : creatures) {
        const CreatureDisplayRow* display = CreatureLooks::FindDisplay(creature.display);
        const CreatureModelRow* data = display ? CreatureLooks::ModelOf(*display) : nullptr;

        if (!data || display->extendedDisplayInfoId) {
            printf("creature display %d does not exist or needs a composed skin\n", creature.display);
            return false;
        }

        Entity entity = { creature, creature.scale * display->modelScale * data->modelScale, data->collisionHeight, nullptr, nullptr, false };
        entity.model = World::s_m2Scene->CreateModel(data->modelName, 0);

        if (!entity.model) {
            printf("no model %s\n", data->modelName);
            return false;
        }

        CCharacterComponent::ReplaceMonsterSkin(entity.model, display, data);
        entity.object = CMap::ObjectCreate(entity.model, UpdateEntity, nullptr, 0, s_entities.size(), MAP_OBJECT_CREATE_FLAG_USE_CHARACTER_AMBIENT);
        s_entities.push_back(entity);
    }

    return true;
}

void EntitiesPlace() {
    for (Entity& entity : s_entities) {
        Creature& creature = entity.creature;
        CM2Model* model = entity.model;
        model->WaitForLoad(nullptr);

        const CreatureDisplayRow* display = CreatureLooks::FindDisplay(creature.display);
        CCharacterComponent::ApplyMonsterGeosets(model, display);

        ItemDisplayInfoRec weapon;

        if (creature.weapon && g_itemDisplayInfoDB.GetRecord(creature.weapon, &weapon)) {
            CCharacterComponent::AddHandItem(model, &weapon, INVSLOT_MAINHAND, SHEATHE_NONE, false, false, true, 0);

            for (CM2Model* child = model->m_attachList; child; child = child->m_attachNext) {
                child->WaitForLoad(nullptr);
            }
        }

        // The start of the animation is fixed here and not when the model came in, which changes from run to run.
        model->SetBoneSequence(M2_KEY_BONE_NONE, creature.animation, 0, creature.phase, 1.0f, 0, 1);

        float ground;

        if (CMap::QueryHeight(creature.position, GROUND_RANGE, &ground)) {
            creature.position.z = ground;
        } else {
            printf("no ground under creature %d at %.1f %.1f %.1f\n", creature.display, creature.position.x, creature.position.y, creature.position.z);
        }

        // As CGUnit_C::UpdateWorldObject.
        C44Matrix matrix;
        matrix.Translate(creature.position);
        matrix.RotateAroundZ(creature.facing);
        matrix.Scale(entity.scale);
        CAaBox box = model->GetMaxBoundingBoxPlusAttachments();
        CAaSphere sphere = model->GetMaxBoundingSpherePlusAttachments();
        C3Vector center(0.0f, 0.0f, entity.height * 0.5f);
        CMap::ObjectUpdate(entity.object, matrix, box, sphere, center, false, 0xFFFFFFFF);
        entity.placed = true;
    }

    if (s_bearer != LampBearer::None && !s_entities.empty()) {
        const Entity& first = s_entities.front();
        PlayerLamp::StandAt(first.creature.position, first.creature.facing, s_bearer == LampBearer::First ? first.model : nullptr);
    }
}

void EntitiesDestroy() {
    if (s_bearer != LampBearer::None && !s_entities.empty()) {
        PlayerLamp::StandAt(s_entities.front().creature.position, s_entities.front().creature.facing);
    }

    for (Entity& entity : s_entities) {
        World::ObjectDestroy(entity.object);
        entity.model->Release();
    }

    s_entities.clear();
}

EntityCounts EntitiesCount() {
    return { s_drawn, s_culled, static_cast<uint32_t>(s_entities.size()) - s_drawn - s_culled };
}

void EntitiesUpdate() {
    s_drawn = 0;
    s_culled = 0;

    // The game does it for each of its units: their light goes to that of the place in a moment. One
    // that has no place yet is left alone: the world would look for the ground under it outside of the map.
    for (const Entity& entity : s_entities) {
        if (entity.placed) {
            World::TickObject(entity.object);
        }
    }
}
