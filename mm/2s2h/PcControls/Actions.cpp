#include "2s2h/PcControls/Actions.h"
#include "2s2h/PcControls/Mouse.h"

#include <memory>
#include <utility>

#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/controller/controldevice/controller/mapping/keyboard/KeyboardKeyToAxisDirectionMapping.h>
#include <ship/controller/controldevice/controller/mapping/keyboard/KeyboardKeyToButtonMapping.h>
#include <ship/controller/controldevice/controller/mapping/mouse/MouseButtonToButtonMapping.h>
#include <ship/window/gui/Gui.h>

#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"

extern "C" {
#include "functions.h"
#include "variables.h"
extern PlayState* gPlayState;
void Player_Action_43(Player* thisx, PlayState* play);
}

namespace {

// How far the stick is pushed while the Walk action is held. Keyboard movement is always full tilt otherwise.
constexpr f32 kWalkStickScale = 0.4f;

// Actions that produce the A button while held.
constexpr CONTROLLERBUTTONS_T kAButtonActions[] = { BTN_CUSTOM_PC_INTERACT, BTN_CUSTOM_PC_ROLL };

CONTROLLERBUTTONS_T sPrevActions = 0;
// A-producing actions that were accepted when pressed and keep A held until released.
CONTROLLERBUTTONS_T sLatchedA = 0;
// A-producing actions pressed while player input was not accepted yet, still held and waiting for gameplay.
CONTROLLERBUTTONS_T sWaitingForGameplay = 0;
// C button that is temporarily treated as holding the ocarina for the current tick (EQUIP_SLOT_NONE when unused).
s32 sOcarinaOverrideSlot = EQUIP_SLOT_NONE;

// The area name shown when entering a new area is drawn by the message system, but unlike a text box it does not
// stop the player from acting.
bool IsTextboxActive(MessageContext* msgCtx) {
    if (msgCtx->msgMode >= MSGMODE_SCENE_TITLE_CARD_FADE_IN_BACKGROUND &&
        msgCtx->msgMode <= MSGMODE_SCENE_TITLE_CARD_FADE_OUT_BACKGROUND) {
        return false;
    }
    return msgCtx->msgMode != MSGMODE_NONE;
}

// Normal gameplay: not paused, no text box, no cutscene. Everywhere else the original menus and text boxes are in
// control, so Interact simply confirms (A).
bool IsInGameplay() {
    return gPlayState != nullptr && GET_PLAYER(gPlayState) != nullptr && gSaveContext.gameMode == GAMEMODE_NORMAL &&
           !IS_PAUSED(&gPlayState->pauseCtx) && !IsTextboxActive(&gPlayState->msgCtx) && !Player_InCsMode(gPlayState);
}

// A button prompts for moving Link rather than interacting with something in the world.
bool IsMovementDoAction(u16 doAction) {
    switch (doAction) {
        case DO_ACTION_ATTACK:
        case DO_ACTION_NONE:
        case DO_ACTION_PUTAWAY:
        case DO_ACTION_CURL:
        case DO_ACTION_SWIM:
        case DO_ACTION_FASTER:
        case DO_ACTION_JUMP:
            return true;
        default:
            // Deku Link's remaining water hops
            return doAction >= DO_ACTION_1 && doAction <= DO_ACTION_8;
    }
}

// Decides, at the moment the key is pressed, whether an A-producing action should press A. The game updates the A
// prompt every tick, so it reflects exactly what A would do now.
bool ShouldActionPressA(CONTROLLERBUTTONS_T action) {
    if (!IsInGameplay()) {
        return action == BTN_CUSTOM_PC_INTERACT;
    }

    u16 doAction = gPlayState->interfaceCtx.aButtonDoAction;
    bool isMovement = IsMovementDoAction(doAction);

    switch (action) {
        case BTN_CUSTOM_PC_INTERACT:
            // Talk, check, open, grab, climb, throw, dive... Putting the sword away is allowed here too.
            return !isMovement || doAction == DO_ACTION_PUTAWAY;
        case BTN_CUSTOM_PC_ROLL:
            // Everything A does to move Link: roll, Goron curl, Deku spin, Zora fast swim, horse gallop, and while
            // Z-targeting the jump attack, side hop and back flip.
            return isMovement;
        default:
            return false;
    }
}

// Opens the pause menu on a specific page, or closes it when it is already open.
void TogglePausePage(OSContPad* pad, u16 page) {
    if (gPlayState == nullptr || gSaveContext.gameMode != GAMEMODE_NORMAL) {
        // Title and file select screens: the inventory key doubles as Start.
        if (page == PAUSE_ITEM) {
            pad->button |= BTN_START;
        }
        return;
    }

    if (!IS_PAUSED(&gPlayState->pauseCtx)) {
        // The pause menu opens on the page stored here (see KaleidoSetup_Update).
        gPlayState->pauseCtx.pageIndex = page;
    }
    pad->button |= BTN_START;
}

// Plays the ocarina without it having to be assigned to a button. If it is on a C button, that button is pressed.
// Otherwise the first usable C button is pressed and reported as holding the ocarina for this tick only, through the
// same item-on-button hook other enhancements use. The original button rules (disabled buttons) still apply.
void RequestOcarina(OSContPad* pad) {
    if (!IsInGameplay()) {
        return;
    }
    if (INV_CONTENT(ITEM_OCARINA_OF_TIME) != ITEM_OCARINA_OF_TIME) {
        Audio_PlaySfx(NA_SE_SY_ERROR);
        return;
    }

    const std::pair<EquipSlot, u16> cButtons[] = {
        { EQUIP_SLOT_C_LEFT, BTN_CLEFT },
        { EQUIP_SLOT_C_DOWN, BTN_CDOWN },
        { EQUIP_SLOT_C_RIGHT, BTN_CRIGHT },
    };

    for (const auto& [slot, button] : cButtons) {
        if (GET_CUR_FORM_BTN_ITEM(slot) == ITEM_OCARINA_OF_TIME && gSaveContext.buttonStatus[slot] != BTN_DISABLED) {
            pad->button |= button;
            return;
        }
    }
    for (const auto& [slot, button] : cButtons) {
        if (gSaveContext.buttonStatus[slot] != BTN_DISABLED) {
            sOcarinaOverrideSlot = slot;
            pad->button |= button;
            return;
        }
    }
    Audio_PlaySfx(NA_SE_SY_ERROR);
}

bool IsBow(ItemId item) {
    return item == ITEM_BOW || item == ITEM_BOW_FIRE || item == ITEM_BOW_ICE || item == ITEM_BOW_LIGHT;
}

bool IsAimItem(ItemId item) {
    return IsBow(item) || item == ITEM_HOOKSHOT;
}

bool IsSameAimItem(ItemId a, ItemId b) {
    return (IsBow(a) && IsBow(b)) || (a == b);
}

// First-person aiming with a bow or the hookshot (the state that A or R leaves in the original game).
bool IsAimingInFirstPerson(Player* player) {
    return player->actionFunc == Player_Action_43 && player->unk_AA5 == PLAYER_UNKAA5_3;
}

// The usable C button (or D-pad slot, when D-pad item slots are on) holding the given item, or 0.
u16 FindItemButton(ItemId item) {
    const std::pair<EquipSlot, u16> cButtons[] = {
        { EQUIP_SLOT_C_LEFT, BTN_CLEFT },
        { EQUIP_SLOT_C_DOWN, BTN_CDOWN },
        { EQUIP_SLOT_C_RIGHT, BTN_CRIGHT },
    };
    for (const auto& [slot, button] : cButtons) {
        if (IsSameAimItem((ItemId)GET_CUR_FORM_BTN_ITEM(slot), item) &&
            gSaveContext.buttonStatus[slot] != BTN_DISABLED) {
            return button;
        }
    }

    if (CVarGetInteger("gEnhancements.Dpad.DpadEquips", 0)) {
        const std::pair<DpadEquipSlot, u16> dpadButtons[] = {
            { EQUIP_SLOT_D_RIGHT, BTN_DRIGHT },
            { EQUIP_SLOT_D_LEFT, BTN_DLEFT },
            { EQUIP_SLOT_D_DOWN, BTN_DDOWN },
            { EQUIP_SLOT_D_UP, BTN_DUP },
        };
        for (const auto& [slot, button] : dpadButtons) {
            if (IsSameAimItem((ItemId)DPAD_GET_CUR_FORM_BTN_ITEM(slot), item) &&
                gSaveContext.shipSaveContext.dpad.status[slot] != BTN_DISABLED) {
                return button;
            }
        }
    }
    return 0;
}

// Aim: holding the action aims the bow or the hookshot, by pressing the button the item is on, exactly as if that
// button had been pressed. The item Link is holding, or else the one aimed last, is preferred.
ItemId sLastAimItem = ITEM_BOW;
bool sAimStarted = false;

void StartAiming(OSContPad* pad) {
    if (!IsInGameplay()) {
        return;
    }
    Player* player = GET_PLAYER(gPlayState);
    if (player->transformation != PLAYER_FORM_HUMAN || IsAimingInFirstPerson(player)) {
        return;
    }

    ItemId heldItem = (ItemId)player->heldItemId;
    const ItemId candidates[] = { IsAimItem(heldItem) ? heldItem : sLastAimItem, ITEM_BOW, ITEM_HOOKSHOT };
    for (ItemId item : candidates) {
        u16 button = FindItemButton(item);
        if (button != 0) {
            pad->button |= button;
            sLastAimItem = item;
            sAimStarted = true;
            return;
        }
    }
}

// Letting go of Aim leaves first-person aiming the way the original game does, keeping the item in hand. A is used
// rather than R, since the Arrow Cycle option uses R while aiming. Over-the-shoulder aiming (while Z-targeting) ends
// on its own when Z is released, as in the original game.
void StopAiming(OSContPad* pad) {
    if (!sAimStarted) {
        return;
    }
    sAimStarted = false;
    if (IsInGameplay() && IsAimingInFirstPerson(GET_PLAYER(gPlayState))) {
        pad->button |= BTN_A;
    }
}

// Buttons held this tick only through mouse bindings (not also through a key or the controller).
CONTROLLERBUTTONS_T GetMouseOnlyButtons() {
    CONTROLLERBUTTONS_T mouseButtons = 0;
    CONTROLLERBUTTONS_T otherButtons = 0;
    auto controller = Ship::Context::GetRawInstance()->GetControlDeck()->GetControllerByPort(0);
    for (const auto& [bitmask, button] : controller->GetAllButtons()) {
        for (const auto& [id, mapping] : button->GetAllButtonMappings()) {
            CONTROLLERBUTTONS_T held = 0;
            mapping->UpdatePad(held);
            if (mapping->GetPhysicalDeviceType() == Ship::PhysicalDeviceType::Mouse) {
                mouseButtons |= held;
            } else {
                otherButtons |= held;
            }
        }
    }
    return mouseButtons & ~otherButtons;
}

// Mouse buttons only act during gameplay: in the pause menu, text boxes, cutscenes and on the title and file select
// screens they do nothing (left click would otherwise be B, which closes menus and skips text). A click still held
// when gameplay resumes stays ignored until it is released.
CONTROLLERBUTTONS_T sIgnoredMouseButtons = 0;

void IgnoreMouseButtonsOutsideGameplay(OSContPad* pad) {
    CONTROLLERBUTTONS_T mouseOnly = GetMouseOnlyButtons();
    if (IsInGameplay()) {
        sIgnoredMouseButtons &= mouseOnly;
    } else {
        sIgnoredMouseButtons |= mouseOnly;
    }
    pad->button &= ~(sIgnoredMouseButtons & mouseOnly);
}

} // namespace

