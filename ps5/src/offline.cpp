// What the console build leaves out for now: system link and co-op networking, the headset and the
// voice link, gyro aiming. Each answers as "nothing there", the way upstream does with no device.
#include <cstdint>
#include <string>
#include <vector>

#include "audio/audio.h"
#include "core/gyro.h"

namespace xnet {
void SetCoopHost(bool (*)(uint32_t&, uint32_t&)) {}
bool CoopHostValues(uint32_t&, uint32_t&) { return false; }
}  // namespace xnet

namespace audio {
std::vector<std::string> Microphones() { return {}; }
VoiceStream* OpenMicrophone(const std::string&, uint32_t, uint32_t) { return nullptr; }
VoiceStream* OpenSpeaker(uint32_t, uint32_t) { return nullptr; }
uint32_t Available(VoiceStream*) { return 0; }
uint32_t Read(VoiceStream*, void*, uint32_t) { return 0; }
uint32_t Queued(VoiceStream*) { return 0; }
void Write(VoiceStream*, const void*, uint32_t) {}
void Close(VoiceStream*) {}
void StartVoiceLink(const std::string&) {}
void StopVoiceLink() {}
void VoiceSent(uint32_t) {}
bool TakeVoiceLinkPacket(uint32_t, const uint8_t*, int) { return false; }
bool VoiceLinkHeard() { return false; }
void SetMicOpen(bool) {}
}  // namespace audio

namespace gyro {
Turn Take(const Settings&) { return {}; }
void StartCalibration() {}
bool Calibrating() { return false; }
}  // namespace gyro
