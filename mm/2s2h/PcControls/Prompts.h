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
#include "PR/gbi.h"

#define CVAR_PC_BUTTON_PROMPTS "gSettings.PcControls.ButtonPrompts"

// Button icons of the pause menu's info panel
typedef enum PcPauseIcon {
    PC_PAUSE_ICON_Z, // Previous page tab
    PC_PAUSE_ICON_R, // Next page tab
    PC_PAUSE_ICON_A, // "to Decide", "to Play Melody", ...
    PC_PAUSE_ICON_C, // "to Equip"
} PcPauseIcon;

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

/// Draws the keyboard and mouse version of a pause menu button icon, on the same vertices and in the same colour as
/// the original display list. Returns false, drawing nothing, when the original icon should be drawn instead.
s32 PcPrompts_DrawPauseIcon(Gfx** gfxP, PcPauseIcon icon);

/// The texture of an ocarina note icon from `table` (A, C-Down, C-Right, C-Left, C-Up), or the key for that note when
/// playing with keyboard and mouse.
TexturePtr PcPrompts_GetOcarinaNoteTexture(TexturePtr* table, s32 note);

#ifdef __cplusplus
}
#endif

#endif // PC_CONTROLS_PROMPTS_H
