#include "engine/math/cmath.h"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <new>
#include "engine/ui/animations/CSimpleAnim.h"
#include "engine/base/Status.h"
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/ui/animations/CSimpleAnimGroup.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/FrameXML.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/ui/xml/LoadListener.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"
#include "engine/ui/animations/CSimpleAlphaAnim.h"
#include "engine/base/Coordinate.h"
#include "engine/ui/animations/CSimplePathAnim.h"
#include "engine/ui/animations/CSimpleRotationAnim.h"
#include "engine/ui/animations/CSimpleScaleAnim.h"
#include "engine/ui/animations/CSimpleTranslationAnim.h"
#include "engine/ui/animations/CSimpleControlPoint.h"
#include "engine/math/C2Vector.h"

int32_t CSimpleAnim::s_metatable = LUA_NOREF;

int32_t CSimpleAnim::s_objectType;

const char* const CSimpleAnim::s_objectTypeName = "Animation";

int32_t CSimpleAnim::GetObjectType() {
    if (!CSimpleAnim::s_objectType) {
        CSimpleAnim::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimpleAnim::s_objectType;
}

CSimpleAnimSCurveSmoother::CSimpleAnimSCurveSmoother() {
    this->m_in = 0.0f;
    this->m_out = 0.0f;
}

void CSimpleAnimSCurveSmoother::SetWeights(float in, float out) {
    this->m_in = in < 0.0f ? 0.0f : (in < 1.0f ? in : 1.0f);
    this->m_out = out < 0.0f ? 0.0f : (out < 1.0f ? out : 1.0f);
}

float CSimpleAnimSCurveSmoother::GetSmoothProgress(float progress) {
    if (fabsf(this->m_in) >= 0.001f && fabsf(this->m_out) >= 0.001f) {
        return 0.5f - cosf(progress * PI) * 0.5f;
    }

    if (fabsf(this->m_in) >= 0.001f) {
        return 1.0f - cosf(progress * HALF_PI);
    }

    if (fabsf(this->m_out) >= 0.001f) {
        return cosf((progress + 1.0f) * HALF_PI) * -1.0f;
    }

    return progress;
}

FrameScript_Object::ScriptIx* CSimpleAnim::GetScriptByName(const char* name, FrameScript_Object::ScriptData& data) {
    FrameScript_Object::ScriptIx* script = this->FrameScript_Object::GetScriptByName(name, data);

    if (script) {
        return script;
    }

    if (!SStrCmpI(name, "OnLoad", STORM_MAX_STR)) {
        return &this->m_onLoad;
    }

    if (!SStrCmpI(name, "OnPlay", STORM_MAX_STR)) {
        return &this->m_onPlay;
    }

    if (!SStrCmpI(name, "OnPause", STORM_MAX_STR)) {
        return &this->m_onPause;
    }

    if (!SStrCmpI(name, "OnStop", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,requested) %s end";
        return &this->m_onStop;
    }

    if (!SStrCmpI(name, "OnFinished", STORM_MAX_STR)) {
        return &this->m_onFinished;
    }

    if (!SStrCmpI(name, "OnUpdate", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,elapsed) %s end";
        return &this->m_onUpdate;
    }

    return nullptr;
}

void CSimpleAnim::GetScriptTime(lua_State* L, double* time, uint32_t* calls) {
    this->FrameScript_Object::GetScriptTime(L, this->m_onLoad, time, calls);
    this->FrameScript_Object::GetScriptTime(L, this->m_onPlay, time, calls);
    this->FrameScript_Object::GetScriptTime(L, this->m_onPause, time, calls);
    this->FrameScript_Object::GetScriptTime(L, this->m_onStop, time, calls);
    this->FrameScript_Object::GetScriptTime(L, this->m_onFinished, time, calls);
    this->FrameScript_Object::GetScriptTime(L, this->m_onUpdate, time, calls);
}

void CSimpleAnim::SetSmoothProgress(float progress) {
    this->m_smoothProgress = progress;
}

void CSimpleAnim::SetMaxFramerate(float framerate) {
    if (framerate > 0.0001f) {
        this->m_maxFramerate = framerate;
        this->m_frameInterval = 1.0f / framerate;
    } else {
        this->m_maxFramerate = 0.0f;
        this->m_frameInterval = 0.0f;
    }
}

bool CSimpleAnim::GetSmoothing(float& in, float& out) {
    if (this->m_smoother) {
        in = this->m_smoother->m_in;
        out = this->m_smoother->m_out;
        return true;
    }

    in = 0.0f;
    out = 0.0f;
    return false;
}

void CSimpleAnim::RunOnUpdateScript(float elapsedSec) {
    STORM_ASSERT(!(m_flags & SIMPLEANIM_FLAG_IS_LOADING));
    if (this->m_onUpdate.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushnumber(L, elapsedSec);
        this->RunScript(this->m_onUpdate, 1, nullptr);
    }
}

void CSimpleAnim::LoadXML_Scripts(XMLNode* node, CStatus* status) {
    lua_State* L = FrameScript_GetContext();

    for (XMLNode* child = node->m_child; child; child = child->m_next) {
        const char* body = child->m_body;
        const char* scriptName = child->m_name.m_str;

        FrameScript_Object::ScriptData data;
        data.m_wrapper = "return function(self) %s end";

        FrameScript_Object::ScriptIx* script = this->GetScriptByName(scriptName, data);

        if (!script) {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s %s: Unknown script element %s", this->GetObjectTypeName(), name ? name : "<unnamed>", scriptName);
            continue;
        }

        if (script->m_luaRef) {
            luaL_unref(L, LUA_REGISTRYINDEX, script->m_luaRef);
        }

        if (!child->m_userData && body && *body) {
            char functionName[1024];
            SStrPrintf(functionName, sizeof(functionName), "*:%s", scriptName);

            void* mem = SMemAlloc(sizeof(FrameScriptFunctionRef), __FILE__, __LINE__, 0);
            child->m_userData = mem ? new (mem) FrameScriptFunctionRef(FrameScript_CompileFunction(functionName, data.m_wrapper, body, status)) : nullptr;
        }

        const char* function = child->GetAttributeByName("function");

        if (function && *function) {
            lua_pushstring(L, function);
            lua_rawget(L, LUA_GLOBALSINDEX);
            int32_t ref = luaL_ref(L, LUA_REGISTRYINDEX);

            if (ref == -1) {
                const char* name = this->GetName();
                status->Add(STATUS_WARNING, "%s %s: Unknown function %s in element %s", this->GetObjectTypeName(), name ? name : "<unnamed>", function, scriptName);
                script->m_luaRef = 0;
            } else {
                script->m_luaRef = ref;
            }
        } else if (child->m_userData) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, static_cast<FrameScriptFunctionRef*>(child->m_userData)->m_function);
            script->m_luaRef = luaL_ref(L, LUA_REGISTRYINDEX);
        } else {
            script->m_luaRef = 0;
        }

        script->m_tainted = nullptr;
    }
}

void CSimpleAnim::PostLoadXML(XMLNode* node, CStatus* status) {
    this->m_flags ^= ANIM_FLAGS::SIMPLEANIM_FLAG_IS_LOADING;

    if (LoadListener::Whole(this, node, status)) {
        this->RunOnLoadScript();
    }
}

void CSimpleAnim::Pause() {
    this->m_group->Pause();

    if (this->m_playState == CSimpleAnim::ANIM_PLAY_STATE::STATE_PLAYING) {
        this->m_playState = CSimpleAnim::ANIM_PLAY_STATE::STATE_PAUSED;

        STORM_ASSERT(!(m_flags & SIMPLEANIM_FLAG_IS_LOADING));
        if (this->m_onPause.m_luaRef) {
            this->RunScript(this->m_onPause, 0, nullptr);
        }
    }
}

bool CSimpleAnim::IsDelaying() {
    if (this->m_progressWithDelay <= 0.0f || this->m_progressWithDelay >= 1.0f) {
        return false;
    }

    float total = this->m_endDelay + this->m_duration + this->m_startDelay;

    if (fabsf(total) < 0.00000023841858f) {
        return false;
    }

    if (this->m_loopState == ANIM_LOOPSTATE_REVERSE) {
        if (this->m_endDelay > this->m_elapsed) {
            return true;
        }

        if (this->m_endDelay + this->m_duration > this->m_elapsed) {
            return false;
        }
    } else {
        if (this->m_startDelay > this->m_elapsed) {
            return true;
        }

        if (this->m_duration + this->m_startDelay > this->m_elapsed) {
            return false;
        }
    }

    return total > this->m_elapsed;
}

void CSimpleAnim::SetSmoothing(float in, float out) {
    if ((in > 0.0f && in <= 1.0f) || (out > 0.0f && out <= 1.0f)) {
        if (!this->m_smoother) {
            void* mem = SMemAlloc(sizeof(CSimpleAnimSCurveSmoother), __FILE__, __LINE__, 0);
            this->m_smoother = mem ? new (mem) CSimpleAnimSCurveSmoother() : nullptr;
        }

        if (this->m_smoother) {
            this->m_smoother->SetWeights(in, out);
        }
    }
}

CScriptRegion* CSimpleAnim::GetRegionParent() {
    return this->m_group ? this->m_group->m_region : nullptr;
}

