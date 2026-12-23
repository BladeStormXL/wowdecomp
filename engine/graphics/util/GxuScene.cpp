#include "engine/graphics/util/GxuScene.h"

GxuScene::~GxuScene() {
    STORM_ASSERT(m_sceneObjects.Count()==0);
}

void GxuScene::Clear() {
    for (uint32_t i = 0; i < this->m_sceneObjects.Count(); i++) {
        this->m_sceneObjects[i]->Release();
    }

    this->m_sceneObjects.SetCount(0);
}

void GxuScene::Update(uint32_t time) {
    if (!this->m_lastUpdateTime) {
        this->m_lastUpdateTime = time;
    }

    uint32_t count = this->m_sceneObjects.Count();
    uint32_t removed = 0;
    uint32_t index = 0;
    float elapsed = static_cast<float>(time - this->m_lastUpdateTime) / 1000.0f;

    if (count) {
        while (true) {
            if (removed) {
                this->m_sceneObjects[index] = this->m_sceneObjects[index + removed];
            }

            GxuSceneObject* object = this->m_sceneObjects[index];

            if (object->IsAlive()) {
                object->Update(elapsed);
                index++;
            } else {
                object->Release();
                count--;
                removed++;
            }

            if (index >= count) {
                break;
            }
        }
    }

    this->m_sceneObjects.SetCount(count);
    this->m_lastUpdateTime = time;
}

void GxuScene::Render() {
    for (uint32_t i = 0; i < this->m_sceneObjects.Count(); i++) {
        this->m_sceneObjects[i]->Render();
    }
}

