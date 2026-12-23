#ifndef WOW_SOURCE_UIUTIL_INPUTCONTROL_H
#define WOW_SOURCE_UIUTIL_INPUTCONTROL_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"
#include "game/ui/input/Types.h"

struct CVar;
class XMLNode;
class HASHKEY_STRI;
struct MOUSELOOKBINDING;
struct XMLTree;
class CGUnit_C;
struct lua_State;

struct MOUSELOOKBINDING : public TSHashObject<MOUSELOOKBINDING, HASHKEY_STRI> {
    char* m_binding;

    ~MOUSELOOKBINDING();
};

class CMouseEvent;

class CFocusEvent;

class CGInputControl {
    friend class CGUnit_C; // (inferred) uses IsMouseDragging
    public:
    // Runtime joystick mouse gating; distinct from cursor-mode flags.
    enum JOYSTICK_MOUSE_FLAGS : int32_t {
        JOYSTICK_MOUSE_NONE = 0,
        JOYSTICK_MOUSE_ACTIVE = 0x1,
        JOYSTICK_MOUSE_ALLOWED = 0x2,
        JOYSTICK_MOUSE_INITIAL_FLAGS = 3,
    };

    void SetMouselookOverrideBindings();
    void CameraTurnPlayer(uint32_t time, float facing);
    void SetPlayerPitch(CGUnit_C* unit, uint32_t time, float pitch);
    void CameraPitchPlayer(uint32_t time, float pitch);
    void OnMouseMoveRel(const CMouseEvent& evt);
    static CGInputControl* s_inputControl;

    static int32_t CameraCanPitchPlayer();
    static BOOL __stdcall CanControl(CGUnit_C* unit);
    static BOOL __stdcall CanMove(CGUnit_C* unit);
    static BOOL __stdcall CanTurn(CGUnit_C* unit);
    static void Destroy();
    static CGInputControl* GetActive();
    static float GetUIVehiclePower();
    BOOL IsVehicleSeatFlagSet(uint32_t flags) const;
    static void SendUIVehicleAngleUpdate(float angle);
    static int32_t WowMouseEnabled();

    uint32_t m_time;
    uint32_t m_flags;
    float m_dragAccumX;
    float m_dragAccumY;
    uint32_t m_lastMouseMoveFrame;
    uint32_t m_lookStartTime;
    CGInputReleaseAction m_pendingDefaultAction;
    TSHashTable<MOUSELOOKBINDING, HASHKEY_STRI> m_mouseLookBindings;
    uint32_t m_facingOverrideActive;
    float m_facingOverride;
    uint32_t m_vehicleAimValid;
    float m_vehicleAim;
    uint32_t m_freeLookFacingSynced;
    uint32_t m_mouseModeFlags;
    uint32_t m_forceCursorOn;
    uint32_t m_joystickMouseFlags;
    float m_joystickLookX;
    float m_joystickLookY;

    CGInputControl();
    ~CGInputControl();
    int32_t CameraCanTurnPlayer() const;
    BOOL CanSyncFreeLookFacing(CGUnit_C* unit) const;
    BOOL IsIdle() const;
    BOOL IsMouseDrag(uint32_t time) const;
    BOOL IsMouseDragMoving() const;
    void OnPitchToAngleStop();
    void SetMouselookOverrideBinding(const char* key, const char* binding);
    void UpdateJoystickMouseMode();
    void UpdateHalted();
    void UpdateMouseMode(BOOL force);
    void EnterWorld();
    void OnFocusChange(const CFocusEvent& event);
    void DetectWowMouse();
    void VehicleAimChange(uint32_t time, float delta);
    void UpdateMoveStopped();
    void UpdatePlayer(uint32_t time, BOOL canControl);
    void ToggleControlBit(uint32_t bit, BOOL enable, uint32_t time, BOOL keepSmoothing);
    int32_t SetControlBit(uint32_t bit, uint32_t time);
    int32_t UnsetControlBit(uint32_t bit, uint32_t time, BOOL keepSmoothing);
    void OnTurnToAngleStop();
    void Reset();
    void AscendDescendPlayer(uint32_t time, CGUnit_C* unit);
    void StopMovementAndTurning(uint32_t time);
    void OnUpdate(float elapsed);

    private:
    void MovePlayer(uint32_t now, CGUnit_C* player);
    void StrafePlayer(uint32_t now, CGUnit_C* player);
    void TurnPlayer(uint32_t now, CGUnit_C* player);
    void PitchPlayer(uint32_t now, CGUnit_C* player);
    BOOL IsMouseDragging() const;
};

extern CVar* s_cvCinematicJoystick;
extern CVar* s_cvEnableWowMouse;
extern uint32_t s_joystick;
extern float s_vehicleAimNormPower;
extern int32_t s_joystickMouseEnabled;

uint32_t GetJoystick();
void CheckToCancelCurrentChannelSpell();
void DescendStart();
CGUnit_C* GetVehicleUnitPtr();
void InputControlDestroy();
void InputControlInitialize();
void __stdcall ScaleMouseDeltaByFov(float* dx, float* dy);
bool JoystickCallback(CVar* var, const char* oldValue, const char* value, void* arg);
XMLTree* LoadJoystickConfig(XMLNode*& config);

void InputControlRegisterScriptFunctions();
void InputControlUnregisterScriptFunctions();

#endif
