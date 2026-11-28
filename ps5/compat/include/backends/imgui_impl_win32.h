#pragma once
// Upstream's menus run on imgui's win32 backend, which reads the mouse, the keyboard and XInput. On the
// console the DualSense is all there is: src/imgui_ps5.cpp implements these two over scePad.
#include "imgui.h"

IMGUI_IMPL_API bool ImGui_ImplWin32_Init(void* hwnd);
IMGUI_IMPL_API void ImGui_ImplWin32_Shutdown();
IMGUI_IMPL_API void ImGui_ImplWin32_NewFrame();
