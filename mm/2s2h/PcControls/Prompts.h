#ifndef PC_CONTROLS_PROMPTS_H
#define PC_CONTROLS_PROMPTS_H

/**
 * Keyboard and mouse button prompts in text boxes.
 *
 * The original text shows N64 buttons as font characters (0xB0-0xBB). When the player is using a keyboard and mouse,
 * those characters are drawn as the key or mouse button currently bound to that button instead, in the same place,
 * size and colour, and in the same style as the original R and Z button glyphs. Nothing else on screen changes, and
 * with a controller the original glyphs are shown.
 */

#include "PR/ultratypes.h"

#define CVAR_PC_BUTTON_PROMPTS "gSettings.PcControls.ButtonPrompts"

typedef enum PcPromptsMode {
    PC_PROMPTS_AUTOMATIC,      // Follows the device the player used last
    PC_PROMPTS_KEYBOARD_MOUSE, // Always keyboard and mouse
    PC_PROMPTS_ORIGINAL,       // Always the original N64 buttons
} PcPromptsMode;

#ifdef __cplusplus
extern "C" {
#endif

/// Tracks whether the player is currently using the keyboard and mouse or a controller. Call once per game tick.
void PcPrompts_Update(void);

/// True while the player is using the keyboard and mouse rather than a controller.
s32 PcPrompts_IsKeyboardMouseActive(void);

/// Returns the 16x16 I4 glyph to draw instead of the button character at `index` of the message text, or NULL to
/// draw the original glyph.
const void* PcPrompts_GetButtonGlyph(u8 character, const u8* text, s32 textLen, s32 index);

#ifdef __cplusplus
}
#endif

#endif // PC_CONTROLS_PROMPTS_H
