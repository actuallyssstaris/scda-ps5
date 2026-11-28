// D3D12CreateDevice over vkd3d. There's no Vulkan loader on the console: RADV is linked in and its ICD
// entry point goes straight to vkd3d. The instance asks for VK_KHR_display and the device for
// VK_KHR_swapchain, which dxgi_ps5.cpp presents with. After PS5_MarioGalaxy's gx/d3d12_ps5.cpp (GPL-3.0).
#include "d3d12_ps5.h"

#include <mutex>

#include "core/log.h"

extern "C" VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr(VkInstance instance, const char* name);

namespace {

std::mutex g_lock;
vkd3d_instance* g_instance = nullptr;

HRESULT SignalEvent(HANDLE event) { return SetEvent(event) ? S_OK : E_FAIL; }

}  // namespace

namespace ps5gx {

PFN_vkGetInstanceProcAddr Loader() { return vk_icdGetInstanceProcAddr; }

vkd3d_instance* Instance() {
    std::lock_guard lock(g_lock);
    if (g_instance) return g_instance;
    static const char* const extensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_DISPLAY_EXTENSION_NAME};
    vkd3d_instance_create_info info{};
    info.type = VKD3D_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pfn_signal_event = SignalEvent;
    info.wchar_size = sizeof(WCHAR);
    info.pfn_vkGetInstanceProcAddr = vk_icdGetInstanceProcAddr;
    info.instance_extensions = extensions;
    info.instance_extension_count = 2;
    if (HRESULT hr = vkd3d_create_instance(&info, &g_instance); FAILED(hr)) {
        LOGE("d3d12: vkd3d_create_instance failed (%08X)", unsigned(hr));
        g_instance = nullptr;
    }
    return g_instance;
}

}  // namespace ps5gx

extern "C" HRESULT WINAPI D3D12CreateDevice(IUnknown* adapter, D3D_FEATURE_LEVEL level, REFIID iid, void** device) {
    vkd3d_instance* instance = ps5gx::Instance();
    if (!instance) return E_FAIL;
    static const char* const extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    vkd3d_device_create_info info{};
    info.type = VKD3D_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.minimum_feature_level = level;
    info.instance = instance;
    info.device_extensions = extensions;
    info.device_extension_count = 1;
    info.parent = adapter;
    info.adapter_luid = LUID{0x5053, 0};
    if (!device) {
        // only asking whether a device can be made
        ID3D12Device* probe = nullptr;
        HRESULT hr = vkd3d_create_device(&info, __uuidof(ID3D12Device), reinterpret_cast<void**>(&probe));
        if (probe) probe->Release();
        return SUCCEEDED(hr) ? S_FALSE : hr;
    }
    HRESULT hr = vkd3d_create_device(&info, iid, device);
    if (FAILED(hr)) LOGE("d3d12: vkd3d_create_device failed (%08X)", unsigned(hr));
    return hr;
}
