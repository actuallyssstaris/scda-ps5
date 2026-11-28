// imgui's platform side on the console: a fixed 1080p display and pad 0 as imgui's gamepad, mapped the
// way imgui_impl_win32 maps XInput.
#include <algorithm>
#include <chrono>

#include <backends/imgui_impl_win32.h>

#include "pad_ps5.h"

namespace {

using Clock = std::chrono::steady_clock;
Clock::time_point g_last;

float Stick(SHORT v, bool negative) {
    constexpr float kDead = 7849.0f;  // XInput's left stick dead zone, as the win32 backend uses
    float f = negative ? -float(v) : float(v);
    return std::clamp((f - kDead) / (32767.0f - kDead), 0.0f, 1.0f);
}

void Pad(ImGuiIO& io) {
    XINPUT_GAMEPAD g{};
    bool touch = false;
    float touch_x = 0;
    if (!ps5pad::Read(0, g, touch, touch_x)) {
        io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
        return;
    }
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    auto button = [&](ImGuiKey key, WORD bit) { io.AddKeyEvent(key, (g.wButtons & bit) != 0); };
    auto analog = [&](ImGuiKey key, float v) { io.AddKeyAnalogEvent(key, v > 0.10f, v); };
    button(ImGuiKey_GamepadStart, XINPUT_GAMEPAD_START);
    button(ImGuiKey_GamepadBack, XINPUT_GAMEPAD_BACK);
    button(ImGuiKey_GamepadFaceLeft, XINPUT_GAMEPAD_X);
    button(ImGuiKey_GamepadFaceRight, XINPUT_GAMEPAD_B);
    button(ImGuiKey_GamepadFaceUp, XINPUT_GAMEPAD_Y);
    button(ImGuiKey_GamepadFaceDown, XINPUT_GAMEPAD_A);
    button(ImGuiKey_GamepadDpadLeft, XINPUT_GAMEPAD_DPAD_LEFT);
    button(ImGuiKey_GamepadDpadRight, XINPUT_GAMEPAD_DPAD_RIGHT);
    button(ImGuiKey_GamepadDpadUp, XINPUT_GAMEPAD_DPAD_UP);
    button(ImGuiKey_GamepadDpadDown, XINPUT_GAMEPAD_DPAD_DOWN);
    button(ImGuiKey_GamepadL1, XINPUT_GAMEPAD_LEFT_SHOULDER);
    button(ImGuiKey_GamepadR1, XINPUT_GAMEPAD_RIGHT_SHOULDER);
    button(ImGuiKey_GamepadL3, XINPUT_GAMEPAD_LEFT_THUMB);
    button(ImGuiKey_GamepadR3, XINPUT_GAMEPAD_RIGHT_THUMB);
    analog(ImGuiKey_GamepadL2, g.bLeftTrigger / 255.0f);
    analog(ImGuiKey_GamepadR2, g.bRightTrigger / 255.0f);
    analog(ImGuiKey_GamepadLStickLeft, Stick(g.sThumbLX, true));
    analog(ImGuiKey_GamepadLStickRight, Stick(g.sThumbLX, false));
    analog(ImGuiKey_GamepadLStickUp, Stick(g.sThumbLY, false));
    analog(ImGuiKey_GamepadLStickDown, Stick(g.sThumbLY, true));
    analog(ImGuiKey_GamepadRStickLeft, Stick(g.sThumbRX, true));
    analog(ImGuiKey_GamepadRStickRight, Stick(g.sThumbRX, false));
    analog(ImGuiKey_GamepadRStickUp, Stick(g.sThumbRY, false));
    analog(ImGuiKey_GamepadRStickDown, Stick(g.sThumbRY, true));
}

}  // namespace

bool ImGui_ImplWin32_Init(void*) {
    ImGuiIO& io = ImGui::GetIO();
    io.BackendPlatformName = "imgui_impl_ps5";
    io.DisplaySize = ImVec2(1920, 1080);
    g_last = Clock::now();
    return true;
}

void ImGui_ImplWin32_Shutdown() {}

void ImGui_ImplWin32_NewFrame() {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1920, 1080);
    auto now = Clock::now();
    io.DeltaTime = std::max(std::chrono::duration<float>(now - g_last).count(), 1e-4f);
    g_last = now;
    Pad(io);
}
