// The title's entry point and the parts of app/ that are about a Windows desktop: one display, one
// "window", the data folder in /data/echelon.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <thread>

#include <backends/imgui_impl_win32.h>
#include <imgui.h>

#include "app/app.h"
#include "core/log.h"
#include "image_symbols.h"
#include "kernel/kernel.h"

namespace dispatch {
bool Load(const std::filesystem::path& dll);  // cpu/dispatch.cpp
}

namespace app {

namespace {
constexpr const char* kDataDir = "/data/echelon";
}

// the recompiled code is linked into the eboot, there is nothing to build or load
bool PrepareGameCode(const GameFiles&) { return dispatch::Load({}); }

void LogSystem() {
    std::time_t now = std::time(nullptr);
    char date[32] = {};
    std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    LOGR("ProjectEchelon, SCDA-XBERecomp V%d (%s), %s", kVersion, IMAGE_XBE, date);
    LOGR("Path: %s", ExeDir().c_str());
    LOGR("CPU threads: %u", std::thread::hardware_concurrency());
    LogSettings();
}

std::filesystem::path ExeDir() { return kDataDir; }
int Instance() { return 0; }
void* Window() { return nullptr; }

std::recursive_mutex& UiLock() {
    static std::recursive_mutex m;
    return m;
}

// video out is fixed at the mode the console runs, nothing to re-apply
void ApplyDisplay() { g_display_applied++; }
void OpenGameWindow(bool) {}

Mode Desktop() { return {1920, 1080}; }
std::vector<Display> Displays() { return {{"PS5", 1, Desktop(), true}}; }
void* MonitorHandle(const std::string&) { return nullptr; }

void Pace() {
    using clock = std::chrono::steady_clock;
    static clock::time_point next = clock::now();
    uint32_t cap = Get().fps_cap;
    if (cap == kFpsCapRefresh) cap = 60;
    auto now = clock::now();
    if (!cap) {
        next = now;
        return;
    }
    auto period = std::chrono::nanoseconds(1000000000ull / cap);
    next += period;
    if (next < now - period) next = now;
    std::this_thread::sleep_until(next);
}

// no splash window or second process to hand over to, and the system suspends the title when it leaves the screen
void SplashFirstFrame() {}
bool HandingOver() { return false; }
void FinishHandover() {}
void WaitWhileUnfocused() {}

}  // namespace app

namespace ps5app {
// the exit menu's Quit: back to the home screen
void Quit() {
    LOGR("Quit");
    logx::Flush();
    std::exit(0);
}
}  // namespace ps5app

int main(int argc, char** argv) {
    // kernel::Relaunch starts the title again for a mission; that run keeps writing the same log
    bool relaunched = false;
    for (int i = 1; i < argc; i++) relaunched |= std::strcmp(argv[i], "--relaunched") == 0;
    std::error_code ec;
    std::filesystem::create_directories(app::ExeDir() / "logs", ec);
    // vkd3d reports its errors and FIXMEs on stderr, which goes nowhere on the console. Line buffered so a
    // crash keeps what came before it; a relaunch for a mission appends
    if (std::freopen((app::ExeDir() / "logs" / "stderr.log").c_str(), relaunched ? "a" : "w", stderr))
        std::setvbuf(stderr, nullptr, _IOLBF, 0);
    logx::Init((app::ExeDir() / "logs").string(), "echelon", relaunched);
    if (relaunched) LOGR("Relaunched");
    app::Load();
    app::LogSystem();

    app::GameFiles game;
    if (!app::FindGame(game)) {
        logx::Flush();
        return 1;
    }
    if (!app::PrepareGameCode(game)) return 1;
    // as upstream's main sets imgui up, before the game's first Direct3D call creates the renderer
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    ImGui_ImplWin32_Init(nullptr);
    if (!kernel::Boot(std::move(game.xbe), IMAGE_XBE, game.dir.string(), (app::ExeDir() / "hdd").string())) {
        LOGE("the game failed to start");
        logx::Flush();
        return 1;
    }
    // the game runs on its own threads from here; the renderer owns the screen
    for (;;) std::this_thread::sleep_for(std::chrono::seconds(1));
}
