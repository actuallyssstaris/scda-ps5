#include <windows.h>
#include <d3d12.h>

#include <string>

#include "core/log.h"

namespace ps5app {
void Quit();  // src/main.cpp
}

BOOL PostMessageW(HWND, UINT msg, WPARAM, LPARAM) {
    if (msg == WM_CLOSE) ps5app::Quit();
    return 1;
}

HMODULE GetModuleHandleA(const char* name) {
    return name && strcasecmp(name, "d3d12.dll") == 0 ? reinterpret_cast<HMODULE>(&D3D12SerializeRootSignature)
                                                      : nullptr;
}

void* GetProcAddress(HMODULE module, const char* name) {
    if (module && std::strcmp(name, "D3D12SerializeRootSignature") == 0)
        return reinterpret_cast<void*>(&D3D12SerializeRootSignature);
    return nullptr;
}

int MessageBoxW(HWND, const wchar_t* text, const wchar_t* caption, UINT) {
    std::string t, c;
    for (const wchar_t* p = text; p && *p; p++) t += char(*p < 0x80 ? *p : '?');
    for (const wchar_t* p = caption; p && *p; p++) c += char(*p < 0x80 ? *p : '?');
    LOGE("%s: %s", c.c_str(), t.c_str());
    logx::Flush();
    return 1;
}
