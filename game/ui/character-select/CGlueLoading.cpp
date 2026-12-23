#include "game/ui/character-select/CGlueLoading.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/models/M2Model.h"
#include "engine/platform/TimeManager.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/app/LoadingScreen.h"

uint32_t CGlueLoading::m_loadStartTime;

uint32_t CGlueLoading::m_loadCompleteTime;

int32_t CGlueLoading::m_loadState;

float CGlueLoading::m_startProgress;

float CGlueLoading::m_loadProgress;

float CGlueLoading::ComputeLoadProgress(CCharacterComponent* component, int64_t& loaded, int64_t& total) {
    loaded = 0;
    total = 0;

    if (component) {
        component->ComputeLoadProgress(loaded, total);
        component->m_data.model2->ComputeLoadProgress(loaded, total);

        if (total) {
            return static_cast<float>(loaded) / static_cast<float>(total);
        }
    }

    return 0.0f;
}

int32_t CGlueLoading::Idle(CCharacterComponent* component) {
    uint32_t time = OsGetAsyncTimeMs();
    float elapsed = (time - CGlueLoading::m_loadStartTime) * 0.001f;
    CGlueLoading::m_loadStartTime = time;

    switch (CGlueLoading::m_loadState) {
        case CGlueLoading::LOAD_STATE_LOADING: {
            int64_t loaded;
            int64_t total;
            float progress = CGlueLoading::ComputeLoadProgress(component, loaded, total);

            CGlueLoading::m_loadProgress += elapsed * 0.25f;

            if (CGlueLoading::m_loadProgress > progress) {
                CGlueLoading::m_loadProgress = progress;
            }

            bool done = false;

            if (loaded == total) {
                CGlueLoading::m_loadState = CGlueLoading::LOAD_STATE_FINISHING;
                CGlueLoading::m_loadCompleteTime = time + 250;
                done = true;
            }

            if (component) {
                CM2Model* model = component->m_data.model2;

                if (model->m_attachParent) {
                    model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED) | (done << M2_BITS::M2_BIT_ATTACHED_DRAW_ENABLED);
                } else {
                    model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_DRAW_ENABLED) | (done << M2_BITS::M2_BIT_DRAW_ENABLED);
                }

                if (model->m_attachParent) {
                    model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED) | (done << M2_BITS::M2_BIT_ATTACHED_PARTICLES_ENABLED);
                } else {
                    model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_PARTICLES_ENABLED) | (done << M2_BITS::M2_BIT_PARTICLES_ENABLED);
                }
            }

            LoadingScreenMiniUpdate((CGlueLoading::m_loadProgress - CGlueLoading::m_startProgress) / (1.0f - CGlueLoading::m_startProgress));
            break;
        }

        case CGlueLoading::LOAD_STATE_FINISHING: {
            CGlueLoading::m_loadProgress += elapsed * 4.0f;

            if (CGlueLoading::m_loadProgress > 1.0f) {
                CGlueLoading::m_loadProgress = 1.0f;
            }

            LoadingScreenMiniUpdate((CGlueLoading::m_loadProgress - CGlueLoading::m_startProgress) / (1.0f - CGlueLoading::m_startProgress));

            if (time > CGlueLoading::m_loadCompleteTime) {
                LoadingScreenMiniDisable();
                CGlueLoading::m_loadState = CGlueLoading::LOAD_STATE_DONE;
            }

            break;
        }

        default: {
            break;
        }
    }

    return 1;
}

void CGlueLoading::StartLoad(CCharacterComponent* component, BOOL keepProgress) {
    if (SFile::IsTrial()) {
        int64_t loaded;
        int64_t total;
        float progress = CGlueLoading::ComputeLoadProgress(component, loaded, total);

        if (loaded == total) {
            LoadingScreenMiniDisable();
            CGlueLoading::m_loadState = CGlueLoading::LOAD_STATE_DONE;
        } else {
            if (component) {
                CM2Model* model = component->m_data.model2;

                if (model->m_attachParent) {
                    model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED;
                } else {
                    model->m_runtimeFlags &= ~M2_FLAGS::M2_DRAW_ENABLED;
                }

                if (model->m_attachParent) {
                    model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED;
                } else {
                    model->m_runtimeFlags &= ~M2_FLAGS::M2_PARTICLES_ENABLED;
                }
            }

            CGlueLoading::m_startProgress = keepProgress ? progress : 0.0f;
            CGlueLoading::m_loadProgress = progress;
            CGlueLoading::m_loadState = CGlueLoading::LOAD_STATE_LOADING;
            CGlueLoading::m_loadStartTime = OsGetAsyncTimeMs();
        }
    } else {
        if (component) {
            component->RenderPrep(1);
            component->m_data.model2->IsDrawable(1, 1);
        }

        CGlueLoading::m_loadState = CGlueLoading::LOAD_STATE_DONE;
    }
}