extern "C" void PcActions_TranslatePad(OSContPad* pad) {
    // The previous tick's ocarina request has been handled by the player update by now.
    sOcarinaOverrideSlot = EQUIP_SLOT_NONE;

    IgnoreMouseButtonsOutsideGameplay(pad);

    CONTROLLERBUTTONS_T actions = pad->button & BTN_CUSTOM_PC_ALL;
    pad->button &= ~BTN_CUSTOM_PC_ALL;
    CONTROLLERBUTTONS_T pressed = actions & ~sPrevActions;
    sPrevActions = actions;

    // Decided once when pressed, then held as long as the key is, so "hold A" mechanics keep working (Goron roll,
    // Zora fast swim, Deku flower launch, pushing blocks...). A press made while the game was not accepting player
    // input yet (scene fade-in, entrance cutscene) is re-checked while the key is held, so it takes effect as soon
    // as control returns.
    for (CONTROLLERBUTTONS_T action : kAButtonActions) {
        if (!(actions & action)) {
            sLatchedA &= ~action;
            sWaitingForGameplay &= ~action;
        } else if ((pressed & action) || (sWaitingForGameplay & action)) {
            if (ShouldActionPressA(action)) {
                sLatchedA |= action;
                sWaitingForGameplay &= ~action;
            } else {
                sLatchedA &= ~action;
                if ((pressed & action) && !IsInGameplay()) {
                    sWaitingForGameplay |= action;
                }
            }
        }
    }
    if (sLatchedA != 0) {
        pad->button |= BTN_A;
    }

    if (pressed & BTN_CUSTOM_PC_AIM) {
        StartAiming(pad);
    } else if (!(actions & BTN_CUSTOM_PC_AIM)) {
        StopAiming(pad);
    }

    if (actions & BTN_CUSTOM_PC_WALK) {
        pad->stick_x = (s8)(pad->stick_x * kWalkStickScale);
        pad->stick_y = (s8)(pad->stick_y * kWalkStickScale);
    }

    if (pressed & BTN_CUSTOM_PC_INVENTORY) {
        TogglePausePage(pad, PAUSE_ITEM);
    }
    if (pressed & BTN_CUSTOM_PC_MAP) {
        TogglePausePage(pad, PAUSE_MAP);
    }
    if (pressed & BTN_CUSTOM_PC_MASKS) {
        TogglePausePage(pad, PAUSE_MASK);
    }
    if (pressed & BTN_CUSTOM_PC_OCARINA) {
        RequestOcarina(pad);
    }
}