float CSimpleAnim::UpdateProgress(float elapsedSec) {
    float prevElapsed = this->m_elapsed;
    this->m_elapsed += elapsedSec;

    float total = this->m_startDelay + this->m_endDelay + this->m_duration;
    float elapsed;

    if (total > this->m_elapsed) {
        elapsed = this->m_elapsed;
        this->m_progressWithDelay = elapsed / total;

        if (this->m_progressWithDelay > 1.0f) {
            this->m_progressWithDelay = 1.0f;
        }

        if (fabsf(this->m_duration) < 0.00000023841858f) {
            this->m_progress = 1.0f;
        } else {
            this->m_frameElapsed += elapsedSec;

            if (this->m_frameElapsed >= this->m_frameInterval) {
                float delay = this->m_loopState == ANIM_LOOPSTATE_REVERSE ? this->m_endDelay : this->m_startDelay;
                this->m_progress = (elapsed - delay) / this->m_duration;

                if (this->m_progress < 0.0f) {
                    this->m_progress = 0.0f;
                } else if (this->m_progress >= 1.0f) {
                    this->m_progress = 1.0f;
                }

                this->m_frameElapsed = 0.0f;
            }
        }
    } else {
        elapsed = total;
        this->m_progressWithDelay = 1.0f;
        this->m_progress = 1.0f;
    }

    float progress = this->m_loopState == ANIM_LOOPSTATE_REVERSE ? 1.0f - this->m_progress : this->m_progress;

    if (this->m_smoother) {
        progress = this->m_smoother->GetSmoothProgress(progress);
    }

    this->m_smoothProgress = progress;

    return elapsed - prevElapsed;
}

CSimpleAnim::~CSimpleAnim() {
    delete this->m_smoother;
}

bool CSimpleAnim::IsA(int32_t type) {
    return type == CSimpleAnim::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimpleAnim::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimpleAnim::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CScriptObject::s_objectTypeName, STORM_MAX_STR);
}

const char* CSimpleAnim::GetObjectTypeName() {
    return CSimpleAnim::s_objectTypeName;
}

int32_t CSimpleAnim::GetScriptMetaTable() {
    return CSimpleAnim::s_metatable;
}

bool CSimpleAnim::OnUpdate(float elapsedSec, float& consumed) {
    consumed = 0.0f;

    if (this->m_progressWithDelay >= 1.0f) {
        this->Apply(this->m_smoothProgress);
        return true;
    }

    if (!this->m_playState) {
        return true;
    }

    if (this->m_playState == CSimpleAnim::ANIM_PLAY_STATE::STATE_PAUSED) {
        this->Apply(this->m_smoothProgress);
        return false;
    }

    consumed = this->UpdateProgress(elapsedSec);
    this->RunOnUpdateScript(elapsedSec);
    this->Apply(this->m_smoothProgress);

    if (this->m_progressWithDelay < 1.0f) {
        return false;
    }

    STORM_ASSERT(!(m_flags & SIMPLEANIM_FLAG_IS_LOADING));
    if (this->m_onFinished.m_luaRef) {
        this->RunScript(this->m_onFinished, 0, nullptr);
    }

    return true;
}

CSimpleAnim::CSimpleAnim(CSimpleAnimGroup* group) {
    this->m_group = nullptr;
    this->unused_002C = 0;
    this->m_order = -1;
    this->m_flags = 0;
    this->m_playState = CSimpleAnim::ANIM_PLAY_STATE::STATE_STOPPED;
    this->m_loopState = 0;
    this->m_startDelay = 0.0f;
    this->m_endDelay = 0.0f;
    this->m_duration = 0.0f;
    this->m_maxFramerate = 0.0f;
    this->m_frameInterval = 0.0f;
    this->m_frameElapsed = 0.0f;
    this->m_elapsed = 0.0f;
    this->m_progressWithDelay = 0.0f;
    this->m_progress = 0.0f;
    this->m_smoother = nullptr;

    if (group) {
        this->m_group = group;
        group->m_animations.LinkToTail(this);
    }
}

bool CSimpleAnim::Play() {
    if (!this->m_group->Play()) {
        return false;
    }

    if (this->m_playState != CSimpleAnim::ANIM_PLAY_STATE::STATE_PLAYING) {
        this->m_playState = CSimpleAnim::ANIM_PLAY_STATE::STATE_PLAYING;

        if (!this->m_loopState) {
            this->m_loopState = ANIM_LOOPSTATE_FORWARD;
        }

        STORM_ASSERT(!(m_flags & SIMPLEANIM_FLAG_IS_LOADING));
        if (this->m_onPlay.m_luaRef) {
            this->RunScript(this->m_onPlay, 0, nullptr);
        }
    }

    return true;
}

void CSimpleAnim::Stop(bool requested) {
    if (!this->m_playState) {
        return;
    }

    this->m_elapsed = 0.0f;
    this->m_progressWithDelay = 0.0f;
    this->m_progress = 0.0f;
    this->m_loopState = ANIM_LOOPSTATE_NONE;
    this->m_playState = CSimpleAnim::ANIM_PLAY_STATE::STATE_STOPPED;

    STORM_ASSERT(!(m_flags & SIMPLEANIM_FLAG_IS_LOADING));
    if (this->m_onStop.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushboolean(L, requested);
        this->RunScript(this->m_onStop, 1, nullptr);
    }

    this->m_group->NotifyAnimStopped(this);
}

void CSimpleAnim::SetStartDelay(float delay, bool notify) {
    this->m_startDelay = delay;

    if (delay < 0.0f) {
        this->m_startDelay = 0.0f;
    }

    if (notify && this->m_group) {
        this->m_group->ComputeDuration();
    }
}

void CSimpleAnim::SetEndDelay(float delay, bool notify) {
    this->m_endDelay = delay;

    if (delay < 0.0f) {
        this->m_endDelay = 0.0f;
    }

    if (notify && this->m_group) {
        this->m_group->ComputeDuration();
    }
}

void CSimpleAnim::SetDuration(float duration, bool notify) {
    this->m_duration = duration;

    if (notify && this->m_group) {
        this->m_group->ComputeDuration();
    }
}

void CSimpleAnim::SetOrder(int32_t order, bool notify, bool wrap) {
    int32_t oldOrder = this->m_order;

    if (wrap) {
        this->m_order = order < 0 || order > 99 ? 0 : order;
    } else {
        this->m_order = order < 0 ? 0 : (order > 99 ? 99 : order);
    }

    if (notify && this->m_group && oldOrder != order) {
        this->m_group->NotifyOrderChanged(this, oldOrder);
    }
}

void CSimpleAnim::LoadXML(XMLNode* node, CStatus* status) {
    LoadListener::Life life(this);
    this->m_flags |= ANIM_FLAGS::SIMPLEANIM_FLAG_IS_LOADING;

    const char* inherits = node->GetAttributeByName("inherits");

    if (inherits && *inherits) {
        const char* taint;
        bool locked;
        XMLNode* inheritNode = FrameXML_AcquireHashNode(inherits, taint, locked);

        if (inheritNode) {
            if (locked) {
                status->Add(STATUS_WARNING, "Recursively inherited node: %s", inherits);
            } else {
                LoadListener::Level(this, inheritNode, status);
                FrameXML_ReleaseHashNode(inherits);

                if (life.Gone()) {
                    return;
                }
            }
        } else {
            status->Add(STATUS_WARNING, "Couldn't find inherited node: %s", inherits);
        }
    }

    const char* parentKey = node->GetAttributeByName("parentKey");

    if (parentKey && *parentKey) {
        lua_State* L = FrameScript_GetContext();
        CScriptObject* parent = this->GetScriptObjectParent();

        if (parent) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, parent->GetLuaObjectRef());
            lua_pushstring(L, parentKey);

            lua_rawgeti(L, LUA_REGISTRYINDEX, this->GetLuaObjectRef());
            lua_settable(L, -3);
            lua_settop(L, -2);
        }
    }

    const char* startDelay = node->GetAttributeByName("startDelay");

    if (startDelay && *startDelay) {
        float delay = SStrToFloat(startDelay);
        this->m_startDelay = delay;

        if (delay < 0.0f) {
            this->m_startDelay = 0.0f;
        }
    }

    const char* endDelay = node->GetAttributeByName("endDelay");

    if (endDelay && *endDelay) {
        float delay = SStrToFloat(endDelay);
        this->m_endDelay = delay;

        if (delay < 0.0f) {
            this->m_endDelay = 0.0f;
        }
    }

    const char* duration = node->GetAttributeByName("duration");

    if (duration && *duration) {
        this->m_duration = SStrToFloat(duration);
    }

    const char* maxFramerate = node->GetAttributeByName("maxFramerate");

    if (maxFramerate && *maxFramerate) {
        this->SetMaxFramerate(SStrToFloat(maxFramerate));
    }

    const char* smoothing = node->GetAttributeByName("smoothing");

    if (smoothing && *smoothing) {
        float in;
        float out;

        if (StringToSmoothWeights(smoothing, in, out)) {
            this->SetSmoothing(in, out);
        } else {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s: Invalid smoothing value: %s", name ? name : "<unnamed>", smoothing);
        }
    }

    const char* orderString = node->GetAttributeByName("order");

    if (orderString && *orderString) {
        int32_t order = SStrToInt(orderString) - 1;

        if (order < 0 || order > 99) {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s: Invalid order value: %s. Order must be between %d and %d.", name ? name : "<unnamed>", orderString, 1, 100);
        }

        this->m_order = order < 0 ? 0 : (order > 99 ? 99 : order);
    }

    for (XMLNode* child = node->m_child; child; child = child->m_next) {
        if (!SStrCmpI(child->m_name.m_str, "Scripts", STORM_MAX_STR)) {
            this->LoadXML_Scripts(child, status);
        }
    }
}

bool CSimpleAnim::ChangeParent(CSimpleAnimGroup* group) {
    if (!group || this->m_group == group) {
        return false;
    }

    group->m_animations.LinkToTail(this);

    if (this->m_group) {
        this->m_group->NotifyAnimRemoved(this);
    }

    this->m_group = group;
    group->NotifyAnimAdded(this);

    return true;
}

void CSimpleAnim::Apply(float progress) {
}

void CSimpleAnim::ApplyInverse(float progress) {
}

CScriptObject* CSimpleAnim::GetScriptObjectParent() {
    return this->m_group;
}

int32_t CSimpleAlphaAnim::s_metatable = LUA_NOREF;

int32_t CSimpleAlphaAnim::s_objectType;

const char* CSimpleAlphaAnim::s_objectTypeName = "Alpha";

