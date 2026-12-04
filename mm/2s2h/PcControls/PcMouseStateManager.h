#pragma once

#include <fast/FastMouseStateManager.h>

/**
 * Replaces libultraship's default capture policy with a game-aware one: the cursor is only captured during
 * actual gameplay, and released for the title screen, file select, pause menu and any open ImGui menu.
 * The policy itself lives in Mouse.cpp (Mouse_RefreshCapture / Mouse_ToggleCaptureOverride).
 */
class PcMouseStateManager : public Fast::FastMouseStateManager {
  public:
    void ToggleMouseCaptureOverride() override;
    void UpdateMouseCapture() override;
};
