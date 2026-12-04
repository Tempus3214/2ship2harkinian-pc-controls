#include "2s2h/PcControls/Prompts.h"
#include "2s2h/PcControls/Actions.h"
#include "2s2h/PcControls/Mouse.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>

#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/controller/controldeck/ControlDeck.h>

// BTN_CUSTOM_OCARINA_* (the custom ocarina note buttons)
#include "2s2h/BenPort.h"

extern "C" {
#include "controller.h"
#include "message_data_fmt_nes.h"
// Resource paths of the original font characters, indexed by character code - 0x20.
extern const char* fontTbl[];
char* ResourceMgr_LoadTexOrDListByName(const char* filePath);
}

namespace {

// ---------------------------------------------------------------------------------------------------------------------
// Which device the player is using
// ---------------------------------------------------------------------------------------------------------------------

enum class InputDevice { KeyboardMouse, Controller };

InputDevice sActiveDevice = InputDevice::KeyboardMouse;
bool sActiveDeviceKnown = false;

// Stick values range from 0 to 85; requiring about half a tilt ignores stick drift.
constexpr f32 kStickActivityThreshold = 40.0f;

bool IsKeyboardOrMouse(Ship::PhysicalDeviceType type) {
    return type == Ship::PhysicalDeviceType::Keyboard || type == Ship::PhysicalDeviceType::Mouse;
}

std::shared_ptr<Ship::Controller> GetPort1() {
    return Ship::Context::GetRawInstance()->GetControlDeck()->GetControllerByPort(0);
}

bool ShowKeyboardMousePrompts() {
    switch (CVarGetInteger(CVAR_PC_BUTTON_PROMPTS, PC_PROMPTS_AUTOMATIC)) {
        case PC_PROMPTS_KEYBOARD_MOUSE:
            return true;
        case PC_PROMPTS_ORIGINAL:
            return false;
        default:
            return sActiveDevice == InputDevice::KeyboardMouse;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Which key or mouse button is bound
// ---------------------------------------------------------------------------------------------------------------------

// Inputs are identified by their keyboard scancode, or by these offsets for mouse buttons and the key cluster glyph.
constexpr int kMouseInputBase = 0x10000;
constexpr int kKeyClusterInput = 0x20000;

const std::unordered_map<int, char> kScancodeCharacters = {
    { Ship::LUS_KB_A, 'A' }, { Ship::LUS_KB_B, 'B' }, { Ship::LUS_KB_C, 'C' }, { Ship::LUS_KB_D, 'D' },
    { Ship::LUS_KB_E, 'E' }, { Ship::LUS_KB_F, 'F' }, { Ship::LUS_KB_G, 'G' }, { Ship::LUS_KB_H, 'H' },
    { Ship::LUS_KB_I, 'I' }, { Ship::LUS_KB_J, 'J' }, { Ship::LUS_KB_K, 'K' }, { Ship::LUS_KB_L, 'L' },
    { Ship::LUS_KB_M, 'M' }, { Ship::LUS_KB_N, 'N' }, { Ship::LUS_KB_O, 'O' }, { Ship::LUS_KB_P, 'P' },
    { Ship::LUS_KB_Q, 'Q' }, { Ship::LUS_KB_R, 'R' }, { Ship::LUS_KB_S, 'S' }, { Ship::LUS_KB_T, 'T' },
    { Ship::LUS_KB_U, 'U' }, { Ship::LUS_KB_V, 'V' }, { Ship::LUS_KB_W, 'W' }, { Ship::LUS_KB_X, 'X' },
    { Ship::LUS_KB_Y, 'Y' }, { Ship::LUS_KB_Z, 'Z' }, { Ship::LUS_KB_0, '0' }, { Ship::LUS_KB_1, '1' },
    { Ship::LUS_KB_2, '2' }, { Ship::LUS_KB_3, '3' }, { Ship::LUS_KB_4, '4' }, { Ship::LUS_KB_5, '5' },
    { Ship::LUS_KB_6, '6' }, { Ship::LUS_KB_7, '7' }, { Ship::LUS_KB_8, '8' }, { Ship::LUS_KB_9, '9' },
};

bool IsArrowKey(int input) {
    return input == Ship::LUS_KB_ARROWKEY_UP || input == Ship::LUS_KB_ARROWKEY_DOWN ||
           input == Ship::LUS_KB_ARROWKEY_LEFT || input == Ship::LUS_KB_ARROWKEY_RIGHT;
}

bool IsMouseInput(int input) {
    return input >= kMouseInputBase && input < kKeyClusterInput;
}

bool HasGlyph(int input) {
    if (IsMouseInput(input)) {
        int mouseButton = input - kMouseInputBase;
        return mouseButton == Ship::LUS_MOUSE_BTN_LEFT || mouseButton == Ship::LUS_MOUSE_BTN_MIDDLE ||
               mouseButton == Ship::LUS_MOUSE_BTN_RIGHT;
    }
    return input == kKeyClusterInput || IsArrowKey(input) || kScancodeCharacters.contains(input) ||
           input == Ship::LUS_KB_SPACE || input == Ship::LUS_KB_SHIFT || input == Ship::LUS_KB_RSHIFT ||
           input == Ship::LUS_KB_ENTER || input == Ship::LUS_KB_TAB;
}

// Mapping ids encode the physical input, e.g. "P0-B16384-KB46" (key 46) or "P0-B16384-MOUSE0" (left button).
int ParseInputFromMappingId(const std::string& id) {
    size_t pos = id.rfind("-KB");
    if (pos != std::string::npos) {
        return std::atoi(id.c_str() + pos + 3);
    }
    pos = id.rfind("-MOUSE");
    if (pos != std::string::npos) {
        return kMouseInputBase + std::atoi(id.c_str() + pos + 6);
    }
    return -1;
}

// When several keys are bound to the same button, show the mouse button first, then arrow keys (the original
// keyboard layout's C buttons), then letters, then numbers.
int InputPriority(int input) {
    if (IsMouseInput(input)) {
        return 0;
    }
    if (IsArrowKey(input)) {
        return 1;
    }
    auto character = kScancodeCharacters.find(input);
    if (character != kScancodeCharacters.end()) {
        return std::isdigit(character->second) ? 3 : 2;
    }
    return 4;
}

// The keyboard or mouse input bound to a button (or PC action) that can be drawn, or -1.
int FindKeyboardMouseInput(CONTROLLERBUTTONS_T bitmask) {
    auto button = GetPort1()->GetButton(bitmask);
    if (button == nullptr) {
        return -1;
    }

    int best = -1;
    int bestPriority = INT_MAX;
    for (const auto& [id, mapping] : button->GetAllButtonMappings()) {
        if (!IsKeyboardOrMouse(mapping->GetPhysicalDeviceType())) {
            continue;
        }
        int input = ParseInputFromMappingId(id);
        if (input < 0 || !HasGlyph(input)) {
            continue;
        }
        int priority = InputPriority(input);
        if (priority < bestPriority || (priority == bestPriority && input < best)) {
            best = input;
            bestPriority = priority;
        }
    }
    return best;
}

bool IsMovementBoundToKeys() {
    for (const auto& [direction, mappings] : GetPort1()->GetLeftStick()->GetAllAxisDirectionMappings()) {
        for (const auto& [id, mapping] : mappings) {
            if (IsKeyboardOrMouse(mapping->GetPhysicalDeviceType())) {
                return true;
            }
        }
    }
    return false;
}

// A in a text box usually means "interact" (talk, open, check...), but tutorials also use it for moves like rolling
// or swimming, which belong to the Roll action. The words around the button tell them apart.
bool SentenceIsAboutMoving(const u8* text, s32 textLen, s32 index) {
    static const char* kMovementWords[] = { "roll", "curl", "spin", "swim", "jump", "flip", "hop", "dash", "gallop" };
    constexpr s32 kMaxReach = 60;

    auto isSentenceEnd = [](u8 c) { return c == '.' || c == '!' || c == '?'; };
    s32 start = index;
    while (start > 0 && index - start < kMaxReach && !isSentenceEnd(text[start - 1])) {
        start--;
    }
    s32 end = index + 1;
    while (end < textLen && end - index < kMaxReach && !isSentenceEnd(text[end])) {
        end++;
    }

    std::string sentence;
    for (s32 i = start; i < end; i++) {
        u8 c = text[i];
        sentence += (c >= 0x20 && c < 0x7F) ? (char)std::tolower(c) : ' ';
    }

    for (const char* word : kMovementWords) {
        for (size_t pos = sentence.find(word); pos != std::string::npos; pos = sentence.find(word, pos + 1)) {
            // Whole word starts only, so "hop" does not match "shop".
            if (pos == 0 || !std::isalpha((unsigned char)sentence[pos - 1])) {
                return true;
            }
        }
    }
    return false;
}

int ResolveInputForButtonCharacter(u8 character, const u8* text, s32 textLen, s32 index) {
    switch (character) {
        case MESSAGE_BTN_A: {
            bool moving = SentenceIsAboutMoving(text, textLen, index);
            CONTROLLERBUTTONS_T preferred = moving ? BTN_CUSTOM_PC_ROLL : BTN_CUSTOM_PC_INTERACT;
            CONTROLLERBUTTONS_T other = moving ? BTN_CUSTOM_PC_INTERACT : BTN_CUSTOM_PC_ROLL;
            for (CONTROLLERBUTTONS_T bitmask : { preferred, (CONTROLLERBUTTONS_T)BTN_A, other }) {
                int input = FindKeyboardMouseInput(bitmask);
                if (input >= 0) {
                    return input;
                }
            }
            return -1;
        }
        case MESSAGE_BTN_B:
            return FindKeyboardMouseInput(BTN_B);
        case MESSAGE_BTN_L:
            return FindKeyboardMouseInput(BTN_L);
        case MESSAGE_BTN_R:
            return FindKeyboardMouseInput(BTN_R);
        case MESSAGE_BTN_Z:
        case MESSAGE_Z_TARGET:
            return FindKeyboardMouseInput(BTN_Z);
        case MESSAGE_BTN_CUP:
            return FindKeyboardMouseInput(BTN_CUP);
        case MESSAGE_BTN_CDOWN:
            return FindKeyboardMouseInput(BTN_CDOWN);
        case MESSAGE_BTN_CLEFT:
            return FindKeyboardMouseInput(BTN_CLEFT);
        case MESSAGE_BTN_CRIGHT:
            return FindKeyboardMouseInput(BTN_CRIGHT);
        case MESSAGE_BTN_C:
            // "C Buttons" in general
            for (CONTROLLERBUTTONS_T bitmask : { BTN_CLEFT, BTN_CDOWN, BTN_CRIGHT, BTN_CUP }) {
                if (FindKeyboardMouseInput(bitmask) >= 0) {
                    return kKeyClusterInput;
                }
            }
            return -1;
        case MESSAGE_CONTROL_PAD:
            return IsMovementBoundToKeys() ? kKeyClusterInput : -1;
        default:
            return -1;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Glyphs, drawn in the style of the original R and Z button characters: a 13x14 key with the symbol cut out
// ---------------------------------------------------------------------------------------------------------------------

constexpr int kGlyphSize = 16;
constexpr int kKeyWidth = 13;
constexpr int kKeyHeight = 14;
using Pixels = std::array<u8, kGlyphSize * kGlyphSize>; // 4-bit intensities, one per pixel

struct Glyph {
    alignas(8) u8 texture[kGlyphSize * kGlyphSize / 2]; // 16x16 I4, like the font characters
};

Pixels BlankKey() {
    Pixels pixels{};
    for (int y = 0; y < kKeyHeight; y++) {
        for (int x = 0; x < kKeyWidth; x++) {
            bool edgeX = (x == 0) || (x == kKeyWidth - 1);
            bool edgeY = (y == 0) || (y == kKeyHeight - 1);
            pixels[y * kGlyphSize + x] = (edgeX && edgeY) ? 3 : ((edgeX || edgeY) ? 8 : 15);
        }
    }
    return pixels;
}

// Art rows are 14 characters wide. On a key, '#' is cut out and '+' half cut out; on its own, '#' is drawn.
Pixels KeyWithSymbol(const char* const* rows, int rowCount) {
    Pixels pixels = BlankKey();
    for (int y = 0; y < rowCount; y++) {
        for (int x = 0; rows[y][x] != '\0' && x < kGlyphSize; x++) {
            if (rows[y][x] == '#') {
                pixels[y * kGlyphSize + x] = 0;
            } else if (rows[y][x] == '+') {
                pixels[y * kGlyphSize + x] = 6;
            }
        }
    }
    return pixels;
}

Pixels Symbol(const char* const* rows, int rowCount) {
    Pixels pixels{};
    for (int y = 0; y < rowCount; y++) {
        for (int x = 0; rows[y][x] != '\0' && x < kGlyphSize; x++) {
            pixels[y * kGlyphSize + x] = (rows[y][x] == '#') ? 15 : ((rows[y][x] == '+') ? 8 : 0);
        }
    }
    return pixels;
}

// One of the game's own font characters scaled down to fit a box, as 4-bit coverage. `strength` thickens the strokes
// so they stay as bold as the original button letters after scaling.
struct ScaledCharacter {
    int width = 0;
    int height = 0;
    std::array<u8, kGlyphSize * kGlyphSize> coverage{};
};

bool ScaleFontCharacter(char letter, int boxWidth, int boxHeight, f32 strength, ScaledCharacter& out) {
    const char* path = fontTbl[letter - ' '];
    const u8* raw = (const u8*)ResourceMgr_LoadTexOrDListByName(path);
    if (raw == nullptr) {
        return false;
    }

    Pixels source{};
    for (int i = 0; i < kGlyphSize * kGlyphSize / 2; i++) {
        source[i * 2] = raw[i] >> 4;
        source[i * 2 + 1] = raw[i] & 0xF;
    }

    int minX = kGlyphSize, minY = kGlyphSize, maxX = -1, maxY = -1;
    for (int y = 0; y < kGlyphSize; y++) {
        for (int x = 0; x < kGlyphSize; x++) {
            if (source[y * kGlyphSize + x] > 2) {
                minX = std::min(minX, x);
                minY = std::min(minY, y);
                maxX = std::max(maxX, x);
                maxY = std::max(maxY, y);
            }
        }
    }
    if (maxX < 0) {
        return false;
    }

    int sourceWidth = maxX - minX + 1;
    int sourceHeight = maxY - minY + 1;
    f32 scale = std::min({ (f32)boxWidth / sourceWidth, (f32)boxHeight / sourceHeight, 1.0f });
    out.width = std::max(1, (int)(sourceWidth * scale + 0.5f));
    out.height = std::max(1, (int)(sourceHeight * scale + 0.5f));

    constexpr int kSamples = 4;
    for (int y = 0; y < out.height; y++) {
        for (int x = 0; x < out.width; x++) {
            f32 sum = 0.0f;
            for (int sy = 0; sy < kSamples; sy++) {
                for (int sx = 0; sx < kSamples; sx++) {
                    int px = std::min(maxX, minX + (int)((x + (sx + 0.5f) / kSamples) / scale));
                    int py = std::min(maxY, minY + (int)((y + (sy + 0.5f) / kSamples) / scale));
                    sum += source[py * kGlyphSize + px];
                }
            }
            out.coverage[y * kGlyphSize + x] = (u8)std::min(15.0f, (sum / (kSamples * kSamples)) * strength + 0.5f);
        }
    }
    return true;
}

// A key with one of the game's own font characters cut out of it, scaled down to fit like the original R and Z.
bool LetterKey(char letter, Pixels& out) {
    // Space inside the key used by the original R and Z letters
    constexpr int kBoxX = 3, kBoxY = 2, kBoxWidth = 7, kBoxHeight = 9;
    ScaledCharacter character;
    if (!ScaleFontCharacter(letter, kBoxWidth, kBoxHeight, 1.9f, character)) {
        return false;
    }

    out = BlankKey();
    int offsetX = kBoxX + (kBoxWidth - character.width) / 2;
    int offsetY = kBoxY + (kBoxHeight - character.height) / 2;
    for (int y = 0; y < character.height; y++) {
        for (int x = 0; x < character.width; x++) {
            u8& pixel = out[(offsetY + y) * kGlyphSize + offsetX + x];
            pixel = (u8)std::max(0, pixel - character.coverage[y * kGlyphSize + x]);
        }
    }
    return true;
}

// clang-format off
const char* const kArrowUp[] = {
    "", "", "", "",
    "......+.......",
    ".....###......",
    "....#####.....",
    "...#######....",
    "..+#######+...",
};
const char* const kArrowDown[] = {
    "", "", "", "",
    "..+#######+...",
    "...#######....",
    "....#####.....",
    ".....###......",
    "......+.......",
};
const char* const kArrowLeft[] = {
    "", "",
    "........+.....",
    ".......##.....",
    "......###.....",
    ".....####.....",
    "....+####.....",
    ".....####.....",
    "......###.....",
    ".......##.....",
    "........+.....",
};
const char* const kArrowRight[] = {
    "", "",
    "....+.........",
    "....##........",
    "....###.......",
    "....####......",
    "....####+.....",
    "....####......",
    "....###.......",
    "....##........",
    "....+.........",
};
const char* const kSpace[] = {
    "", "", "", "", "", "", "",
    "..##.....##...",
    "..##.....##...",
    "..#########...",
    "..#########...",
};
const char* const kShift[] = {
    "", "",
    "......#.......",
    ".....###......",
    "....##.##.....",
    "...##...##....",
    "..####.####...",
    "....##.##.....",
    "....##.##.....",
    "....##.##.....",
    "....#####.....",
};
const char* const kEnter[] = {
    "", "", "",
    "........##....",
    "........##....",
    "........##....",
    "...#....##....",
    "..##....##....",
    ".#########....",
    "..##..........",
    "...#..........",
};
const char* const kTab[] = {
    "", "", "", "",
    "......#...#...",
    "......##..#...",
    "..#######.#...",
    "......##..#...",
    "......#...#...",
};
const char* const kMouseLeft[] = {
    "..#####.####..",
    ".######.#####.",
    ".######.#...#.",
    ".######.#...#.",
    ".######.#####.",
    "..............",
    ".############.",
    ".############.",
    ".############.",
    ".############.",
    ".############.",
    "..##########..",
    "...########...",
};
const char* const kMouseRight[] = {
    "..####.#####..",
    ".#####.######.",
    ".#...#.######.",
    ".#...#.######.",
    ".#####.######.",
    "..............",
    ".############.",
    ".############.",
    ".############.",
    ".############.",
    ".############.",
    "..##########..",
    "...########...",
};
const char* const kMouseMiddle[] = {
    "..####..####..",
    ".#####..#####.",
    ".#...####...#.",
    ".#...####...#.",
    ".#####..#####.",
    "..............",
    ".############.",
    ".############.",
    ".############.",
    ".############.",
    ".############.",
    "..##########..",
    "...########...",
};
// Four small keys, like WASD or the arrow keys
const char* const kKeyCluster[] = {
    "", "", "",
    ".....+##+.....",
    ".....####.....",
    ".....####.....",
    ".....+##+.....",
    "",
    ".+##++##++##+.",
    ".############.",
    ".############.",
    ".+##++##++##+.",
};
// clang-format on

#define ROWS(art) art, (int)(sizeof(art) / sizeof(art[0]))

bool BuildPixels(int input, Pixels& pixels) {
    if (IsMouseInput(input)) {
        switch (input - kMouseInputBase) {
            case Ship::LUS_MOUSE_BTN_LEFT:
                pixels = Symbol(ROWS(kMouseLeft));
                return true;
            case Ship::LUS_MOUSE_BTN_RIGHT:
                pixels = Symbol(ROWS(kMouseRight));
                return true;
            case Ship::LUS_MOUSE_BTN_MIDDLE:
                pixels = Symbol(ROWS(kMouseMiddle));
                return true;
            default:
                return false;
        }
    }

    switch (input) {
        case kKeyClusterInput:
            pixels = Symbol(ROWS(kKeyCluster));
            return true;
        case Ship::LUS_KB_ARROWKEY_UP:
            pixels = KeyWithSymbol(ROWS(kArrowUp));
            return true;
        case Ship::LUS_KB_ARROWKEY_DOWN:
            pixels = KeyWithSymbol(ROWS(kArrowDown));
            return true;
        case Ship::LUS_KB_ARROWKEY_LEFT:
            pixels = KeyWithSymbol(ROWS(kArrowLeft));
            return true;
        case Ship::LUS_KB_ARROWKEY_RIGHT:
            pixels = KeyWithSymbol(ROWS(kArrowRight));
            return true;
        case Ship::LUS_KB_SPACE:
            pixels = KeyWithSymbol(ROWS(kSpace));
            return true;
        case Ship::LUS_KB_SHIFT:
        case Ship::LUS_KB_RSHIFT:
            pixels = KeyWithSymbol(ROWS(kShift));
            return true;
        case Ship::LUS_KB_ENTER:
            pixels = KeyWithSymbol(ROWS(kEnter));
            return true;
        case Ship::LUS_KB_TAB:
            pixels = KeyWithSymbol(ROWS(kTab));
            return true;
        default: {
            auto character = kScancodeCharacters.find(input);
            return character != kScancodeCharacters.end() && LetterKey(character->second, pixels);
        }
    }
}

// Glyphs are built once per input and never modified afterwards, so the renderer can cache them by address.
std::unordered_map<int, std::unique_ptr<Glyph>> sGlyphs;

const Glyph* GetGlyph(int input) {
    auto cached = sGlyphs.find(input);
    if (cached != sGlyphs.end()) {
        return cached->second.get();
    }

    std::unique_ptr<Glyph> glyph = nullptr;
    Pixels pixels{};
    if (BuildPixels(input, pixels)) {
        glyph = std::make_unique<Glyph>();
        for (int i = 0; i < kGlyphSize * kGlyphSize / 2; i++) {
            glyph->texture[i] = (u8)((pixels[i * 2] << 4) | pixels[i * 2 + 1]);
        }
    }
    const Glyph* result = glyph.get();
    sGlyphs[input] = std::move(glyph);
    return result;
}

// ---------------------------------------------------------------------------------------------------------------------
// Pause menu and ocarina icons. Unlike text characters, the original icons are 8-bit intensity/alpha textures showing
// a white button with a black symbol, so the key is drawn the same way: white, with the symbol in black.
// ---------------------------------------------------------------------------------------------------------------------

bool IsDrawnOnKey(int input) {
    return !IsMouseInput(input) && input != kKeyClusterInput;
}

bool DrawKeyIcon(u8* ia8, int width, int height, int input, int offsetX, int offsetY) {
    Pixels pixels{};
    if (!BuildPixels(input, pixels)) {
        return false;
    }
    bool onKey = IsDrawnOnKey(input);
    Pixels shape = onKey ? BlankKey() : pixels;

    for (int y = 0; y < kGlyphSize && offsetY + y < height; y++) {
        for (int x = 0; x < kGlyphSize && offsetX + x < width; x++) {
            u8 alpha = shape[y * kGlyphSize + x];
            if (alpha == 0) {
                continue;
            }
            u8 intensity = onKey ? pixels[y * kGlyphSize + x] : 15;
            ia8[(offsetY + y) * width + offsetX + x] = (u8)((intensity << 4) | alpha);
        }
    }
    return true;
}

// The original page tabs are arrow-shaped buttons with a serif letter. The tab is kept and only the letter is
// replaced: the letter area is filled in from the surrounding shading, and the bound key is written in the same
// black-outlined white style.
struct TabLayout {
    const char* texture;
    char letter;
    int boxX0, boxY0, boxX1, boxY1; // Area of the original letter
};

const TabLayout kZTab = { "__OTR__icon_item_static_yar/gZButtonTex", 'Z', 8, 7, 16, 15 };
const TabLayout kRTab = { "__OTR__icon_item_static_yar/gRButtonTex", 'R', 6, 7, 15, 15 };
constexpr int kTabWidth = 24;
constexpr int kTabHeight = 32;

// The shape to write on a tab for an input: the font character for letters and numbers, the symbol otherwise.
bool TabMark(int input, int boxWidth, int boxHeight, ScaledCharacter& mark) {
    auto character = kScancodeCharacters.find(input);
    if (character != kScancodeCharacters.end()) {
        return ScaleFontCharacter(character->second, boxWidth, boxHeight, 1.6f, mark);
    }

    Pixels pixels{};
    if (!BuildPixels(input, pixels)) {
        return false;
    }
    bool onKey = IsDrawnOnKey(input);
    int minX = kGlyphSize, minY = kGlyphSize, maxX = -1, maxY = -1;
    for (int y = 0; y < kGlyphSize; y++) {
        for (int x = 0; x < kGlyphSize; x++) {
            bool inMark = onKey ? (pixels[y * kGlyphSize + x] < 8 && BlankKey()[y * kGlyphSize + x] == 15)
                                : (pixels[y * kGlyphSize + x] > 0);
            if (inMark) {
                minX = std::min(minX, x);
                minY = std::min(minY, y);
                maxX = std::max(maxX, x);
                maxY = std::max(maxY, y);
            }
        }
    }
    if (maxX < 0) {
        return false;
    }
    mark.width = maxX - minX + 1;
    mark.height = maxY - minY + 1;
    for (int y = 0; y < mark.height; y++) {
        for (int x = 0; x < mark.width; x++) {
            u8 value = pixels[(minY + y) * kGlyphSize + minX + x];
            mark.coverage[y * kGlyphSize + x] = onKey ? (u8)(15 - value) : value;
        }
    }
    return true;
}

bool BuildTabIcon(const TabLayout& tab, int input, u8* ia8) {
    const u8* original = (const u8*)ResourceMgr_LoadTexOrDListByName(tab.texture);
    if (original == nullptr) {
        return false;
    }
    std::memcpy(ia8, original, kTabWidth * kTabHeight);

    int boxWidth = tab.boxX1 - tab.boxX0 + 1;
    int boxHeight = tab.boxY1 - tab.boxY0 + 1;
    ScaledCharacter mark;
    if (!TabMark(input, boxWidth - 1, boxHeight, mark)) {
        return false;
    }

    // Fill in the old letter from the shading on either side of it
    for (int y = tab.boxY0; y <= tab.boxY1; y++) {
        int left = ia8[y * kTabWidth + tab.boxX0 - 1] >> 4;
        int right = ia8[y * kTabWidth + tab.boxX1 + 1] >> 4;
        for (int x = tab.boxX0; x <= tab.boxX1; x++) {
            f32 t = (f32)(x - tab.boxX0 + 1) / (boxWidth + 1);
            int intensity = (int)(left + (right - left) * t + 0.5f);
            u8& pixel = ia8[y * kTabWidth + x];
            pixel = (u8)((intensity << 4) | (pixel & 0xF));
        }
    }

    // Black outline, then the white mark
    auto covered = [&](int x, int y) {
        int mx = x - (tab.boxX0 + (boxWidth - mark.width) / 2);
        int my = y - (tab.boxY0 + (boxHeight - mark.height) / 2);
        return mx >= 0 && my >= 0 && mx < mark.width && my < mark.height && mark.coverage[my * kGlyphSize + mx] > 4;
    };
    for (int y = 0; y < kTabHeight; y++) {
        for (int x = 0; x < kTabWidth; x++) {
            u8& pixel = ia8[y * kTabWidth + x];
            if (covered(x, y)) {
                pixel = (u8)(0xF0 | (pixel & 0xF));
                continue;
            }
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (covered(x + dx, y + dy)) {
                        pixel &= 0x0F;
                    }
                }
            }
        }
    }
    return true;
}

// Icon textures are built once per combination of bound inputs and never modified, like the text glyphs.
std::unordered_map<std::string, std::unique_ptr<u8[]>> sIcons;

template <typename Builder> const u8* GetIcon(const std::string& key, int size, Builder build) {
    auto cached = sIcons.find(key);
    if (cached != sIcons.end()) {
        return cached->second.get();
    }
    std::unique_ptr<u8[]> icon(new u8[size]());
    if (!build(icon.get())) {
        icon.reset();
    }
    const u8* result = icon.get();
    sIcons[key] = std::move(icon);
    return result;
}

const u8* GetTabIcon(const TabLayout& tab, int input) {
    // Keep the original tab when the key shows the same letter (R on the R key)
    auto character = kScancodeCharacters.find(input);
    if (input < 0 || (character != kScancodeCharacters.end() && character->second == tab.letter)) {
        return nullptr;
    }
    return GetIcon(std::string("tab") + tab.letter + std::to_string(input), kTabWidth * kTabHeight,
                   [&](u8* ia8) { return BuildTabIcon(tab, input, ia8); });
}

// A single key centred in an icon of the given size
const u8* GetKeyIcon(int input, int width, int height) {
    if (input < 0) {
        return nullptr;
    }
    return GetIcon("key" + std::to_string(width) + "x" + std::to_string(height) + "-" + std::to_string(input),
                   width * height, [&](u8* ia8) {
                       return DrawKeyIcon(ia8, width, height, input, (width - kKeyWidth) / 2,
                                          (height - kKeyHeight) / 2);
                   });
}

// The three C buttons of "to Equip", as three keys
const u8* GetEquipIcon() {
    int inputs[] = { FindKeyboardMouseInput(BTN_CLEFT), FindKeyboardMouseInput(BTN_CDOWN),
                     FindKeyboardMouseInput(BTN_CRIGHT) };
    for (int input : inputs) {
        if (input < 0) {
            return nullptr;
        }
    }
    constexpr int kWidth = 48, kHeight = 16;
    std::string key = "equip";
    for (int input : inputs) {
        key += "-" + std::to_string(input);
    }
    return GetIcon(key, kWidth * kHeight, [&](u8* ia8) {
        for (int i = 0; i < 3; i++) {
            if (!DrawKeyIcon(ia8, kWidth, kHeight, inputs[i], i * 16 + 1, 1)) {
                return false;
            }
        }
        return true;
    });
}

// The key that presses A in menus and when playing the ocarina: Interact, or A itself.
int FindConfirmInput() {
    int input = FindKeyboardMouseInput(BTN_CUSTOM_PC_INTERACT);
    return (input >= 0) ? input : FindKeyboardMouseInput(BTN_A);
}

} // namespace

extern "C" void PcPrompts_Update(void) {
    auto controlDeck = Ship::Context::GetRawInstance()->GetControlDeck();
    if (!sActiveDeviceKnown) {
        // Until the player presses something, assume a connected controller is the one in use.
        sActiveDeviceKnown = true;
        sActiveDevice = controlDeck->GetConnectedPhysicalDeviceManager()->GetConnectedSDLGamepadNames().empty()
                            ? InputDevice::KeyboardMouse
                            : InputDevice::Controller;
    }

    bool usedKeyboardMouse = Mouse_HasMoved();
    bool usedController = false;
    auto noteUse = [&](Ship::PhysicalDeviceType type) {
        if (IsKeyboardOrMouse(type)) {
            usedKeyboardMouse = true;
        } else {
            usedController = true;
        }
    };

    auto controller = GetPort1();
    for (const auto& [bitmask, button] : controller->GetAllButtons()) {
        for (const auto& [id, mapping] : button->GetAllButtonMappings()) {
            CONTROLLERBUTTONS_T pressed = 0;
            mapping->UpdatePad(pressed);
            if (pressed != 0) {
                noteUse(mapping->GetPhysicalDeviceType());
            }
        }
    }
    for (const auto& stick : { controller->GetLeftStick(), controller->GetRightStick() }) {
        for (const auto& [direction, mappings] : stick->GetAllAxisDirectionMappings()) {
            for (const auto& [id, mapping] : mappings) {
                if (mapping->GetNormalizedAxisDirectionValue() > kStickActivityThreshold) {
                    noteUse(mapping->GetPhysicalDeviceType());
                }
            }
        }
    }

    // Switch only on clear input from one side, so prompts never flicker when both are touched at once.
    if (usedKeyboardMouse != usedController) {
        sActiveDevice = usedKeyboardMouse ? InputDevice::KeyboardMouse : InputDevice::Controller;
    }
}

extern "C" s32 PcPrompts_DrawPauseIcon(Gfx** gfxP, PcPauseIcon icon) {
    if (!ShowKeyboardMousePrompts()) {
        return false;
    }

    // Texture size and first vertex of each icon's quad, as in the original display lists
    const u8* texture = nullptr;
    int width = 0, height = 0, vertex = 0;
    switch (icon) {
        case PC_PAUSE_ICON_Z:
            texture = GetTabIcon(kZTab, FindKeyboardMouseInput(BTN_Z));
            width = kTabWidth, height = kTabHeight, vertex = 8;
            break;
        case PC_PAUSE_ICON_R:
            texture = GetTabIcon(kRTab, FindKeyboardMouseInput(BTN_R));
            width = kTabWidth, height = kTabHeight, vertex = 12;
            break;
        case PC_PAUSE_ICON_A:
            texture = GetKeyIcon(FindConfirmInput(), 24, 16);
            width = 24, height = 16, vertex = 0;
            break;
        case PC_PAUSE_ICON_C:
            texture = GetEquipIcon();
            width = 48, height = 16, vertex = 0;
            break;
    }
    if (texture == nullptr) {
        return false;
    }

    Gfx* gfx = *gfxP;
    gDPPipeSync(gfx++);
    // The A and C display lists set their own colour; the page tabs use the panel's current one
    if (icon == PC_PAUSE_ICON_A) {
        gDPSetPrimColor(gfx++, 0, 0, 0, 100, 255, 255);
    } else if (icon == PC_PAUSE_ICON_C) {
        gDPSetPrimColor(gfx++, 0, 0, 255, 150, 0, 255);
    }
    gDPLoadTextureBlock(gfx++, texture, G_IM_FMT_IA, G_IM_SIZ_8b, width, height, 0, G_TX_NOMIRROR | G_TX_WRAP,
                        G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
    gSP2Triangles(gfx++, vertex, vertex + 2, vertex + 3, 0, vertex, vertex + 3, vertex + 1, 0);
    gDPPipeSync(gfx++);
    *gfxP = gfx;
    return true;
}

extern "C" TexturePtr PcPrompts_GetOcarinaNoteTexture(TexturePtr* table, s32 note) {
    if (!ShowKeyboardMousePrompts()) {
        return table[note];
    }

    // Notes in the order of the original tables: A, C-Down, C-Right, C-Left, C-Up
    int input = -1;
    if (CVarGetInteger("gEnhancements.Playback.CustomizeOcarinaControls", 0)) {
        static const CONTROLLERBUTTONS_T kCustomNotes[] = { BTN_CUSTOM_OCARINA_NOTE_D4, BTN_CUSTOM_OCARINA_NOTE_F4,
                                                            BTN_CUSTOM_OCARINA_NOTE_A4, BTN_CUSTOM_OCARINA_NOTE_B4,
                                                            BTN_CUSTOM_OCARINA_NOTE_D5 };
        input = FindKeyboardMouseInput(kCustomNotes[note]);
    } else {
        static const CONTROLLERBUTTONS_T kNotes[] = { BTN_A, BTN_CDOWN, BTN_CRIGHT, BTN_CLEFT, BTN_CUP };
        input = (note == 0) ? FindConfirmInput() : FindKeyboardMouseInput(kNotes[note]);
    }

    const u8* texture = GetKeyIcon(input, 16, 16);
    return (texture != nullptr) ? (TexturePtr)texture : table[note];
}

extern "C" s32 PcPrompts_IsKeyboardMouseActive(void) {
    return sActiveDevice == InputDevice::KeyboardMouse;
}

extern "C" const void* PcPrompts_GetButtonGlyph(u8 character, const u8* text, s32 textLen, s32 index) {
    if (!ShowKeyboardMousePrompts()) {
        return nullptr;
    }

    int input = ResolveInputForButtonCharacter(character, text, textLen, index);
    if (input < 0) {
        return nullptr;
    }

    const Glyph* glyph = GetGlyph(input);
    return (glyph != nullptr) ? glyph->texture : nullptr;
}
