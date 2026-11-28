#include <windows.h>

#include <string>

#include "core/log.h"

namespace ps5app {
void Quit();  // src/main.cpp
}

BOOL PostMessageW(HWND, UINT msg, WPARAM, LPARAM) {
    if (msg == WM_CLOSE) ps5app::Quit();
    return 1;
}

int MessageBoxW(HWND, const wchar_t* text, const wchar_t* caption, UINT) {
    std::string t, c;
    for (const wchar_t* p = text; p && *p; p++) t += char(*p < 0x80 ? *p : '?');
    for (const wchar_t* p = caption; p && *p; p++) c += char(*p < 0x80 ? *p : '?');
    LOGE("%s: %s", c.c_str(), t.c_str());
    logx::Flush();
    return 1;
}