int32_t CSimpleAlphaAnim::GetObjectType() {
    if (!CSimpleAlphaAnim::s_objectType) {
        CSimpleAlphaAnim::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimpleAlphaAnim::s_objectType;
}

bool CSimpleAlphaAnim::IsA(int32_t type) {
    return type == CSimpleAlphaAnim::s_objectType || type == CSimpleAnim::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimpleAlphaAnim::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimpleAlphaAnim::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CSimpleAnim::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CScriptObject::s_objectTypeName, STORM_MAX_STR);
}

const char* CSimpleAlphaAnim::GetObjectTypeName() {
    return CSimpleAlphaAnim::s_objectTypeName;
}

int32_t CSimpleAlphaAnim::GetScriptMetaTable() {
    return CSimpleAlphaAnim::s_metatable;
}

void CSimpleAlphaAnim::ApplyInverse(float progress) {
    this->Apply(-progress);
}

void CSimpleAlphaAnim::SetChange(float change) {
    float value = change < -1.0f ? -1.0f : (change >= 1.0f ? 1.0f : change);
    this->m_change = static_cast<int16_t>(value * 255.0f);
}

void CSimpleAlphaAnim::Apply(float progress) {
    CScriptRegion* region = this->GetRegionParent();

    if (region) {
        region->AddAnimAlpha(static_cast<int16_t>(this->m_change * progress));
    }
}

CSimpleAlphaAnim::~CSimpleAlphaAnim() = default;

CSimpleAlphaAnim::CSimpleAlphaAnim(CSimpleAnimGroup* group) : CSimpleAnim(group) {
    this->m_change = 0;
}

void CSimpleAlphaAnim::LoadXML(XMLNode* node, CStatus* status) {
    LoadListener::Life life(this);
    CSimpleAnim::LoadXML(node, status);

    if (life.Gone()) {
        return;
    }

    float value;
    const char* change = node->GetAttributeByName("change");

    if (change && *change) {
        value = SStrToFloat(change);

        if (value < -1.0f || value > 1.0f) {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s: Invalid change value: %s. Value must be between %d and %d, inclusive.", name ? name : "<unnamed>", change, -1.0f, 1.0f);
        }

        value = value < -1.0f ? -1.0f : (value < 1.0f ? value : 1.0f);
    } else {
        value = 0.0f;
    }

    this->m_change = static_cast<int16_t>(value * 255.0f);

    for (XMLNode* child = node->m_child; child; child = child->m_next) {
        if (!SStrCmpI(child->m_name.m_str, "Scripts", STORM_MAX_STR)) {
            this->LoadXML_Scripts(child, status);
        }
    }
}

int32_t CSimpleAnimGroup::s_metatable = LUA_NOREF;

int32_t CSimpleAnimGroup::s_objectType;

const char* const CSimpleAnimGroup::s_objectTypeName = "AnimationGroup";

int32_t CSimpleAnimGroup::GetObjectType() {
    if (!CSimpleAnimGroup::s_objectType) {
        CSimpleAnimGroup::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimpleAnimGroup::s_objectType;
}

void CSimpleAnimGroup::PreLoadXML(XMLNode* node, CStatus* status) {
    this->m_flags |= GROUP_FLAGS::SIMPLEANIMGROUP_FLAG_IS_LOADING;

    const char* name = node->GetAttributeByName("name");

    if (name && *name) {
        this->SetName(name);
    }
}

void CSimpleAnimGroup::LoadXML_Anim(XMLNode* node, CStatus* status, CSimpleAnim* anim) {
    if (!anim) {
        return;
    }

    anim->BeginLoad();

    const char* name = node->GetAttributeByName("name");

    if (name && *name) {
        anim->SetName(name);
    }

    LoadListener::Level(anim, node, status);
}

FrameScript_Object::ScriptIx* CSimpleAnimGroup::GetScriptByName(const char* name, FrameScript_Object::ScriptData& data) {
    FrameScript_Object::ScriptIx* script = this->FrameScript_Object::GetScriptByName(name, data);

    if (script) {
        return script;
    }

    if (!SStrCmpI(name, "OnLoad", STORM_MAX_STR)) {
        return &this->m_onLoad;
    }

    if (!SStrCmpI(name, "OnPlay", STORM_MAX_STR)) {
        return &this->m_onPlay;
    }

    if (!SStrCmpI(name, "OnPause", STORM_MAX_STR)) {
        return &this->m_onPause;
    }

    if (!SStrCmpI(name, "OnStop", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,requested) %s end";
        return &this->m_onStop;
    }

    if (!SStrCmpI(name, "OnFinished", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,requested) %s end";
        return &this->m_onFinished;
    }

    if (!SStrCmpI(name, "OnUpdate", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,elapsed) %s end";
        return &this->m_onUpdate;
    }

    if (!SStrCmpI(name, "OnLoop", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,loopState) %s end";
        return &this->m_onLoop;
    }

    return nullptr;
}

bool CSimpleAnimGroup::IsDone() {
    if (this->m_duration <= 0.0001f) {
        return true;
    }

    if (this->m_loopType == ANIM_LOOPTYPE_REPEAT || this->m_loopType == ANIM_LOOPTYPE_BOUNCE) {
        return false;
    }

    if (this->m_loopState == ANIM_LOOPSTATE_FORWARD || this->m_loopState == ANIM_LOOPSTATE_REVERSE) {
        return false;
    }

    return this->m_progress >= 1.0f;
}

void CSimpleAnimGroup::RunOnUpdateScript(float elapsedSec) {
    STORM_ASSERT(!(m_flags & SIMPLEANIMGROUP_FLAG_IS_LOADING));
    if (this->m_onUpdate.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushnumber(L, elapsedSec);
        this->RunScript(this->m_onUpdate, 1, nullptr);
    }
}

void CSimpleAnimGroup::LoadXML_Scripts(XMLNode* node, CStatus* status) {
    lua_State* L = FrameScript_GetContext();

    for (XMLNode* child = node->m_child; child; child = child->m_next) {
        const char* body = child->m_body;
        const char* scriptName = child->m_name.m_str;

        FrameScript_Object::ScriptData data;
        data.m_wrapper = "return function(self) %s end";

        FrameScript_Object::ScriptIx* script = this->GetScriptByName(scriptName, data);

        if (!script) {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s %s: Unknown script element %s", this->GetObjectTypeName(), name ? name : "<unnamed>", scriptName);
            continue;
        }

        if (script->m_luaRef) {
            luaL_unref(L, LUA_REGISTRYINDEX, script->m_luaRef);
        }

        if (!child->m_userData && body && *body) {
            char functionName[1024];
            SStrPrintf(functionName, sizeof(functionName), "*:%s", scriptName);

            void* mem = SMemAlloc(sizeof(FrameScriptFunctionRef), __FILE__, __LINE__, 0);
            child->m_userData = mem ? new (mem) FrameScriptFunctionRef(FrameScript_CompileFunction(functionName, data.m_wrapper, body, status)) : nullptr;
        }

        const char* function = child->GetAttributeByName("function");

        if (function && *function) {
            lua_pushstring(L, function);
            lua_rawget(L, LUA_GLOBALSINDEX);
            int32_t ref = luaL_ref(L, LUA_REGISTRYINDEX);

            if (ref == -1) {
                const char* name = this->GetName();
                status->Add(STATUS_WARNING, "%s %s: Unknown function %s in element %s", this->GetObjectTypeName(), name ? name : "<unnamed>", function, scriptName);
                script->m_luaRef = 0;
            } else {
                script->m_luaRef = ref;
            }
        } else if (child->m_userData) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, static_cast<FrameScriptFunctionRef*>(child->m_userData)->m_function);
            script->m_luaRef = luaL_ref(L, LUA_REGISTRYINDEX);
        } else {
            script->m_luaRef = 0;
        }

        script->m_tainted = nullptr;
    }
}

void CSimpleAnimGroup::Finish() {
    if (!this->IsDone() && this->m_loopState) {
        this->m_flags |= GROUP_FLAGS::FLAG_FINISH_REQUESTED;
    }
}

void CSimpleAnimGroup::SetInitialOffset(const C2Vector& offset) {
    if (offset.y * offset.y + offset.x * offset.x <= 0.00000023841858f) {
        this->m_initialOffset.x = 0.0f;
        this->m_initialOffset.y = 0.0f;
    } else {
        this->m_initialOffset = offset;
    }
}

int32_t CSimpleAnimGroup::GetMaxAnimOrder() {
    if (!this->m_animLists.Count()) {
        return -1;
    }

    return this->m_animLists[this->m_animLists.Count() - 1]->Head()->m_anim->m_order;
}

TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* CSimpleAnimGroup::FindAnimList(int32_t order) {
    if (order == -1) {
        return nullptr;
    }

    int32_t low = 0;
    int32_t high = this->m_animLists.Count() - 1;

    while (low <= high) {
        uint32_t middle = static_cast<uint32_t>(high + low) >> 1;
        TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[middle];

        if (list->Head()) {
            int32_t listOrder = list->Head()->m_anim->m_order;

            if (listOrder < order) {
                low = middle + 1;
            } else if (listOrder > order) {
                high = middle - 1;
            } else {
                return list;
            }
        }
    }

    return nullptr;
}

bool CSimpleAnimGroup::HasAnimOfType(int32_t type) {
    for (CSimpleAnim* anim = this->m_animations.Head(); anim; anim = this->m_animations.Next(anim)) {
        if (anim->IsA(type)) {
            return true;
        }
    }

    return false;
}

TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* CSimpleAnimGroup::RegisterAnimList(int32_t order) {
    if (order == -1) {
        return nullptr;
    }

    uint32_t count = this->m_animLists.Count();

    if (!count) {
        TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >** slot = this->m_animLists.New();

        if (!slot) {
            return nullptr;
        }

        void* mem = SMemAlloc(sizeof(TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >), __FILE__, __LINE__, 0);
        *slot = mem ? new (mem) TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >() : nullptr;

        return *slot;
    }

    uint32_t index = count;

    for (uint32_t i = 0; i < count; i++) {
        TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[i];
        SIMPLEANIMNODE* head = list->Head();

        if (!head) {
            return list;
        }

        int32_t listOrder = head->m_anim->m_order;

        if (order == listOrder) {
            return list;
        }

        if (order < listOrder) {
            index = i;
            break;
        }
    }

    if (!this->m_animLists.New()) {
        return nullptr;
    }

    for (uint32_t i = this->m_animLists.Count() - 1; i > index; i--) {
        this->m_animLists[i] = this->m_animLists[i - 1];
    }

    void* mem = SMemAlloc(sizeof(TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >), __FILE__, __LINE__, 0);
    this->m_animLists[index] = mem ? new (mem) TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >() : nullptr;

    return this->m_animLists[index];
}