extern "C" void PcActions_ApplyPcLayout(void) {
    auto controller = Ship::Context::GetRawInstance()->GetControlDeck()->GetControllerByPort(0);
    controller->ClearAllMappingsForDeviceType(Ship::PhysicalDeviceType::Keyboard);
    controller->ClearAllMappingsForDeviceType(Ship::PhysicalDeviceType::Mouse);

    const std::pair<CONTROLLERBUTTONS_T, Ship::KbScancode> keys[] = {
        { BTN_CUSTOM_PC_INTERACT, Ship::LUS_KB_E },
        { BTN_CUSTOM_PC_ROLL, Ship::LUS_KB_SPACE },
        { BTN_CUSTOM_PC_WALK, Ship::LUS_KB_CONTROL },
        { BTN_CUSTOM_PC_INVENTORY, Ship::LUS_KB_TAB },
        { BTN_CUSTOM_PC_MAP, Ship::LUS_KB_M },
        { BTN_CUSTOM_PC_MASKS, Ship::LUS_KB_X },
        { BTN_CUSTOM_PC_OCARINA, Ship::LUS_KB_C },
        { BTN_Z, Ship::LUS_KB_Q },
        { BTN_R, Ship::LUS_KB_R },
        // C buttons on both the number row and, as in the original keyboard layout, the arrow keys, which also makes
        // the arrows equip items in the pause menu and play ocarina notes.
        { BTN_CUP, Ship::LUS_KB_F },
        { BTN_CLEFT, Ship::LUS_KB_1 },
        { BTN_CDOWN, Ship::LUS_KB_2 },
        { BTN_CRIGHT, Ship::LUS_KB_3 },
        { BTN_CUP, Ship::LUS_KB_ARROWKEY_UP },
        { BTN_CLEFT, Ship::LUS_KB_ARROWKEY_LEFT },
        { BTN_CDOWN, Ship::LUS_KB_ARROWKEY_DOWN },
        { BTN_CRIGHT, Ship::LUS_KB_ARROWKEY_RIGHT },
        { BTN_DUP, Ship::LUS_KB_4 },
        { BTN_DRIGHT, Ship::LUS_KB_5 },
        { BTN_DDOWN, Ship::LUS_KB_6 },
        { BTN_DLEFT, Ship::LUS_KB_7 },
        { BTN_START, Ship::LUS_KB_ENTER },
    };
    for (const auto& [bitmask, scancode] : keys) {
        auto button = controller->GetButton(bitmask);
        auto mapping = std::make_shared<Ship::KeyboardKeyToButtonMapping>(0, bitmask, scancode);
        button->AddButtonMapping(mapping);
        mapping->SaveToConfig();
        button->SaveButtonMappingIdsToConfig();
    }

    const std::pair<CONTROLLERBUTTONS_T, Ship::MouseBtn> mouseButtons[] = {
        { BTN_B, Ship::LUS_MOUSE_BTN_LEFT },
        { BTN_CUSTOM_PC_AIM, Ship::LUS_MOUSE_BTN_RIGHT },
    };
    for (const auto& [bitmask, mouseButton] : mouseButtons) {
        auto button = controller->GetButton(bitmask);
        auto mapping = std::make_shared<Ship::MouseButtonToButtonMapping>(0, bitmask, mouseButton);
        button->AddButtonMapping(mapping);
        mapping->SaveToConfig();
        button->SaveButtonMappingIdsToConfig();
    }

    const std::pair<Ship::Direction, Ship::KbScancode> movement[] = {
        { Ship::UP, Ship::LUS_KB_W },
        { Ship::DOWN, Ship::LUS_KB_S },
        { Ship::LEFT, Ship::LUS_KB_A },
        { Ship::RIGHT, Ship::LUS_KB_D },
    };
    auto stick = controller->GetLeftStick();
    for (const auto& [direction, scancode] : movement) {
        auto mapping =
            std::make_shared<Ship::KeyboardKeyToAxisDirectionMapping>(0, Ship::LEFT_STICK, direction, scancode);
        stick->AddAxisDirectionMapping(direction, mapping);
        mapping->SaveToConfig();
    }
    stick->SaveAxisDirectionMappingIdsToConfig();

    // Options the layout relies on: mouse controls, items 4-7 on the D-pad, left click firing the bow/hookshot,
    // and Tab no longer toggling alternate assets (it opens the inventory now).
    const std::pair<const char*, s32> cvars[] = {
        { CVAR_MOUSE_ENABLED, 1 },
        { "gSettings.Mouse.DefaultBindingsApplied", 1 },
        { "gEnhancements.Dpad.DpadEquips", 1 },
        { "gEnhancements.Equipment.ActiveItemOnB", 1 },
        { "gEnhancements.Mods.AlternateAssetsHotkey", 0 },
    };
    for (const auto& [name, value] : cvars) {
        CVarSetInteger(name, value);
        ShipInit::Init(name);
    }
    Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
}

static void RegisterPcActions() {
    // Reports the ocarina on the C button borrowed by RequestOcarina, for the current tick only.
    COND_VB_SHOULD(VB_GET_ITEM_ON_BUTTON, true, {
        EquipSlot slot = (EquipSlot)va_arg(args, int);
        ItemId* item = va_arg(args, ItemId*);
        bool isDpad = (bool)va_arg(args, int);

        if (!isDpad && sOcarinaOverrideSlot != EQUIP_SLOT_NONE && slot == sOcarinaOverrideSlot) {
            *item = ITEM_OCARINA_OF_TIME;
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterPcActions, {});
