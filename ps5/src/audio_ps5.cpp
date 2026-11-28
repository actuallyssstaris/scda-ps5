// audio/output.h on sceAudioOut. The mixer renders 5.1, the port plays stereo: the mix is folded down here,
// the way XAudio2 folds it on a stereo device upstream.
#include "audio/output.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include "core/log.h"

extern "C" {
int sceAudioOutInit();
int sceAudioOutOpen(int32_t user, int32_t type, int32_t index, uint32_t len, uint32_t freq, uint32_t param);
int sceAudioOutOutput(int32_t handle, const void* ptr);
int sceAudioOutSetVolume(int32_t handle, int32_t flag, int32_t* vol);
}

namespace audio {

namespace {

constexpr int32_t kSystemUser = 0xFF;
constexpr int32_t kPortMain = 0;
constexpr uint32_t kS16Stereo = 1;
constexpr uint32_t kGrain = 256;  // frames a call, 5.3 ms at 48 kHz

std::atomic<uint32_t> g_mode{kOutputAuto};
std::atomic<bool> g_paused{false};

int16_t Sample(float v) { return int16_t(std::clamp(v, -1.0f, 1.0f) * 32767.0f); }

void Pump(int32_t port, const std::function<void(float*, uint32_t)>& render) {
    std::vector<float> mix(kGrain * kChannels);
    // two buffers: the port reads one while the next is rendered
    std::vector<int16_t> out[2] = {std::vector<int16_t>(kGrain * 2), std::vector<int16_t>(kGrain * 2)};
    for (int which = 0;; which ^= 1) {
        auto& o = out[which];
        if (g_paused) {
            std::fill(o.begin(), o.end(), int16_t(0));
        } else {
            render(mix.data(), kGrain);
            bool mono = g_mode == kOutputMono;
            for (uint32_t i = 0; i < kGrain; i++) {
                const float* f = &mix[i * kChannels];
                // ITU fold: centre and backs at -3 dB, the sub left out as most stereo speakers can't use it
                float l = f[FrontLeft] + 0.7071f * (f[Centre] + f[BackLeft]);
                float r = f[FrontRight] + 0.7071f * (f[Centre] + f[BackRight]);
                if (mono) l = r = 0.5f * (l + r);
                o[i * 2] = Sample(l);
                o[i * 2 + 1] = Sample(r);
            }
        }
        sceAudioOutOutput(port, o.data());  // blocks until the previous buffer has gone out
    }
}

}  // namespace

bool IsSurround() { return false; }
bool IsMono() { return g_mode == kOutputMono; }
void SetOutputMode(uint32_t mode) { g_mode = mode; }
void SetPaused(bool paused) { g_paused = paused; }

void StartOutput(std::function<void(float*, uint32_t)> render) {
    sceAudioOutInit();
    int32_t port = sceAudioOutOpen(kSystemUser, kPortMain, 0, kGrain, kRate, kS16Stereo);
    if (port < 0) {
        LOGE("audio: sceAudioOutOpen failed (%08X), no sound", uint32_t(port));
        return;
    }
    int32_t vol[2] = {32768, 32768};
    sceAudioOutSetVolume(port, 0x3, vol);
    LOGI("audio: stereo output, 5.1 folded down");
    std::thread([port, render = std::move(render)] { Pump(port, render); }).detach();
}

}  // namespace audio