CSimpleAnimGroup::CSimpleAnimGroup(CScriptRegion* owner) {
    this->m_region = nullptr;
    this->m_flags = GROUP_FLAGS::FLAG_NONE;
    this->m_loopType = ANIM_LOOPTYPE_NONE;
    this->m_loopState = ANIM_LOOPSTATE_NONE;
    this->m_currentOrder = -1;
    this->m_elapsed = 0.0f;
    this->m_duration = 0.0f;
    this->m_progress = 0.0f;

    if (owner) {
        this->m_region = owner;
        owner->RegisterAnimGroup(this);
    }

    this->m_animations.Clear();
    this->m_animLists.Clear();
}

CScriptObject* CSimpleAnimGroup::GetScriptObjectParent() {
    return this->m_region;
}

bool CSimpleAnimGroup::IsA(int32_t type) {
    return type == CSimpleAnimGroup::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimpleAnimGroup::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimpleAnimGroup::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CScriptObject::s_objectTypeName, STORM_MAX_STR);
}

const char* CSimpleAnimGroup::GetObjectTypeName() {
    return CSimpleAnimGroup::s_objectTypeName;
}

int32_t CSimpleAnimGroup::GetScriptMetaTable() {
    return CSimpleAnimGroup::s_metatable;
}

void CSimpleAnimGroup::LoadXML(XMLNode* node, CStatus* status) {
    LoadListener::Life life(this);
    this->m_flags |= GROUP_FLAGS::SIMPLEANIMGROUP_FLAG_IS_LOADING;

    const char* inherits = node->GetAttributeByName("inherits");

    if (inherits && *inherits) {
        const char* taint;
        bool locked;
        XMLNode* inheritNode = FrameXML_AcquireHashNode(inherits, taint, locked);

        if (inheritNode) {
            if (locked) {
                status->Add(STATUS_WARNING, "Recursively inherited node: %s", inherits);
            } else {
                LoadListener::Level(this, inheritNode, status);
                FrameXML_ReleaseHashNode(inherits);

                if (life.Gone()) {
                    return;
                }
            }
        } else {
            status->Add(STATUS_WARNING, "Couldn't find inherited node: %s", inherits);
        }
    }

    const char* parentKey = node->GetAttributeByName("parentKey");

    if (parentKey && *parentKey) {
        lua_State* L = FrameScript_GetContext();
        CScriptObject* parent = this->GetScriptObjectParent();

        if (parent) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, parent->GetLuaObjectRef());
            lua_pushstring(L, parentKey);

            lua_rawgeti(L, LUA_REGISTRYINDEX, this->GetLuaObjectRef());
            lua_settable(L, -3);
            lua_settop(L, -2);
        }
    }

    const char* looping = node->GetAttributeByName("looping");

    if (looping && *looping) {
        SimpleAnimLoopType loopType;

        if (StringToLoopType(looping, loopType)) {
            this->m_loopType = loopType;
        } else {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s %s: Invalid looping value: %s", this->GetObjectTypeName(), name ? name : "<unnamed>", looping);
        }
    }

    float offsetX = 0.0f;
    float offsetY = 0.0f;

    const char* initialOffsetX = node->GetAttributeByName("initialOffsetX");

    if (initialOffsetX && *initialOffsetX) {
        float value = SStrToFloat(initialOffsetX);
        offsetX = NDCToDDCWidth(value / (CoordinateGetAspectCompensation() * 1024.0f));
    }

    const char* initialOffsetY = node->GetAttributeByName("initialOffsetY");

    if (initialOffsetY && *initialOffsetY) {
        float value = SStrToFloat(initialOffsetY);
        offsetY = NDCToDDCWidth(value / (CoordinateGetAspectCompensation() * 1024.0f));
    }

    C2Vector offset;
    offset.x = offsetX;
    offset.y = offsetY;
    this->SetInitialOffset(offset);

    for (XMLNode* child = node->m_child; child && !life.Gone(); child = child->m_next) {
        if (!SStrCmpI(child->m_name.m_str, "Animation", STORM_MAX_STR)) {
            void* mem = SMemAlloc(sizeof(CSimpleAnim), __FILE__, __LINE__, 0);

            if (!mem) {
                continue;
            }

            CSimpleAnim* anim = new (mem) CSimpleAnim(this);
            this->LoadXML_Anim(child, status, anim);
        } else if (!SStrCmpI(child->m_name.m_str, "Translation", STORM_MAX_STR)) {
            void* mem = SMemAlloc(sizeof(CSimpleTranslationAnim), __FILE__, __LINE__, 0);

            if (!mem) {
                continue;
            }

            CSimpleAnim* anim = new (mem) CSimpleTranslationAnim(this);
            this->LoadXML_Anim(child, status, anim);
        } else if (!SStrCmpI(child->m_name.m_str, "Rotation", STORM_MAX_STR)) {
            void* mem = SMemAlloc(sizeof(CSimpleRotationAnim), __FILE__, __LINE__, 0);

            if (!mem) {
                continue;
            }

            CSimpleAnim* anim = new (mem) CSimpleRotationAnim(this);
            this->LoadXML_Anim(child, status, anim);
        } else if (!SStrCmpI(child->m_name.m_str, "Scale", STORM_MAX_STR)) {
            void* mem = SMemAlloc(sizeof(CSimpleScaleAnim), __FILE__, __LINE__, 0);
            this->LoadXML_Anim(child, status, mem ? new (mem) CSimpleScaleAnim(this) : nullptr);
        } else if (!SStrCmpI(child->m_name.m_str, "Path", STORM_MAX_STR)) {
            void* mem = SMemAlloc(sizeof(CSimplePathAnim), __FILE__, __LINE__, 0);
            this->LoadXML_Anim(child, status, mem ? new (mem) CSimplePathAnim(this) : nullptr);
        } else if (!SStrCmpI(child->m_name.m_str, "Alpha", STORM_MAX_STR)) {
            void* mem = SMemAlloc(sizeof(CSimpleAlphaAnim), __FILE__, __LINE__, 0);
            this->LoadXML_Anim(child, status, mem ? new (mem) CSimpleAlphaAnim(this) : nullptr);
        } else if (!SStrCmpI(child->m_name.m_str, "Scripts", STORM_MAX_STR)) {
            this->LoadXML_Scripts(child, status);
        }
    }
}

bool CSimpleAnimGroup::AddAnimListNode(TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list, CSimpleAnim* anim) {
    if (!list) {
        return false;
    }

    SIMPLEANIMNODE* node = list->NewNode(TSLIST_LINK_BEFORE, 0, 0);

    if (!node) {
        return false;
    }

    node->m_anim = anim;
    return true;
}

CSimpleAnimGroup::~CSimpleAnimGroup() {
    for (uint32_t i = 0; i < this->m_animLists.Count(); i++) {
        this->m_animLists[i]->Clear();
        delete this->m_animLists[i];
    }

    this->m_animLists.Clear();
    this->m_animations.Clear();
}

bool CSimpleAnimGroup::Play() {
    if (!this->m_animations.Head()) {
        return false;
    }

    bool notify = true;

    if (this->m_flags & GROUP_FLAGS::FLAG_FINISHED_CALLBACKS) {
        this->m_elapsed = 0.0f;
        this->m_flags = GROUP_FLAGS::FLAG_NONE;
        this->m_progress = 0.0f;
        this->m_loopState = ANIM_LOOPSTATE_NONE;
        this->m_currentOrder = -1;
        notify = false;
    }

    if (this->m_loopState && !(this->m_flags & GROUP_FLAGS::FLAG_PAUSED)) {
        return true;
    }

    this->m_flags &= ~GROUP_FLAGS::FLAG_PAUSED;

    int32_t count = this->m_animLists.Count();

    if (count > 0) {
        if (this->m_currentOrder < 0 || this->m_currentOrder >= count) {
            if (this->m_currentOrder < 0) {
                this->m_currentOrder = 0;
                this->m_loopState = ANIM_LOOPSTATE_FORWARD;
            } else {
                this->m_currentOrder = count - 1;
                this->m_loopState = ANIM_LOOPSTATE_REVERSE;
            }

            for (CSimpleAnim* anim = this->m_animations.Head(); anim; anim = this->m_animations.Next(anim)) {
                anim->m_loopState = this->m_loopState > 0 && this->m_loopState <= 2 ? this->m_loopState : 0;
                anim->m_elapsed = 0.0f;
                anim->m_playState = CSimpleAnim::ANIM_PLAY_STATE::STATE_STOPPED;
                anim->m_progressWithDelay = 0.0f;
                anim->m_progress = 0.0f;
            }
        }

        TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[this->m_currentOrder];

        if (this->m_loopState == ANIM_LOOPSTATE_REVERSE) {
            for (SIMPLEANIMNODE* node = list->Tail(); node; node = list->Prev(node)) {
                node->m_anim->Play();
            }
        } else {
            for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
                node->m_anim->Play();
            }
        }

        if (notify) {
            this->m_region->NotifyAnimBegin(this);
        }
    }

    STORM_ASSERT(!(m_flags & SIMPLEANIMGROUP_FLAG_IS_LOADING));
    if (this->m_onPlay.m_luaRef) {
        this->RunScript(this->m_onPlay, 0, nullptr);
    }

    return true;
}

