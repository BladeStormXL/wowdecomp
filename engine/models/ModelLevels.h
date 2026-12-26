#pragma once

#include <cstdint>

struct ModelData;

/**
 * The levels of detail of the models of the newer files. A model is always loaded whole first; its lower levels are read when they are
 * first wanted, and until one is there the model stays as it is shown: it is never missing, and nothing waits for it.
 *
 * CM2Scene::ChooseLevels chooses once a frame for the models of the world, before they are animated. A model shows a level by pointing at
 * another CM2Shared (CM2Shared::m_whole), so what draws, casts shadows or is clicked needs to know nothing of it. The sections of a level
 * are those of the whole model, one for one: what a model hides stays hidden.
 *
 * What a model points at is what the main view shows. Another view of the same frame finds its own level with CM2Model::LevelIn, and the
 * file of it with CM2Shared::AskLevel, whose skin, vertices and draws it draws the bones of the model with. It changes nothing of the model.
 */

/// How many levels of detail a file has below the whole model: none for a stock one.
uint32_t LowerLevelCount(const ModelData& model);
