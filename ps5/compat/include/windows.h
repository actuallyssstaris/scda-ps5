#pragma once
// Enough of Win32 for upstream files that are mostly portable. The console has no keyboard, mouse or
// windows here: key state reads as up, cursor calls do nothing. Values are Windows' own, upstream
// stores some of them in its settings file.
#include <cctype>
#include <cstdint>
#include <cstring>
#include <strings.h>
#include <unistd.h>

using BYTE = uint8_t;
using WORD = uint16_t;
using SHORT = int16_t;
using UINT = unsigned int;
using DWORD = uint32_t;
using LONG = int32_t;
using BOOL = int;
using WPARAM = uintptr_t;
using LPARAM = intptr_t;
using LRESULT = intptr_t;
using HWND = void*;
using HKL = void*;
using HANDLE = void*;
using HRAWINPUT = void*;

struct POINT { LONG x, y; };
struct RECT { LONG left, top, right, bottom; };
struct DEVMODEW {
    WORD dmSize;
    DWORD dmBitsPerPel, dmPelsWidth, dmPelsHeight, dmDisplayFrequency;
};
// the console has one output mode; the settings menu lists the modes it can choose from here
inline BOOL EnumDisplaySettingsW(const wchar_t*, DWORD, DEVMODEW*) { return 0; }

inline SHORT GetAsyncKeyState(int) { return 0; }
inline HWND GetForegroundWindow() { return nullptr; }
inline BOOL GetCursorPos(POINT* p) { *p = {}; return 0; }
inline BOOL ClipCursor(const RECT*) { return 1; }
inline BOOL GetClipCursor(RECT* r) { *r = {}; return 0; }
inline BOOL GetClientRect(HWND, RECT* r) { *r = {}; return 0; }
inline int MapWindowPoints(HWND, HWND, POINT*, UINT) { return 0; }
inline BOOL ScreenToClient(HWND, POINT*) { return 0; }
// WM_CLOSE ends the title, the rest goes nowhere (compat/src/win32.cpp)
BOOL PostMessageW(HWND, UINT msg, WPARAM, LPARAM);
// no dialogs on the console: the text goes to the log
int MessageBoxW(HWND, const wchar_t* text, const wchar_t* caption, UINT type);
inline BOOL EqualRect(const RECT* a, const RECT* b) { return std::memcmp(a, b, sizeof(RECT)) == 0; }
inline DWORD GetWindowThreadProcessId(HWND, DWORD*) { return 0; }
inline HKL GetKeyboardLayout(DWORD) { return nullptr; }
inline UINT MapVirtualKeyExW(UINT, UINT, HKL) { return 0; }
inline void Sleep(DWORD ms) { usleep(useconds_t(ms) * 1000); }
inline int _stricmp(const char* a, const char* b) { return strcasecmp(a, b); }

#define MAPVK_VK_TO_VSC 0
#define MAPVK_VK_TO_CHAR 2
#define MAPVK_VSC_TO_VK_EX 3
#define MAKELPARAM(lo, hi) LPARAM(uint32_t(uint16_t(lo)) | uint32_t(uint16_t(hi)) << 16)
#define WHEEL_DELTA 120
#define HTCLIENT 1
#define WM_MOUSEMOVE 0x0200
#define WM_CLOSE 0x0010
#define MB_ICONERROR 0x10
#define MB_TOPMOST 0x40000
#define ENUM_CURRENT_SETTINGS DWORD(-1)
#define ENUM_REGISTRY_SETTINGS DWORD(-2)
#define WM_SETCURSOR 0x0020

// raw input never arrives on the console; the types are here for the code that would read it
#define RIM_TYPEMOUSE 0
#define RID_INPUT 0x10000003
#define RI_MOUSE_WHEEL 0x0400
#define MOUSE_MOVE_ABSOLUTE 1
struct RAWINPUTHEADER { DWORD dwType, dwSize; HANDLE hDevice; WPARAM wParam; };
struct RAWMOUSE {
    WORD usFlags;
    union { DWORD ulButtons; struct { WORD usButtonFlags, usButtonData; }; };
    DWORD ulRawButtons;
    LONG lLastX, lLastY;
    DWORD ulExtraInformation;
};
struct RAWINPUT { RAWINPUTHEADER header; union { RAWMOUSE mouse; } data; };
struct RAWINPUTDEVICE { WORD usUsagePage, usUsage; DWORD dwFlags; HWND hwndTarget; };
inline UINT GetRawInputData(HRAWINPUT, UINT, void*, UINT*, UINT) { return UINT(-1); }
inline BOOL RegisterRawInputDevices(const RAWINPUTDEVICE*, UINT, UINT) { return 0; }

#define VK_LBUTTON 0x01
#define VK_RBUTTON 0x02
#define VK_MBUTTON 0x04
#define VK_XBUTTON1 0x05
#define VK_XBUTTON2 0x06
#define VK_BACK 0x08
#define VK_TAB 0x09
#define VK_RETURN 0x0D
#define VK_SHIFT 0x10
#define VK_CONTROL 0x11
#define VK_MENU 0x12
#define VK_PAUSE 0x13
#define VK_CAPITAL 0x14
#define VK_ESCAPE 0x1B
#define VK_SPACE 0x20
#define VK_PRIOR 0x21
#define VK_NEXT 0x22
#define VK_END 0x23
#define VK_HOME 0x24
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28
#define VK_SNAPSHOT 0x2C
#define VK_INSERT 0x2D
#define VK_DELETE 0x2E
#define VK_LWIN 0x5B
#define VK_RWIN 0x5C
#define VK_APPS 0x5D
#define VK_NUMPAD0 0x60
#define VK_NUMPAD1 0x61
#define VK_NUMPAD2 0x62
#define VK_NUMPAD3 0x63
#define VK_NUMPAD4 0x64
#define VK_NUMPAD5 0x65
#define VK_NUMPAD6 0x66
#define VK_NUMPAD7 0x67
#define VK_NUMPAD8 0x68
#define VK_NUMPAD9 0x69
#define VK_MULTIPLY 0x6A
#define VK_ADD 0x6B
#define VK_SUBTRACT 0x6D
#define VK_DECIMAL 0x6E
#define VK_DIVIDE 0x6F
#define VK_F1 0x70
#define VK_F2 0x71
#define VK_F3 0x72
#define VK_F4 0x73
#define VK_F5 0x74
#define VK_F6 0x75
#define VK_F7 0x76
#define VK_F8 0x77
#define VK_F9 0x78
#define VK_F10 0x79
#define VK_F11 0x7A
#define VK_F12 0x7B
#define VK_NUMLOCK 0x90
#define VK_SCROLL 0x91
#define VK_LSHIFT 0xA0
#define VK_RSHIFT 0xA1
#define VK_LCONTROL 0xA2
#define VK_RCONTROL 0xA3
#define VK_LMENU 0xA4
#define VK_RMENU 0xA5
#define VK_BROWSER_BACK 0xA6
#define VK_LAUNCH_APP2 0xB7
#define VK_OEM_1 0xBA
#define VK_OEM_PLUS 0xBB
#define VK_OEM_COMMA 0xBC
#define VK_OEM_MINUS 0xBD
#define VK_OEM_PERIOD 0xBE
#define VK_OEM_2 0xBF
#define VK_OEM_3 0xC0
#define VK_OEM_4 0xDB
#define VK_OEM_5 0xDC
#define VK_OEM_6 0xDD
#define VK_OEM_7 0xDE