void CSimpleAnimGroup::Pause() {
    if (!this->m_loopState || (this->m_flags & GROUP_FLAGS::FLAG_PAUSED)) {
        return;
    }

    this->m_flags = (this->m_flags & ~GROUP_FLAGS::FLAG_PAUSE_TRANSITION_MASK) | GROUP_FLAGS::FLAG_PAUSED;

    TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[this->m_currentOrder];

    for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
        node->m_anim->Pause();
    }

    STORM_ASSERT(!(m_flags & SIMPLEANIMGROUP_FLAG_IS_LOADING));
    if (this->m_onPause.m_luaRef) {
        this->RunScript(this->m_onPause, 0, nullptr);
    }
}

bool CSimpleAnimGroup::NotifyAnimStopped(CSimpleAnim* anim) {
    if (!this->m_loopState || (this->m_flags & GROUP_FLAGS::FLAG_STOPPING)) {
        return false;
    }

    for (CSimpleAnim* other = this->m_animations.Head(); other; other = this->m_animations.Next(other)) {
        if (other != anim && other->m_playState) {
            return false;
        }
    }

    this->m_flags = (this->m_flags & ~GROUP_FLAGS::FLAG_STOP_TRANSITION_MASK) | GROUP_FLAGS::FLAG_STOPPING;

    TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[this->m_currentOrder];

    for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
        if (node->m_anim != anim) {
            node->m_anim->Stop(false);
        }
    }

    STORM_ASSERT(!(m_flags & SIMPLEANIMGROUP_FLAG_IS_LOADING));
    if (this->m_onStop.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushboolean(L, false);
        this->RunScript(this->m_onStop, 1, nullptr);
    }

    this->m_region->NotifyAnimEnd(this);

    this->m_elapsed = 0.0f;
    this->m_progress = 0.0f;
    this->m_flags = GROUP_FLAGS::FLAG_NONE;
    this->m_loopState = ANIM_LOOPSTATE_NONE;
    this->m_currentOrder = -1;

    return true;
}

void CSimpleAnimGroup::ComputeDuration() {
    this->m_duration = 0.0f;

    for (uint32_t i = 0; i < this->m_animLists.Count(); i++) {
        float duration = 0.0f;
        TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[i];

        for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
            CSimpleAnim* anim = node->m_anim;
            float total = anim->m_duration + anim->m_endDelay + anim->m_startDelay;

            if (total > duration) {
                duration = total;
            }
        }

        this->m_duration += duration;
    }
}

void CSimpleAnimGroup::NotifyAnimAdded(CSimpleAnim* anim) {
    if (!anim) {
        return;
    }

    if (this->AddAnimListNode(this->RegisterAnimList(anim->m_order), anim)) {
        this->ComputeDuration();
    }
}

void CSimpleAnimGroup::NotifyOrderChanged(CSimpleAnim* anim, int32_t oldOrder) {
    STORM_ASSERT_RECOVERABLE(anim);

    if (!anim) {
        return;
    }

    if (this->RemoveAnimListNode(this->FindAnimList(oldOrder), anim)) {
        if (this->AddAnimListNode(this->RegisterAnimList(anim->m_order), anim)) {
            this->ComputeDuration();
        }
    }
}

void CSimpleAnimGroup::Stop(bool requested) {
    if (!this->m_loopState || (this->m_flags & GROUP_FLAGS::FLAG_STOPPING)) {
        return;
    }

    this->m_flags = (this->m_flags & ~GROUP_FLAGS::FLAG_STOP_TRANSITION_MASK) | GROUP_FLAGS::FLAG_STOPPING;

    TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[this->m_currentOrder];

    for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
        node->m_anim->Stop(requested);
    }

    STORM_ASSERT(!(m_flags & SIMPLEANIMGROUP_FLAG_IS_LOADING));
    if (this->m_onStop.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushboolean(L, requested);
        this->RunScript(this->m_onStop, 1, nullptr);
    }

    this->m_region->NotifyAnimEnd(this);

    this->m_elapsed = 0.0f;
    this->m_progress = 0.0f;
    this->m_flags = GROUP_FLAGS::FLAG_NONE;
    this->m_loopState = ANIM_LOOPSTATE_NONE;
    this->m_currentOrder = -1;
}

void CSimpleAnimGroup::SortAnimations() {
    this->Stop(false);

    if (!this->m_animations.Head()) {
        for (uint32_t i = 0; i < this->m_animLists.Count(); i++) {
            this->m_animLists[i]->Clear();
            delete this->m_animLists[i];
        }

        this->m_animLists.Clear();
        return;
    }

    for (uint32_t i = 0; i < this->m_animLists.Count(); i++) {
        this->m_animLists[i]->Clear();
    }

    int32_t nextOrder = 0;

    for (CSimpleAnim* anim = this->m_animations.Head(); anim; anim = this->m_animations.Next(anim)) {
        int32_t order = anim->m_order;

        if (order == -1) {
            order = nextOrder++;
            anim->m_order = order < 0 ? 0 : order;
        } else {
            nextOrder = order + 1;
        }

        if (nextOrder > 99) {
            nextOrder = 0;
        }

        this->AddAnimListNode(this->RegisterAnimList(order), anim);
    }

    int32_t count = this->m_animLists.Count();
    int32_t last = count - 1;

    while (last >= 0 && !this->m_animLists[last]->Head()) {
        last--;
    }

    if (last < 0) {
        return;
    }

    uint32_t newCount = last + 1;

    if (static_cast<int32_t>(newCount) < count) {
        for (int32_t i = newCount; i < count; i++) {
            delete this->m_animLists[i];
        }

        this->m_animLists.SetCount(newCount);

        if (newCount) {
            this->m_animLists.ReallocData(newCount);
        } else {
            this->m_animLists.Clear();
        }
    }
}

void CSimpleAnimGroup::AdvanceLoopState(float elapsedSec, float remaining) {
    int32_t count = this->m_animLists.Count();
    bool reverse = this->m_loopState == ANIM_LOOPSTATE_REVERSE;
    int32_t step;
    int32_t first;
    int32_t end;

    if (reverse) {
        step = -1;
        first = count - 1;
        end = -1;
    } else {
        step = 1;
        first = 0;
        end = count;
    }

    this->m_currentOrder += step;

    if (this->m_currentOrder != end) {
        TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[this->m_currentOrder];

        for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
            node->m_anim->Play();
        }

        return;
    }

    bool finishing = (this->m_flags & GROUP_FLAGS::FLAG_FINISH_REQUESTED) != 0;

    if (!this->m_loopType || finishing) {
        this->m_flags |= GROUP_FLAGS::FLAG_FINISHED_CALLBACKS;
        this->RunOnUpdateScript(elapsedSec);

        STORM_ASSERT(!(m_flags & SIMPLEANIMGROUP_FLAG_IS_LOADING));
        if (this->m_onFinished.m_luaRef) {
            lua_State* L = FrameScript_GetContext();
            lua_pushboolean(L, finishing);
            this->RunScript(this->m_onFinished, 1, nullptr);
        }

        if (this->m_flags & GROUP_FLAGS::FLAG_FINISHED_CALLBACKS) {
            this->m_region->NotifyAnimEnd(this);
            this->m_elapsed = 0.0f;
            this->m_flags = GROUP_FLAGS::FLAG_NONE;
            this->m_progress = 0.0f;
            this->m_loopState = ANIM_LOOPSTATE_NONE;
            this->m_currentOrder = -1;
        }

        return;
    }

    if (!reverse && remaining > 0.0001f) {
        this->m_flags |= GROUP_FLAGS::FLAG_LOOP_INVERSE_PENDING;
    }

    if (this->m_loopType == ANIM_LOOPTYPE_BOUNCE) {
        this->m_loopState = !reverse + 1;
        this->m_currentOrder = end - step;
    } else {
        this->m_currentOrder = first;
    }

    this->m_elapsed = 0.0f;
    this->m_progress = 0.0f;

    for (int32_t i = 0; i < count; i++) {
        bool current = i == this->m_currentOrder;
        TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[i];

        for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
            CSimpleAnim* anim = node->m_anim;
            anim->m_loopState = this->m_loopState > 0 && this->m_loopState <= 2 ? this->m_loopState : 0;
            anim->m_elapsed = 0.0f;
            anim->m_progressWithDelay = 0.0f;
            anim->m_playState = CSimpleAnim::ANIM_PLAY_STATE::STATE_STOPPED;
            anim->m_progress = 0.0f;

            if (current) {
                anim->Play();
            }
        }
    }

    if (this->m_onLoop.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushstring(L, LoopStateToString(static_cast<SimpleAnimLoopState>(this->m_loopState)));
        this->RunScript(this->m_onLoop, 1, nullptr);
    }

    if (this->m_flags & GROUP_FLAGS::FLAG_LOOP_INVERSE_PENDING) {
        TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[this->m_currentOrder];

        for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
            node->m_anim->ApplyInverse(1.0f);
        }

        this->m_flags &= ~GROUP_FLAGS::FLAG_LOOP_INVERSE_PENDING;
    }
}

bool CSimpleAnimGroup::RemoveAnimListNode(TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list, CSimpleAnim* anim) {
    if (!list) {
        return false;
    }

    for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
        if (node->m_anim == anim) {
            list->DeleteNode(node);

            if (!list->Head()) {
                this->SortAnimations();
            }

            return true;
        }
    }

    return false;
}

void CSimpleAnimGroup::PostLoadXML(XMLNode* node, CStatus* status) {
    LoadListener::Life life(this);
    this->m_flags ^= GROUP_FLAGS::SIMPLEANIMGROUP_FLAG_IS_LOADING;

    // The element here is the one of the group: an animation is given none.
    for (CSimpleAnim* anim = this->m_animations.Head(); anim; anim = this->m_animations.Next(anim)) {
        anim->PostLoadXML(nullptr, status);

        if (life.Gone()) {
            return;
        }
    }

    this->SortAnimations();
    this->ComputeDuration();

    if (!LoadListener::Whole(this, node, status)) {
        return;
    }

    STORM_ASSERT(!(m_flags & SIMPLEANIMGROUP_FLAG_IS_LOADING));
    if (this->m_onLoad.m_luaRef) {
        this->RunScript(this->m_onLoad, 0, nullptr);
    }
}

