#ifndef PC_CONTROLS_ACTIONS_H
#define PC_CONTROLS_ACTIONS_H

/**
 * PC logical actions.
 *
 * Each action is a virtual button registered with libultraship's ControlDeck (like the custom ocarina buttons), so it
 * can be bound to any key, mouse button or gamepad input and is saved with the other bindings. Before the game sees
 * the controller state, PcActions_TranslatePad turns the pressed actions into the original N64 buttons, based on what
 * the game is doing at that moment. The action bits themselves are removed, so the game only ever sees N64 input.
 *
 * Interact and Roll both end up as the A button, but each only fires in the situations it describes, using the
 * game's own A button prompt (interfaceCtx.aButtonDoAction) to tell an interaction apart from a movement action.
 * There is deliberately no jump action: Majora's Mask has no jump button, its jumps come from A (see Roll).
 */

#include "PR/ultratypes.h"
#include "PR/os_cont.h"

// Bits above the N64 buttons and the custom ocarina buttons. Values are stored in the saved bindings, so they must
// not change.
#define BTN_CUSTOM_PC_INTERACT ((CONTROLLERBUTTONS_T)0x01000000)
#define BTN_CUSTOM_PC_AIM ((CONTROLLERBUTTONS_T)0x02000000)
#define BTN_CUSTOM_PC_ROLL ((CONTROLLERBUTTONS_T)0x04000000)
#define BTN_CUSTOM_PC_WALK ((CONTROLLERBUTTONS_T)0x08000000)
#define BTN_CUSTOM_PC_INVENTORY ((CONTROLLERBUTTONS_T)0x10000000)
#define BTN_CUSTOM_PC_MAP ((CONTROLLERBUTTONS_T)0x20000000)
#define BTN_CUSTOM_PC_MASKS ((CONTROLLERBUTTONS_T)0x40000000)
#define BTN_CUSTOM_PC_OCARINA ((CONTROLLERBUTTONS_T)0x80000000)

#define BTN_CUSTOM_PC_ALL                                                                                             \
    (BTN_CUSTOM_PC_INTERACT | BTN_CUSTOM_PC_AIM | BTN_CUSTOM_PC_ROLL | BTN_CUSTOM_PC_WALK | BTN_CUSTOM_PC_INVENTORY | \
     BTN_CUSTOM_PC_MAP | BTN_CUSTOM_PC_MASKS | BTN_CUSTOM_PC_OCARINA)

#ifdef __cplusplus
extern "C" {
#endif

/// Translates PC actions held on the pad into N64 buttons for this game tick. Call right after the pad is read.
void PcActions_TranslatePad(OSContPad* pad);

/// Replaces the keyboard and mouse bindings of controller port 1 with the PC layout and turns on the options it
/// relies on. Gamepad bindings are not touched.
void PcActions_ApplyPcLayout(void);

#ifdef __cplusplus
}
#endif

#endif // PC_CONTROLS_ACTIONS_H
