#include "pad_ps5.h"

#include <algorithm>
#include <chrono>
#include <cstring>

#include "core/log.h"

// the SDK has stubs for these and no headers; layouts as the PS4 SDKs have them
extern "C" {
struct SceUserServiceInitializeParams {
    int32_t priority;
};
struct SceUserServiceLoginUserIdList {
    int32_t user[4];
};
int sceUserServiceInitialize(const SceUserServiceInitializeParams* params);
int sceUserServiceGetInitialUser(int32_t* user);
int sceUserServiceGetLoginUserIdList(SceUserServiceLoginUserIdList* list);

struct ScePadTouch {
    uint16_t x, y;
    uint8_t id;
    uint8_t reserve[3];
};
struct ScePadData {
    uint32_t buttons;
    uint8_t lx, ly, rx, ry;
    uint8_t l2, r2;
    uint8_t pad0[2];
    float quat[4];
    float accel[3];
    float gyro[3];
    uint8_t touch_count;
    uint8_t pad1[3];
    uint32_t pad2;
    ScePadTouch touch[2];
    uint8_t connected;
    uint8_t pad3[3];
    uint64_t timestamp;
    uint8_t rest[64];  // the PS5 library writes past the PS4 layout
};
struct ScePadVibrationParam {
    uint8_t large, small;
};
int scePadInit();
int scePadOpen(int32_t user, int32_t type, int32_t index, const void* param);
int scePadClose(int32_t handle);
int scePadReadState(int32_t handle, ScePadData* data);
int scePadSetVibration(int32_t handle, const ScePadVibrationParam* param);
int scePadSetMotionSensorState(int32_t handle, bool enable);
int scePadSetAngularVelocityDeadbandState(int32_t handle, bool enable);
}

namespace ps5pad {

namespace {

constexpr uint32_t kL3 = 0x2, kR3 = 0x4, kOptions = 0x8, kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80,
                   kL1 = 0x400, kR1 = 0x800, kTriangle = 0x1000, kCircle = 0x2000, kCross = 0x4000,
                   kSquare = 0x8000, kTouchpad = 0x100000;
constexpr int32_t kNoUser = -1;

struct Slot {
    int32_t user = kNoUser;
    int32_t handle = -1;
};
Slot g_slots[4];
bool g_started = false;

// gyro aiming wants the sensors on and scePad's own dead band off: gyro.cpp takes the drift out itself, and a
// slow aim would vanish in the band
int32_t Open(int32_t user) {
    int32_t h = scePadOpen(user, 0, 0, nullptr);
    if (h >= 0) {
        scePadSetMotionSensorState(h, true);
        scePadSetAngularVelocityDeadbandState(h, false);
    }
    return h;
}

// a user who logs in later gets the next free slot; checked once a second, not on every read
void Refresh() {
    using clock = std::chrono::steady_clock;
    static clock::time_point next{};
    if (clock::now() < next) return;
    next = clock::now() + std::chrono::seconds(1);
    SceUserServiceLoginUserIdList list;
    std::fill(std::begin(list.user), std::end(list.user), kNoUser);
    if (sceUserServiceGetLoginUserIdList(&list) != 0) return;
    for (int32_t user : list.user) {
        if (user == kNoUser) continue;
        if (std::any_of(std::begin(g_slots), std::end(g_slots), [&](const Slot& s) { return s.user == user; }))
            continue;
        auto free = std::find_if(std::begin(g_slots), std::end(g_slots), [](const Slot& s) { return s.user == kNoUser; });
        if (free == std::end(g_slots)) return;
        int32_t h = Open(user);
        if (h < 0) continue;
        *free = {user, h};
        LOGI("input: controller %d for user %d", int(free - g_slots) + 1, user);
    }
}

// 0 to 255 around 128 onto XInput's range; y comes down from the pad and goes up in XInput
SHORT Axis(uint8_t v) { return SHORT(std::clamp((int(v) - 128) * 258, -32768, 32767)); }
SHORT AxisUp(uint8_t v) { return SHORT(std::clamp((127 - int(v)) * 258, -32768, 32767)); }

}  // namespace

void Start() {
    if (g_started) return;
    g_started = true;
    SceUserServiceInitializeParams params{256};
    sceUserServiceInitialize(&params);
    scePadInit();
    int32_t first = kNoUser;
    if (sceUserServiceGetInitialUser(&first) == 0 && first != kNoUser) {
        int32_t h = Open(first);
        if (h >= 0) g_slots[0] = {first, h};
        LOGI("input: controller 1 for user %d%s", first, h >= 0 ? "" : ", could not open it");
    }
}

bool Read(int slot, XINPUT_GAMEPAD& g, bool& touch, float& touch_x) {
    if (!g_started || slot < 0 || slot >= 4) return false;
    Refresh();
    if (g_slots[slot].handle < 0) return false;
    ScePadData d;
    std::memset(&d, 0, sizeof(d));
    if (scePadReadState(g_slots[slot].handle, &d) != 0 || !d.connected) return false;
    constexpr std::pair<uint32_t, WORD> kButtons[] = {
        {kUp, XINPUT_GAMEPAD_DPAD_UP},       {kDown, XINPUT_GAMEPAD_DPAD_DOWN},
        {kLeft, XINPUT_GAMEPAD_DPAD_LEFT},   {kRight, XINPUT_GAMEPAD_DPAD_RIGHT},
        {kOptions, XINPUT_GAMEPAD_START},    {kL3, XINPUT_GAMEPAD_LEFT_THUMB},
        {kR3, XINPUT_GAMEPAD_RIGHT_THUMB},   {kL1, XINPUT_GAMEPAD_LEFT_SHOULDER},
        {kR1, XINPUT_GAMEPAD_RIGHT_SHOULDER}, {kCross, XINPUT_GAMEPAD_A},
        {kCircle, XINPUT_GAMEPAD_B},         {kSquare, XINPUT_GAMEPAD_X},
        {kTriangle, XINPUT_GAMEPAD_Y},
    };
    // Share/Create belongs to the system, so the touchpad is the pad's only way to Back; upstream already
    // reads the touchpad as its own button, split in halves
    for (auto [button, mask] : kButtons)
        if (d.buttons & button) g.wButtons |= mask;
    g.bLeftTrigger = d.l2;
    g.bRightTrigger = d.r2;
    g.sThumbLX = Axis(d.lx);
    g.sThumbLY = AxisUp(d.ly);
    g.sThumbRX = Axis(d.rx);
    g.sThumbRY = AxisUp(d.ry);
    touch = (d.buttons & kTouchpad) != 0;
    touch_x = d.touch_count ? d.touch[0].x / 1919.0f : 0.0f;
    return true;
}

void SetMotors(int slot, uint16_t left, uint16_t right) {
    if (!g_started || slot < 0 || slot >= 4 || g_slots[slot].handle < 0) return;
    ScePadVibrationParam v{uint8_t(left >> 8), uint8_t(right >> 8)};
    scePadSetVibration(g_slots[slot].handle, &v);
}

bool ReadMotion(int slot, Motion& m) {
    if (!g_started || slot < 0 || slot >= 4) return false;
    int32_t h = g_slots[slot].handle;
    if (h < 0) return false;
    ScePadData d;
    std::memset(&d, 0, sizeof(d));
    if (scePadReadState(h, &d) != 0 || !d.connected) return false;
    std::memcpy(m.gyro, d.gyro, sizeof(m.gyro));
    std::memcpy(m.accel, d.accel, sizeof(m.accel));
    m.us = d.timestamp;
    m.touchpad = (d.buttons & kTouchpad) != 0;
    return true;
}

}  // namespace ps5pad