void CSimpleAnimGroup::NotifyAnimRemoved(CSimpleAnim* anim) {
    if (!anim) {
        return;
    }

    if (this->RemoveAnimListNode(this->FindAnimList(anim->m_order), anim)) {
        this->ComputeDuration();
    }
}

void CSimpleAnimGroup::DoGroupUpdateWork(float elapsedSec) {
    bool reverse = this->m_loopState == ANIM_LOOPSTATE_REVERSE;

    if (!reverse) {
        for (int32_t i = 0; i < this->m_currentOrder; i++) {
            TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[i];

            for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
                node->m_anim->Apply(1.0f);
            }
        }

        if (this->m_currentOrder >= 0) {
            this->m_region->AddAnimTranslation(this->m_initialOffset);
        }
    }

    if (this->m_flags & GROUP_FLAGS::FLAG_PAUSED) {
        TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[this->m_currentOrder];

        for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
            node->m_anim->Apply(node->m_anim->m_smoothProgress);
        }

        this->m_region->AddAnimTranslation(this->m_initialOffset);
    } else {
        float remaining = elapsedSec < 0.0f ? 0.0f : (elapsedSec >= 60.0f ? 60.0f : elapsedSec);

        while (true) {
            this->m_elapsed += remaining;
            this->m_progress = this->m_elapsed < this->m_duration ? this->m_elapsed / this->m_duration : 1.0f;

            float maxConsumed = 0.0f;
            bool finished = true;
            TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[this->m_currentOrder];

            if (this->m_loopState == ANIM_LOOPSTATE_REVERSE) {
                for (SIMPLEANIMNODE* node = list->Tail(); node; node = list->Prev(node)) {
                    float consumed;
                    bool done = node->m_anim->OnUpdate(remaining, consumed);

                    if (!this->m_loopState) {
                        break;
                    }

                    if (consumed > maxConsumed) {
                        maxConsumed = consumed;
                    }

                    finished = finished && done;
                }
            } else {
                for (SIMPLEANIMNODE* node = list->Head(); node; node = list->Next(node)) {
                    float consumed;
                    bool done = node->m_anim->OnUpdate(remaining, consumed);

                    if (!this->m_loopState) {
                        break;
                    }

                    if (consumed > maxConsumed) {
                        maxConsumed = consumed;
                    }

                    finished = finished && done;
                }
            }

            if (!this->m_loopState) {
                break;
            }

            remaining -= maxConsumed;

            if (finished) {
                this->AdvanceLoopState(elapsedSec, remaining);
            }

            if (remaining <= 0.0001f || this->IsDone() || !this->m_loopState || (this->m_flags & GROUP_FLAGS::FLAG_PAUSED)) {
                break;
            }
        }
    }

    if (reverse && this->m_loopState) {
        for (int32_t i = 0; i < this->m_currentOrder; i++) {
            TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list = this->m_animLists[i];

            for (SIMPLEANIMNODE* node = list->Tail(); node; node = list->Prev(node)) {
                node->m_anim->Apply(1.0f);
            }
        }

        if (this->m_currentOrder >= 0) {
            this->m_region->AddAnimTranslation(this->m_initialOffset);
        }
    }
}

bool CSimpleAnimGroup::OnUpdate(float elapsedSec) {
    if (this->IsDone() || !this->m_loopState) {
        return true;
    }

    this->DoGroupUpdateWork(elapsedSec);

    if (this->IsDone()) {
        return true;
    }

    this->RunOnUpdateScript(elapsedSec);
    return false;
}

int32_t CSimpleControlPoint::s_metatable = LUA_NOREF;

int32_t CSimpleControlPoint::s_objectType;

const char* CSimpleControlPoint::s_objectTypeName = "ControlPoint";

int32_t CSimpleControlPoint::GetObjectType() {
    if (!CSimpleControlPoint::s_objectType) {
        CSimpleControlPoint::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimpleControlPoint::s_objectType;
}

bool CSimpleControlPoint::IsA(int32_t type) {
    return type == CSimpleControlPoint::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimpleControlPoint::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimpleControlPoint::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CScriptObject::s_objectTypeName, STORM_MAX_STR);
}

const char* CSimpleControlPoint::GetObjectTypeName() {
    return CSimpleControlPoint::s_objectTypeName;
}

int32_t CSimpleControlPoint::GetScriptMetaTable() {
    return CSimpleControlPoint::s_metatable;
}

void CSimpleControlPoint::SetOffset(const C2Vector& offset) {
    if (offset.y * offset.y + offset.x * offset.x <= 0.00000023841858f) {
        this->m_offset.x = 0.0f;
        this->m_offset.y = 0.0f;
    } else {
        this->m_offset = offset;
    }
}

void CSimpleControlPoint::LoadXML(XMLNode* node, CStatus* status) {
    const char* inherits = node->GetAttributeByName("inherits");

    if (inherits && *inherits) {
        const char* taint;
        bool locked;
        XMLNode* inheritNode = FrameXML_AcquireHashNode(inherits, taint, locked);

        if (inheritNode) {
            if (locked) {
                status->Add(STATUS_WARNING, "Recursively inherited node: %s", inherits);
            } else {
                this->LoadXML(inheritNode, status);
                FrameXML_ReleaseHashNode(inherits);
            }
        } else {
            status->Add(STATUS_WARNING, "Couldn't find inherited node: %s", inherits);
        }
    }

    const char* parentKey = node->GetAttributeByName("parentKey");

    if (parentKey && *parentKey) {
        lua_State* L = FrameScript_GetContext();
        CScriptObject* parent = this->GetScriptObjectParent();

        if (parent) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, parent->GetLuaObjectRef());
            lua_pushstring(L, parentKey);

            lua_rawgeti(L, LUA_REGISTRYINDEX, this->GetLuaObjectRef());
            lua_settable(L, -3);
            lua_settop(L, -2);
        }
    }

    C2Vector offset;

    const char* offsetX = node->GetAttributeByName("offsetX");

    if (offsetX && *offsetX) {
        float value = SStrToFloat(offsetX);
        offset.x = NDCToDDCWidth(value / (CoordinateGetAspectCompensation() * 1024.0f));
    }

    const char* offsetY = node->GetAttributeByName("offsetY");

    if (offsetY && *offsetY) {
        float value = SStrToFloat(offsetY);
        offset.y = NDCToDDCWidth(value / (CoordinateGetAspectCompensation() * 1024.0f));
    }

    this->SetOffset(offset);
}

CSimpleControlPoint::~CSimpleControlPoint() = default;

void CSimpleControlPoint::SetOrder(int32_t order, bool notify, bool wrap) {
    int32_t oldOrder = this->m_order;

    if (wrap) {
        this->m_order = order < 0 || order > 99 ? 0 : order;
    } else {
        this->m_order = order < 0 ? 0 : (order > 99 ? 99 : order);
    }

    if (this->m_parent && notify && oldOrder != this->m_order) {
        this->m_parent->NotifyOrderChanged(this);
    }
}

CSimpleControlPoint::CSimpleControlPoint(CSimplePathAnim* parent) {
    this->m_position = 0.0f;
    this->m_order = -1;
    this->m_parent = parent;

    if (parent) {
        parent->m_controlPoints.LinkToTail(this);
    }
}

bool CSimpleControlPoint::ChangeParent(CSimplePathAnim* parent) {
    if (!parent || this->m_parent == parent) {
        return false;
    }

    parent->m_controlPoints.LinkToTail(this);

    if (this->m_parent) {
        this->m_parent->NotifyControlPointRemoved(this);
    }

    this->m_parent = parent;
    parent->NotifyControlPointAdded(this);

    return true;
}

CScriptObject* CSimpleControlPoint::GetScriptObjectParent() {
    return this->m_parent;
}

int32_t CSimplePathAnim::s_metatable = LUA_NOREF;

int32_t CSimplePathAnim::s_objectType;

const char* CSimplePathAnim::s_objectTypeName = "Path";

int32_t CSimplePathAnim::GetObjectType() {
    if (!CSimplePathAnim::s_objectType) {
        CSimplePathAnim::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimplePathAnim::s_objectType;
}

bool CSimplePathAnim::IsA(int32_t type) {
    return type == CSimplePathAnim::s_objectType || type == CSimpleAnim::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimplePathAnim::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimplePathAnim::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CSimpleAnim::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CScriptObject::s_objectTypeName, STORM_MAX_STR);
}

const char* CSimplePathAnim::GetObjectTypeName() {
    return CSimplePathAnim::s_objectTypeName;
}

int32_t CSimplePathAnim::GetScriptMetaTable() {
    return CSimplePathAnim::s_metatable;
}

void CSimplePathAnim::ApplyInverse(float progress) {
    this->Apply(-progress);
}

CSimpleControlPoint* CSimplePathAnim::GetControlPoint(uint32_t index) {
    return index < this->m_sortedPoints.Count() ? this->m_sortedPoints[index] : nullptr;
}

int32_t CSimplePathAnim::GetMaxControlPointOrder() {
    if (!this->m_sortedPoints.Count()) {
        return -1;
    }

    return this->m_sortedPoints[this->m_sortedPoints.Count() - 1]->m_order;
}

int32_t CSimplePathAnim::FindControlPoint(int32_t order) {
    if (order == -1) {
        return -1;
    }

    int32_t low = 0;
    int32_t high = this->m_sortedPoints.Count() - 1;

    while (low <= high) {
        uint32_t middle = static_cast<uint32_t>(high + low) >> 1;
        CSimpleControlPoint* point = this->m_sortedPoints[middle];

        if (point) {
            if (point->m_order < order) {
                low = middle + 1;
            } else if (point->m_order > order) {
                high = middle - 1;
            } else {
                return middle;
            }
        }
    }

    return -1;
}

