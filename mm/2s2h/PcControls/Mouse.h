#ifndef PC_CONTROLS_MOUSE_H
#define PC_CONTROLS_MOUSE_H

/**
 * Native mouse look for 2Ship.
 *
 * The mouse delta is read from libultraship exactly once per game tick (see PadMgr_HandleRetrace) and exposed
 * to the camera and aiming code as ready-to-use binary-angle deltas. All sensitivity, inversion and smoothing
 * policy lives here so that consumers never touch raw mouse counts or CVars directly.
 *
 * Sign convention of the look helpers (matches the stick conventions already used by the game):
 *   yaw   < 0 when the mouse moves right (turn right)
 *   pitch > 0 when the mouse moves down  (look down)
 *
 * Mouse capture handling is adapted from 2ship2harkinian PR #922 by lightmanLP and Dumbledork01.
 */

#include "PR/ultratypes.h"

// Master switch and capture behaviour
#define CVAR_MOUSE_ENABLED "gSettings.EnableMouse"
#define CVAR_MOUSE_AUTO_CAPTURE "gSettings.AutoCaptureMouse"
#define CVAR_MOUSE_FORCE_CAPTURE_ON_STARTUP "gSettings.ForceMouseCaptureOnStartup"

// Third-person camera
#define CVAR_MOUSE_DISABLE_THIRD_PERSON "gEnhancements.Camera.Mouse.DisableThirdPerson"
#define CVAR_MOUSE_CAMERA_SENSITIVITY_X "gEnhancements.Camera.Mouse.SensitivityX"
#define CVAR_MOUSE_CAMERA_SENSITIVITY_Y "gEnhancements.Camera.Mouse.SensitivityY"
#define CVAR_MOUSE_CAMERA_INVERT_X "gEnhancements.Camera.Mouse.InvertX"
#define CVAR_MOUSE_CAMERA_INVERT_Y "gEnhancements.Camera.Mouse.InvertY"

// First-person aiming (first person view, bow/hookshot/Deku/Zora aiming, telescope)
#define CVAR_MOUSE_AIM_SENSITIVITY_X "gEnhancements.Camera.Mouse.AimSensitivityX"
#define CVAR_MOUSE_AIM_SENSITIVITY_Y "gEnhancements.Camera.Mouse.AimSensitivityY"
#define CVAR_MOUSE_AIM_INVERT_X "gEnhancements.Camera.Mouse.AimInvertX"
#define CVAR_MOUSE_AIM_INVERT_Y "gEnhancements.Camera.Mouse.AimInvertY"

// Shared
#define CVAR_MOUSE_SMOOTHING "gEnhancements.Camera.Mouse.Smoothing"

#ifdef __cplusplus
extern "C" {
#endif

/// Reads and processes this tick's mouse motion and keeps the capture state in sync. Call once per game tick.
void Mouse_Update(void);

/// True when mouse controls are enabled and the cursor is captured by the game window.
s32 Mouse_IsActive(void);

/// True when the mouse is the only thing that aims: mouse aiming is active and the player is using the keyboard and
/// mouse, so the movement keys (the stick) should not turn the view in first person or through the telescope.
s32 Mouse_ReplacesStickAiming(void);

/// True when mouse controls should drive the third-person (Free Look) camera.
s32 Mouse_IsThirdPersonEnabled(void);

/// True when the mouse produced any motion during this tick (only while active).
s32 Mouse_HasMoved(void);

/// Third-person camera rotation for this tick, in binary angle units.
void Mouse_GetCameraLook(f32* yaw, f32* pitch);

/// First-person aiming rotation for this tick, in binary angle units.
void Mouse_GetAimLook(f32* yaw, f32* pitch);

/// Requests that the cursor stays captured until the game state next changes (used by "capture on startup").
void Mouse_ForceCaptureUntilStateChange(void);

/// Re-evaluates whether the cursor should be captured right now.
void Mouse_RefreshCapture(void);

/// Manual capture toggle (bound to the libultraship mouse capture shortcut, F2 by default).
void Mouse_ToggleCaptureOverride(void);

#ifdef __cplusplus
}
#endif

#endif // PC_CONTROLS_MOUSE_H
