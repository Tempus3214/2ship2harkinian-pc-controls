#include "2s2h/PcControls/Mouse.h"
#include "2s2h/PcControls/Actions.h"
#include "2s2h/PcControls/PcMouseStateManager.h"
#include "2s2h/PcControls/Prompts.h"

#include <algorithm>
#include <cmath>

#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/window/Window.h>
#include <ship/window/gui/Gui.h>
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/controller/controldevice/controller/mapping/mouse/MouseButtonToButtonMapping.h>

#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"

#define CVAR_MOUSE_DEFAULT_BINDINGS_APPLIED "gSettings.Mouse.DefaultBindingsApplied"
#define CVAR_ACTIVE_ITEM_ON_B "gEnhancements.Equipment.ActiveItemOnB"

extern "C" {
#include "variables.h"
extern PlayState* gPlayState;
}

namespace {

// Binary-angle units of rotation per mouse count at 100% sensitivity (182 units = 1 degree). At 800 DPI, one inch of
// mouse travel turns the camera about 44 degrees and the aim about 35 degrees, which is in the range of typical PC
// games. (Ship of Harkinian and PR #922 use 40 for the camera, which playtesting found far too fast.)
constexpr f32 kCameraBinangPerCount = 10.0f;
constexpr f32 kAimBinangPerCount = 8.0f;
constexpr f32 kMaxSmoothing = 0.9f;

// Smoothed mouse motion for the current game tick, in mouse counts.
f32 sDeltaX = 0.0f;
f32 sDeltaY = 0.0f;
bool sHasMoved = false;

// Manual (F2) or startup override of the automatic capture policy. It stays in effect until the automatically
// inferred capture state changes, e.g. when the player pauses or leaves gameplay.
bool sOverrideActive = false;
bool sOverrideValue = false;
bool sLastInferredCapture = false;

// Set when mouse controls are (re)enabled; the default bindings are checked on the next game tick.
bool sDefaultBindingsCheckPending = false;

std::shared_ptr<Ship::Window> GetWindow() {
    Ship::Context* context = Ship::Context::GetRawInstance();
    return context != nullptr ? context->GetWindow() : nullptr;
}

bool IsMouseEnabled() {
    return CVarGetInteger(CVAR_MOUSE_ENABLED, 0) != 0;
}

bool IsMenuVisible(const std::shared_ptr<Ship::Window>& window) {
    return window->GetGui() != nullptr && window->GetGui()->GetMenuOrMenubarVisible();
}

// Normal gameplay: a play state exists, it is not the title-screen attract sequence, and the pause menu is closed.
bool IsInGameplay() {
    return gPlayState != nullptr && gSaveContext.gameMode == GAMEMODE_NORMAL && !IS_PAUSED(&gPlayState->pauseCtx);
}

bool InferCapture(const std::shared_ptr<Ship::Window>& window) {
    if (!IsMouseEnabled() || !CVarGetInteger(CVAR_MOUSE_AUTO_CAPTURE, 1)) {
        return false;
    }
    return !IsMenuVisible(window) && IsInGameplay();
}

} // namespace

extern "C" void Mouse_RefreshCapture(void) {
    std::shared_ptr<Ship::Window> window = GetWindow();
    if (window == nullptr) {
        return;
    }

    bool inferred = InferCapture(window);
    if (inferred != sLastInferredCapture) {
        sLastInferredCapture = inferred;
        sOverrideActive = false;
    }

    bool desired = sOverrideActive ? sOverrideValue : inferred;
    // Never keep the cursor locked while an ImGui menu is open, whatever the override says.
    if (IsMenuVisible(window)) {
        desired = false;
    }

    if (window->IsMouseCaptured() != desired) {
        window->SetMouseCapture(desired);
    }
}

extern "C" void Mouse_ToggleCaptureOverride(void) {
    std::shared_ptr<Ship::Window> window = GetWindow();
    if (window == nullptr) {
        return;
    }

    sOverrideActive = true;
    sOverrideValue = !window->IsMouseCaptured();
    Mouse_RefreshCapture();
}

extern "C" void Mouse_ForceCaptureUntilStateChange(void) {
    sOverrideActive = true;
    sOverrideValue = true;
}

extern "C" s32 Mouse_IsActive(void) {
    std::shared_ptr<Ship::Window> window = GetWindow();
    return IsMouseEnabled() && window != nullptr && window->IsMouseCaptured();
}

extern "C" s32 Mouse_ReplacesStickAiming(void) {
    return Mouse_IsActive() && PcPrompts_IsKeyboardMouseActive();
}

extern "C" s32 Mouse_IsThirdPersonEnabled(void) {
    return IsMouseEnabled() && !CVarGetInteger(CVAR_MOUSE_DISABLE_THIRD_PERSON, 0);
}

extern "C" s32 Mouse_HasMoved(void) {
    return sHasMoved;
}

static void ApplyDefaultMouseBindingsOnce();