void CSimplePathAnim::UpdateControlPointPositions() {
    uint32_t count = this->m_sortedPoints.Count();

    if (!count) {
        return;
    }

    float step = 1.0f / count;

    for (uint32_t i = 0; i < this->m_sortedPoints.Count(); i++) {
        float position = (i + 1) * step;
        CSimpleControlPoint* point = this->m_sortedPoints[i];

        if (position < 0.0f) {
            position = 0.0f;
        } else if (position >= 1.0f) {
            position = 1.0f;
        }

        point->m_position = position;
    }
}

void CSimplePathAnim::NotifyOrderChanged(CSimpleControlPoint* point) {
    STORM_ASSERT_RECOVERABLE(point);

    if (!point) {
        return;
    }

    // The point keeps its place in m_sortedPoints until the spline is built again, so it is never its own neighbour here.
    CSimpleControlPoint* next = nullptr;

    for (uint32_t i = 0; i < this->m_sortedPoints.Count() && !next; i++) {
        CSimpleControlPoint* other = this->m_sortedPoints[i];

        if (other && other != point && other->m_order >= point->m_order) {
            next = other;
        }
    }

    // Before the first point of the same order or a later one, else last.
    this->m_controlPoints.LinkNode(point, TSLIST_LINK_BEFORE, next);

    this->BuildSpline();
    this->UpdateControlPointPositions();
}

void CSimplePathAnim::Apply(float progress) {
    uint32_t count = this->m_sortedPoints.Count();

    if (!count) {
        return;
    }

    CScriptRegion* region = this->GetRegionParent();

    if (!region) {
        return;
    }

    float t = fabsf(progress);
    int16_t index = CMath::ftrunc_16_(count * t);

    C2Vector position;

    if (static_cast<uint32_t>(index) >= count) {
        position = this->m_sortedPoints[count - 1]->m_offset;
    } else if (this->m_curve && count > 1) {
        C2Vector p0;
        C2Vector p1;
        C2Vector p2;
        C2Vector p3;
        float t0;
        float t1;

        if (index) {
            CSimpleControlPoint* prev = this->m_sortedPoints[index - 1];
            CSimpleControlPoint* next = this->m_sortedPoints[index];
            p1 = prev->m_offset;
            t0 = prev->m_position;
            p2 = next->m_offset;
            t1 = next->m_position;

            if (index != 1) {
                p0 = this->m_sortedPoints[index - 2]->m_offset;
            }

            if (index == count - 1) {
                p3.x = p2.x * 2.0f - p1.x;
                p3.y = p2.y * 2.0f - p1.y;
            } else {
                p3 = this->m_sortedPoints[index + 1]->m_offset;
            }
        } else {
            CSimpleControlPoint* first = this->m_sortedPoints[0];
            t0 = 0.0f;
            p2 = first->m_offset;
            t1 = first->m_position;
            p0.x = -p2.x;
            p0.y = -p2.y;
            p3 = this->m_sortedPoints[1]->m_offset;
        }

        float f = (t - t0) / (t1 - t0);
        float f2 = f * f;
        float f3 = f2 * f;

        C2Vector a;
        a.x = -p0.x + p1.x * 3.0f - p2.x * 3.0f + p3.x;
        a.y = -p0.y + p1.y * 3.0f - p2.y * 3.0f + p3.y;

        C2Vector b;
        b.x = p0.x * 2.0f - p1.x * 5.0f + p2.x * 4.0f - p3.x;
        b.y = p0.y * 2.0f - p1.y * 5.0f + p2.y * 4.0f - p3.y;

        C2Vector c;
        c.x = -p0.x + p2.x;
        c.y = -p0.y + p2.y;

        position.x = (c.x * f + p1.x * 2.0f + b.x * f2 + a.x * f3) * 0.5f;
        position.y = (c.y * f + p1.y * 2.0f + b.y * f2 + a.y * f3) * 0.5f;
    } else {
        C2Vector a;
        C2Vector b;
        float t0;
        float t1;

        if (index) {
            CSimpleControlPoint* prev = this->m_sortedPoints[index - 1];
            CSimpleControlPoint* next = this->m_sortedPoints[index];
            a = prev->m_offset;
            t0 = prev->m_position;
            b = next->m_offset;
            t1 = next->m_position;
        } else {
            CSimpleControlPoint* first = this->m_sortedPoints[0];
            t0 = 0.0f;
            b = first->m_offset;
            t1 = first->m_position;
        }

        float f = (t - t0) / (t1 - t0);
        position.x = a.x + (b.x - a.x) * f;
        position.y = f * (b.y - a.y) + a.y;
    }

    if (progress >= 0.0f) {
        region->AddAnimTranslation(position);
    } else {
        C2Vector negative;
        negative.x = -position.x;
        negative.y = -position.y;
        region->AddAnimTranslation(negative);
    }
}

int32_t CSimplePathAnim::RegisterSplineControlPoint(CSimpleControlPoint* point) {
    int32_t count = this->m_sortedPoints.Count();

    if (!count) {
        return this->m_sortedPoints.New(point) ? 0 : -1;
    }

    int32_t index = count;
    int32_t order = point->m_order;

    for (int32_t i = 0; i < count; i++) {
        CSimpleControlPoint* existing = this->m_sortedPoints[i];

        if (!existing) {
            this->m_sortedPoints[i] = point;
            return i;
        }

        if (order == existing->m_order) {
            return i;
        }

        if (order < existing->m_order) {
            index = i;
            break;
        }
    }

    if (!this->m_sortedPoints.New()) {
        return -1;
    }

    for (int32_t i = this->m_sortedPoints.Count() - 1; i > index; i--) {
        this->m_sortedPoints[i] = this->m_sortedPoints[i - 1];
    }

    this->m_sortedPoints[index] = point;
    return index;
}

CSimplePathAnim::~CSimplePathAnim() {
    this->m_sortedPoints.Clear();
    this->m_controlPoints.Clear();
}

CSimplePathAnim::CSimplePathAnim(CSimpleAnimGroup* group) : CSimpleAnim(group) {
    this->m_curve = ANIM_CURVE_NONE;
}

void CSimplePathAnim::LoadXML_ControlPoint(XMLNode* node, CStatus* status) {
    void* mem = SMemAlloc(sizeof(CSimpleControlPoint), __FILE__, __LINE__, 0);

    if (!mem) {
        return;
    }

    CSimpleControlPoint* point = new (mem) CSimpleControlPoint(this);

    const char* name = node->GetAttributeByName("name");

    if (name && *name) {
        point->SetName(name);
    }

    point->LoadXML(node, status);
}

void CSimplePathAnim::BuildSpline() {
    this->Stop(false);

    if (!this->m_controlPoints.Head()) {
        this->m_sortedPoints.Clear();
        return;
    }

    for (uint32_t i = 0; i < this->m_sortedPoints.Count(); i++) {
        this->m_sortedPoints[i] = nullptr;
    }

    int32_t nextOrder = 0;

    for (CSimpleControlPoint* point = this->m_controlPoints.Head(); point; point = this->m_controlPoints.Next(point)) {
        int32_t order = point->m_order;

        if (order == -1 || order < nextOrder) {
            order = nextOrder++;
            point->m_order = order < 0 ? 0 : order;
        } else {
            nextOrder = order + 1;
        }

        if (nextOrder > 99) {
            nextOrder = 0;
        }

        this->RegisterSplineControlPoint(point);
    }

    int32_t count = this->m_sortedPoints.Count();
    int32_t last = count - 1;

    while (last >= 0 && !this->m_sortedPoints[last]) {
        last--;
    }

    if (last < 0) {
        return;
    }

    uint32_t newCount = last + 1;

    if (static_cast<int32_t>(newCount) < count) {
        this->m_sortedPoints.SetCount(newCount);

        if (newCount) {
            this->m_sortedPoints.ReallocData(newCount);
        } else {
            this->m_sortedPoints.Clear();
        }
    }
}

void CSimplePathAnim::LoadXML(XMLNode* node, CStatus* status) {
    LoadListener::Life life(this);
    CSimpleAnim::LoadXML(node, status);

    if (life.Gone()) {
        return;
    }

    const char* curve = node->GetAttributeByName("curve");

    if (curve && *curve) {
        SimpleAnimCurveType curveType;

        if (StringToCurveType(curve, curveType)) {
            this->m_curve = curveType;
        } else {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s %s: Invalid curve value: %s", this->GetObjectTypeName(), name ? name : "<unnamed>", curve);
        }
    }

    XMLNode* controlPoints = node->GetChildByName("ControlPoints");

    if (!controlPoints) {
        return;
    }

    for (XMLNode* child = controlPoints->m_child; child; child = child->m_next) {
        if (SStrCmpI(child->m_name.m_str, "ControlPoint", STORM_MAX_STR)) {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s %s: Unknown child node in %s element: %s", this->GetObjectTypeName(), name ? name : "<unnamed>", controlPoints->m_name.m_str, child->m_name.m_str);
        } else {
            this->LoadXML_ControlPoint(child, status);
        }
    }
}

void CSimplePathAnim::PostLoadXML(XMLNode* node, CStatus* status) {
    this->m_flags ^= SIMPLEANIM_FLAG_IS_LOADING;
    this->BuildSpline();
    this->UpdateControlPointPositions();

    if (LoadListener::Whole(this, node, status)) {
        this->RunOnLoadScript();
    }
}

void CSimplePathAnim::NotifyControlPointAdded(CSimpleControlPoint* point) {
    if (!point) {
        return;
    }

    int32_t index = this->FindControlPoint(point->m_order);

    if (index < 0) {
        if (this->RegisterSplineControlPoint(point) >= 0) {
            this->UpdateControlPointPositions();
        }
    } else {
        this->m_controlPoints.LinkNode(point, TSLIST_LINK_BEFORE, this->m_sortedPoints[index]);
        this->BuildSpline();
        this->UpdateControlPointPositions();
    }
}

void CSimplePathAnim::NotifyControlPointRemoved(CSimpleControlPoint* point) {
    if (point && this->FindControlPoint(point->m_order) >= 0) {
        this->BuildSpline();
        this->UpdateControlPointPositions();
    }
}

