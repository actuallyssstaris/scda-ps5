#pragma once
#include <xinput.h>

// DualSense pads through scePad, as XInput reports. Slot 0 is the user who started the title, the
// others whoever is logged in after them.
namespace ps5pad {

void Start();
// false for a slot with no pad; touch is the touchpad held down, touch_x where the first finger is, 0 to 1
bool Read(int slot, XINPUT_GAMEPAD& g, bool& touch, float& touch_x);
void SetMotors(int slot, uint16_t left, uint16_t right);

// the sensors as scePad reports them: radians a second, g, the pad's microsecond clock
struct Motion {
    float gyro[3];
    float accel[3];
    uint64_t us;
    bool touchpad;
};
// false for a slot with no pad; any thread
bool ReadMotion(int slot, Motion& m);

}  // namespace ps5pad
