// Stands in for gpu/d3d12.cpp until vkd3d is linked: the game runs and logs, nothing reaches the screen.
#include <chrono>
#include <thread>

#include "core/log.h"
#include "gpu/backend.h"

namespace gpu {

namespace {

class None final : public Backend {
public:
    bool Init(uint32_t width, uint32_t height) override {
        LOGW("no renderer yet: %ux%u frames are dropped", width, height);
        return true;
    }
    void Clear(const State&, uint32_t, const uint8_t*, uint32_t, uint32_t, float, uint32_t) override {}
    void Draw(const State&, uint32_t, uint32_t, uint32_t, const uint8_t*) override {}
    void Copy(const Surface&, const Surface&, uint32_t, uint32_t, uint32_t) override {}
    // without a swap chain to wait on, the game would spin through frames as fast as it can
    void Present(const Surface&, bool) override {
        next_ += std::chrono::microseconds(16667);
        auto now = std::chrono::steady_clock::now();
        if (next_ < now) next_ = now;
        std::this_thread::sleep_until(next_);
        if (++frames_ % 600 == 0) LOGI("frame %llu", static_cast<unsigned long long>(frames_));
    }
    void Sync(uint32_t, uint32_t) override {}
    void SyncLate(uint32_t) override {}
    void Flush() override {}
    void SetGamma(const uint8_t*) override {}

private:
    std::chrono::steady_clock::time_point next_ = std::chrono::steady_clock::now();
    uint64_t frames_ = 0;
};

}  // namespace

std::unique_ptr<Backend> CreateBackend() { return std::make_unique<None>(); }
std::unique_ptr<Backend> CreateThreadedBackend(std::unique_ptr<Backend> inner) { return inner; }
void SavePipelineCache() {}

}  // namespace gpu