int32_t CSimpleRotationAnim::s_metatable = LUA_NOREF;

int32_t CSimpleRotationAnim::s_objectType;

const char* CSimpleRotationAnim::s_objectTypeName = "Rotation";

int32_t CSimpleRotationAnim::GetObjectType() {
    if (!CSimpleRotationAnim::s_objectType) {
        CSimpleRotationAnim::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimpleRotationAnim::s_objectType;
}

bool CSimpleRotationAnim::IsA(int32_t type) {
    return type == CSimpleRotationAnim::s_objectType || type == CSimpleAnim::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimpleRotationAnim::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimpleRotationAnim::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CSimpleAnim::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CScriptObject::s_objectTypeName, STORM_MAX_STR);
}

const char* CSimpleRotationAnim::GetObjectTypeName() {
    return CSimpleRotationAnim::s_objectTypeName;
}

int32_t CSimpleRotationAnim::GetScriptMetaTable() {
    return CSimpleRotationAnim::s_metatable;
}

void CSimpleRotationAnim::ApplyInverse(float progress) {
    this->Apply(-progress);
}

void CSimpleRotationAnim::Apply(float progress) {
    CScriptRegion* region = this->GetRegionParent();

    if (region) {
        region->AddAnimRotation(this->m_origin, this->m_originOffset, this->m_radians * progress);
    }
}

CSimpleRotationAnim::~CSimpleRotationAnim() = default;

CSimpleRotationAnim::CSimpleRotationAnim(CSimpleAnimGroup* group) : CSimpleAnim(group) {
    this->m_origin = FRAMEPOINT_CENTER;
    this->m_radians = 0.0f;
}

void CSimpleRotationAnim::LoadXML(XMLNode* node, CStatus* status) {
    LoadListener::Life life(this);
    CSimpleAnim::LoadXML(node, status);

    if (life.Gone()) {
        return;
    }

    const char* degrees = node->GetAttributeByName("degrees");

    if (degrees && *degrees) {
        this->m_radians = SStrToFloat(degrees) * DEG_TO_RAD;
    }

    const char* radians = node->GetAttributeByName("radians");

    if (radians && *radians) {
        this->m_radians = SStrToFloat(radians);
    }

    for (XMLNode* child = node->m_child; child; child = child->m_next) {
        if (!SStrCmpI(child->m_name.m_str, "Scripts", STORM_MAX_STR)) {
            this->LoadXML_Scripts(child, status);
        } else if (!SStrCmpI(child->m_name.m_str, "Origin", STORM_MAX_STR) && !LoadXML_AnimOrigin(child, this->m_origin, this->m_originOffset, status)) {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s %s: Error loading Origin element", this->GetObjectTypeName(), name ? name : "<unnamed>");
        }
    }
}

int32_t CSimpleScaleAnim::s_metatable = LUA_NOREF;

int32_t CSimpleScaleAnim::s_objectType;

const char* CSimpleScaleAnim::s_objectTypeName = "Scale";

int32_t CSimpleScaleAnim::GetObjectType() {
    if (!CSimpleScaleAnim::s_objectType) {
        CSimpleScaleAnim::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimpleScaleAnim::s_objectType;
}

bool CSimpleScaleAnim::IsA(int32_t type) {
    return type == CSimpleScaleAnim::s_objectType || type == CSimpleAnim::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimpleScaleAnim::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimpleScaleAnim::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CSimpleAnim::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CScriptObject::s_objectTypeName, STORM_MAX_STR);
}

const char* CSimpleScaleAnim::GetObjectTypeName() {
    return CSimpleScaleAnim::s_objectTypeName;
}

int32_t CSimpleScaleAnim::GetScriptMetaTable() {
    return CSimpleScaleAnim::s_metatable;
}

void CSimpleScaleAnim::SetScale(const C2Vector& scale) {
    this->m_scaleChange.x = 1.0f - (scale.x >= 0.001f ? scale.x : 0.001f);
    this->m_scaleChange.y = 1.0f - (scale.y >= 0.001f ? scale.y : 0.001f);
}

void CSimpleScaleAnim::GetScale(C2Vector& scale) {
    scale.x = 1.0f - this->m_scaleChange.x;
    scale.y = 1.0f - this->m_scaleChange.y;
}

void CSimpleScaleAnim::Apply(float progress) {
    CScriptRegion* region = this->GetRegionParent();

    if (region) {
        C2Vector scale;
        scale.x = this->m_scaleChange.x * progress;
        scale.y = progress * this->m_scaleChange.y;
        region->AddAnimScale(this->m_origin, this->m_originOffset, scale);
    }
}

void CSimpleScaleAnim::ApplyInverse(float progress) {
    CScriptRegion* region = this->GetRegionParent();

    if (region) {
        float x = this->m_scaleChange.x * progress;
        float y = progress * this->m_scaleChange.y;
        float inverseY = fabsf(y) >= 0.00000023841858f ? 1.0f / y : 1.0f;
        float inverseX = fabsf(x) >= 0.00000023841858f ? 1.0f / x : 1.0f;

        C2Vector scale;
        scale.x = 1.0f - inverseX;
        scale.y = 1.0f - inverseY;
        region->AddAnimScale(this->m_origin, this->m_originOffset, scale);
    }
}

CSimpleScaleAnim::~CSimpleScaleAnim() = default;

CSimpleScaleAnim::CSimpleScaleAnim(CSimpleAnimGroup* group) : CSimpleAnim(group) {
    this->m_origin = FRAMEPOINT_CENTER;
}

void CSimpleScaleAnim::LoadXML(XMLNode* node, CStatus* status) {
    LoadListener::Life life(this);
    CSimpleAnim::LoadXML(node, status);

    if (life.Gone()) {
        return;
    }

    C2Vector scale;

    const char* scaleX = node->GetAttributeByName("scaleX");

    if (scaleX && *scaleX) {
        scale.x = SStrToFloat(scaleX);

        if (scale.x < 0.001f) {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s: Invalid scaleX value: %s. Value must be at least %d.", name ? name : "<unnamed>", scaleX, 0.001f);
        }
    }

    const char* scaleY = node->GetAttributeByName("scaleY");

    if (scaleY && *scaleY) {
        scale.y = SStrToFloat(scaleY);

        if (scale.y < 0.001f) {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s: Invalid scaleY value: %s. Value must be at least %d.", name ? name : "<unnamed>", scaleY, 0.001f);
        }
    }

    this->SetScale(scale);

    for (XMLNode* child = node->m_child; child; child = child->m_next) {
        if (!SStrCmpI(child->m_name.m_str, "Scripts", STORM_MAX_STR)) {
            this->LoadXML_Scripts(child, status);
        } else if (!SStrCmpI(child->m_name.m_str, "Origin", STORM_MAX_STR) && !LoadXML_AnimOrigin(child, this->m_origin, this->m_originOffset, status)) {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s %s: Error loading Origin element", this->GetObjectTypeName(), name ? name : "<unnamed>");
        }
    }
}

int32_t CSimpleTranslationAnim::s_metatable = LUA_NOREF;

int32_t CSimpleTranslationAnim::s_objectType;

const char* CSimpleTranslationAnim::s_objectTypeName = "Translation";

int32_t CSimpleTranslationAnim::GetObjectType() {
    if (!CSimpleTranslationAnim::s_objectType) {
        CSimpleTranslationAnim::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimpleTranslationAnim::s_objectType;
}

bool CSimpleTranslationAnim::IsA(int32_t type) {
    return type == CSimpleTranslationAnim::s_objectType || type == CSimpleAnim::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimpleTranslationAnim::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimpleTranslationAnim::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CSimpleAnim::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CScriptObject::s_objectTypeName, STORM_MAX_STR);
}

const char* CSimpleTranslationAnim::GetObjectTypeName() {
    return CSimpleTranslationAnim::s_objectTypeName;
}

int32_t CSimpleTranslationAnim::GetScriptMetaTable() {
    return CSimpleTranslationAnim::s_metatable;
}

void CSimpleTranslationAnim::ApplyInverse(float progress) {
    this->Apply(-progress);
}

void CSimpleTranslationAnim::SetOffset(const C2Vector& offset) {
    if (offset.y * offset.y + offset.x * offset.x <= 0.00000023841858f) {
        this->m_offset.x = 0.0f;
        this->m_offset.y = 0.0f;
    } else {
        this->m_offset = offset;
    }
}

void CSimpleTranslationAnim::Apply(float progress) {
    CScriptRegion* region = this->GetRegionParent();

    if (region) {
        C2Vector translation;
        translation.x = this->m_offset.x * progress;
        translation.y = progress * this->m_offset.y;
        region->AddAnimTranslation(translation);
    }
}

CSimpleTranslationAnim::~CSimpleTranslationAnim() = default;

CSimpleTranslationAnim::CSimpleTranslationAnim(CSimpleAnimGroup* group) : CSimpleAnim(group) {
}

void CSimpleTranslationAnim::LoadXML(XMLNode* node, CStatus* status) {
    LoadListener::Life life(this);
    CSimpleAnim::LoadXML(node, status);

    if (life.Gone()) {
        return;
    }

    C2Vector offset;

    const char* offsetX = node->GetAttributeByName("offsetX");

    if (offsetX && *offsetX) {
        float value = SStrToFloat(offsetX);
        offset.x = NDCToDDCWidth(value / (CoordinateGetAspectCompensation() * 1024.0f));
    }

    const char* offsetY = node->GetAttributeByName("offsetY");

    if (offsetY && *offsetY) {
        float value = SStrToFloat(offsetY);
        offset.y = NDCToDDCWidth(value / (CoordinateGetAspectCompensation() * 1024.0f));
    }

    this->SetOffset(offset);

    for (XMLNode* child = node->m_child; child; child = child->m_next) {
        if (!SStrCmpI(child->m_name.m_str, "Scripts", STORM_MAX_STR)) {
            this->LoadXML_Scripts(child, status);
        }
    }
}