extern "C" void Mouse_Update(void) {
    std::shared_ptr<Ship::Window> window = GetWindow();
    if (window == nullptr) {
        return;
    }

    // Runs during the game loop, when the controller bindings are guaranteed to be loaded from the config.
    if (sDefaultBindingsCheckPending) {
        sDefaultBindingsCheckPending = false;
        ApplyDefaultMouseBindingsOnce();
    }

    Mouse_RefreshCapture();

    // Always drain libultraship's accumulator, so motion from while the cursor was free (menus, other windows)
    // never leaks into gameplay once the cursor is captured again.
    Ship::Coords raw = window->GetMouseDelta();

    if (!Mouse_IsActive()) {
        sDeltaX = sDeltaY = 0.0f;
        sHasMoved = false;
        return;
    }

    // Exponential smoothing: 0 = raw input, higher values trade responsiveness for smoothness.
    f32 smoothing = std::clamp(CVarGetFloat(CVAR_MOUSE_SMOOTHING, 0.0f), 0.0f, kMaxSmoothing);
    sDeltaX = (sDeltaX * smoothing) + (raw.x * (1.0f - smoothing));
    sDeltaY = (sDeltaY * smoothing) + (raw.y * (1.0f - smoothing));

    // Settle tiny smoothing residue to zero so the view never keeps drifting after the mouse stops.
    if (std::fabs(sDeltaX) < 0.05f) {
        sDeltaX = 0.0f;
    }
    if (std::fabs(sDeltaY) < 0.05f) {
        sDeltaY = 0.0f;
    }

    sHasMoved = (raw.x != 0) || (raw.y != 0);
}

extern "C" void Mouse_GetCameraLook(f32* yaw, f32* pitch) {
    *yaw = -sDeltaX * kCameraBinangPerCount * CVarGetFloat(CVAR_MOUSE_CAMERA_SENSITIVITY_X, 1.0f) *
           GameInteractor_InvertControl(GI_INVERT_CAMERA_MOUSE_X);
    *pitch = sDeltaY * kCameraBinangPerCount * CVarGetFloat(CVAR_MOUSE_CAMERA_SENSITIVITY_Y, 1.0f) *
             GameInteractor_InvertControl(GI_INVERT_CAMERA_MOUSE_Y);
}

extern "C" void Mouse_GetAimLook(f32* yaw, f32* pitch) {
    *yaw = -sDeltaX * kAimBinangPerCount * CVarGetFloat(CVAR_MOUSE_AIM_SENSITIVITY_X, 1.0f) *
           GameInteractor_InvertControl(GI_INVERT_AIM_MOUSE_X);
    *pitch = sDeltaY * kAimBinangPerCount * CVarGetFloat(CVAR_MOUSE_AIM_SENSITIVITY_Y, 1.0f) *
             GameInteractor_InvertControl(GI_INVERT_AIM_MOUSE_Y);
}

void PcMouseStateManager::ToggleMouseCaptureOverride() {
    Mouse_ToggleCaptureOverride();
}

void PcMouseStateManager::UpdateMouseCapture() {
    Mouse_RefreshCapture();

    std::shared_ptr<Ship::Window> window = GetWindow();
    if (window != nullptr && !window->IsMouseCaptured()) {
        ResetCursorVisibilityTimer();
    }
}

// The first time mouse controls are enabled, give the mouse buttons sensible defaults so the player can fight and aim
// straight away: left click attacks (B), holding right click aims the bow or hookshot. This happens only once, so
// bindings the player later changes or removes in the input editor are never re-added. Existing mouse bindings are left
// alone.
static void ApplyDefaultMouseBindingsOnce() {
    if (CVarGetInteger(CVAR_MOUSE_DEFAULT_BINDINGS_APPLIED, 0)) {
        return;
    }

    auto controller = Ship::Context::GetRawInstance()->GetControlDeck()->GetControllerByPort(0);
    bool hasMouseBindings = false;
    for (auto& [bitmask, button] : controller->GetAllButtons()) {
        if (button->HasMappingsForPhysicalDeviceType(Ship::PhysicalDeviceType::Mouse)) {
            hasMouseBindings = true;
            break;
        }
    }

    if (!hasMouseBindings) {
        const std::pair<CONTROLLERBUTTONS_T, Ship::MouseBtn> defaults[] = {
            { BTN_B, Ship::LUS_MOUSE_BTN_LEFT },
            { BTN_CUSTOM_PC_AIM, Ship::LUS_MOUSE_BTN_RIGHT },
        };
        for (const auto& [bitmask, mouseButton] : defaults) {
            auto button = controller->GetButton(bitmask);
            auto mapping = std::make_shared<Ship::MouseButtonToButtonMapping>(0, bitmask, mouseButton);
            button->AddButtonMapping(mapping);
            mapping->SaveToConfig();
            button->SaveButtonMappingIdsToConfig();
        }

        // In the original game B cancels bow and hookshot aiming; this existing option makes B (left click) fire
        // the held item instead. Only turned on if the player never set it either way.
        if (CVarGet(CVAR_ACTIVE_ITEM_ON_B) == nullptr) {
            CVarSetInteger(CVAR_ACTIVE_ITEM_ON_B, 1);
            ShipInit::Init(CVAR_ACTIVE_ITEM_ON_B);
        }
    }

    CVarSetInteger(CVAR_MOUSE_DEFAULT_BINDINGS_APPLIED, 1);
    Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
}

static void RegisterMouseControls() {
    std::shared_ptr<Ship::Window> window = GetWindow();
    if (window != nullptr) {
        // Keep libultraship's own flag consistent for any code that queries it.
        window->SetAutoCaptureMouse(IsMouseEnabled() && CVarGetInteger(CVAR_MOUSE_AUTO_CAPTURE, 1));
    }

    // The bindings themselves are only loaded from the config once the game boots its controllers (osContInit),
    // after this runs, so the defaults are applied from Mouse_Update instead.
    sDefaultBindingsCheckPending = IsMouseEnabled();
}

static RegisterShipInitFunc initFunc(RegisterMouseControls, { CVAR_MOUSE_ENABLED, CVAR_MOUSE_AUTO_CAPTURE });
