// DXGI for upstream's renderer: the console's GPU as the one adapter and a flip swap chain that shows
// on the TV through VK_KHR_display.
//
// The swap chain's buffers are Vulkan images handed to vkd3d as Direct3D 12 resources, so the renderer
// draws into them as on Windows. Their PRESENT state is the copy-source layout; Present() blits the
// current one onto the display's next image on vkd3d's queue, scaled to the TV's mode, after the frame's
// Direct3D 12 work. The display's FIFO paces it. The design is PS5_MarioGalaxy's gx/dxgi_ps5.cpp
// (GPL-3.0, griches), cut down to what this renderer calls.
#include "d3d12_ps5.h"

#include <dxgi1_6.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <cwchar>
#include <vector>

#include "core/log.h"

namespace {

template <typename I>
class Object : public I {
public:
    virtual ~Object() = default;
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG left = --refs_;
        if (!left) delete this;
        return left;
    }

protected:
    template <typename... Chain>
    HRESULT Query(REFIID iid, void** out) {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!(IsEqualGUID(iid, __uuidof(IUnknown)) || (IsEqualGUID(iid, __uuidof(Chain)) || ...)))
            return E_NOINTERFACE;
        *out = static_cast<I*>(this);
        AddRef();
        return S_OK;
    }

private:
    std::atomic<ULONG> refs_{1};
};

#define INSTANCE_FUNCTIONS(X)                       \
    X(vkGetPhysicalDeviceDisplayPropertiesKHR)      \
    X(vkGetPhysicalDeviceDisplayPlanePropertiesKHR) \
    X(vkGetDisplayModePropertiesKHR)                \
    X(vkGetDisplayPlaneSupportedDisplaysKHR)        \
    X(vkGetDisplayPlaneCapabilitiesKHR)             \
    X(vkCreateDisplayPlaneSurfaceKHR)               \
    X(vkDestroySurfaceKHR)                          \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR)    \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR)         \
    X(vkGetPhysicalDeviceMemoryProperties)          \
    X(vkGetDeviceProcAddr)
#define DEVICE_FUNCTIONS(X)         \
    X(vkCreateSwapchainKHR)         \
    X(vkDestroySwapchainKHR)        \
    X(vkGetSwapchainImagesKHR)      \
    X(vkAcquireNextImageKHR)        \
    X(vkQueuePresentKHR)            \
    X(vkCreateImage)                \
    X(vkDestroyImage)               \
    X(vkGetImageMemoryRequirements) \
    X(vkAllocateMemory)             \
    X(vkFreeMemory)                 \
    X(vkBindImageMemory)            \
    X(vkCreateCommandPool)          \
    X(vkDestroyCommandPool)         \
    X(vkAllocateCommandBuffers)     \
    X(vkBeginCommandBuffer)         \
    X(vkEndCommandBuffer)           \
    X(vkResetCommandBuffer)         \
    X(vkCmdPipelineBarrier)         \
    X(vkCmdBlitImage)               \
    X(vkQueueSubmit)                \
    X(vkCreateFence)                \
    X(vkDestroyFence)               \
    X(vkWaitForFences)              \
    X(vkResetFences)                \
    X(vkCreateSemaphore)            \
    X(vkDestroySemaphore)           \
    X(vkDeviceWaitIdle)

struct Vulkan {
#define MEMBER(name) PFN_##name name = nullptr;
    INSTANCE_FUNCTIONS(MEMBER)
    DEVICE_FUNCTIONS(MEMBER)
#undef MEMBER

    bool Load(VkInstance instance, VkDevice device) {
        PFN_vkGetInstanceProcAddr get = ps5gx::Loader();
        bool all = true;
#define LOAD(name)                                                       \
    name = reinterpret_cast<PFN_##name>(get(instance, #name));           \
    if (!name) {                                                         \
        LOGE("dxgi: no %s", #name);                                      \
        all = false;                                                     \
    }
        INSTANCE_FUNCTIONS(LOAD)
#undef LOAD
        if (!vkGetDeviceProcAddr) return false;
#define LOAD(name)                                                       \
    name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name)); \
    if (!name) {                                                         \
        LOGE("dxgi: no %s", #name);                                      \
        all = false;                                                     \
    }
        DEVICE_FUNCTIONS(LOAD)
#undef LOAD
        return all;
    }
};

class Adapter final : public Object<IDXGIAdapter1> {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        return Query<IDXGIObject, IDXGIAdapter, IDXGIAdapter1>(iid, out);
    }
    // the renderer only looks for outputs to read Windows' HDR state, which the console doesn't have
    HRESULT STDMETHODCALLTYPE EnumOutputs(UINT, IDXGIOutput** out) override {
        if (out) *out = nullptr;
        return DXGI_ERROR_NOT_FOUND;
    }
    HRESULT STDMETHODCALLTYPE GetDesc1(DXGI_ADAPTER_DESC1* d) override {
        if (!d) return E_INVALIDARG;
        *d = {};
        std::wcsncpy(d->Description, L"AMD Radeon (PS5, RADV through vkd3d)", 127);
        d->VendorId = 0x1002;
        d->DedicatedVideoMemory = SIZE_T(4) << 30;
        d->SharedSystemMemory = SIZE_T(4) << 30;
        d->AdapterLuid = LUID{0x5053, 0};
        return S_OK;
    }
};

class SwapChain final : public Object<IDXGISwapChain3> {
public:
    ~SwapChain() override { Destroy(); }

    HRESULT Init(ID3D12CommandQueue* queue, const DXGI_SWAP_CHAIN_DESC1& desc) {
        queue_ = queue;
        queue_->AddRef();
        if (FAILED(queue_->GetDevice(__uuidof(ID3D12Device), reinterpret_cast<void**>(&device_)))) return E_FAIL;
        vk_device_ = vkd3d_get_vk_device(device_);
        vk_physical_ = vkd3d_get_vk_physical_device(device_);
        vk_instance_ = vkd3d_instance_get_vk_instance(vkd3d_instance_from_device(device_));
        family_ = vkd3d_get_vk_queue_family_index(queue_);
        if (!vk_.Load(vk_instance_, vk_device_)) return E_FAIL;
        desc_ = desc;
        desc_.Width = desc_.Width ? desc_.Width : 1920;
        desc_.Height = desc_.Height ? desc_.Height : 1080;
        desc_.BufferCount = std::max(desc_.BufferCount, 2u);
        if (FAILED(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence),
                                        reinterpret_cast<void**>(&fence_))))
            return E_FAIL;
        event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!CreateSurface() || !CreateDisplaySwapchain() || !CreateFrames() || !CreateBuffers()) return E_FAIL;
        LOGI("dxgi: %ux%u buffers (%u) shown on a %ux%u display, format %d", desc_.Width, desc_.Height,
             desc_.BufferCount, extent_.width, extent_.height, int(display_format_));
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        return Query<IDXGIObject, IDXGIDeviceSubObject, IDXGISwapChain, IDXGISwapChain1, IDXGISwapChain2,
                     IDXGISwapChain3>(iid, out);
    }

    HRESULT STDMETHODCALLTYPE Present(UINT, UINT flags) override {
        if (flags & DXGI_PRESENT_TEST) return S_OK;
        if (!WaitSubmitted()) return DXGI_ERROR_DEVICE_REMOVED;
        Frame& f = frames_[frame_];
        vk_.vkWaitForFences(vk_device_, 1, &f.done, VK_TRUE, UINT64_MAX);
        uint32_t image = 0;
        VkResult r = vk_.vkAcquireNextImageKHR(vk_device_, display_swap_, UINT64_MAX, f.acquired, VK_NULL_HANDLE,
                                               &image);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {
            LOG_FIRST(8, "dxgi: vkAcquireNextImageKHR %d", int(r));
            return DXGI_ERROR_DEVICE_REMOVED;
        }
        vk_.vkResetFences(vk_device_, 1, &f.done);
        RecordBlit(f.commands, buffers_[current_].image, display_images_[image]);

        const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &f.acquired;
        submit.pWaitDstStageMask = &stage;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &f.commands;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &blitted_[image];
        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores = &blitted_[image];
        present.swapchainCount = 1;
        present.pSwapchains = &display_swap_;
        present.pImageIndices = &image;
        VkQueue q = vkd3d_acquire_vk_queue(queue_);
        r = vk_.vkQueueSubmit(q, 1, &submit, f.done);
        VkResult shown = r == VK_SUCCESS ? vk_.vkQueuePresentKHR(q, &present) : r;
        vkd3d_release_vk_queue(queue_);
        if (r != VK_SUCCESS || (shown != VK_SUCCESS && shown != VK_SUBOPTIMAL_KHR)) {
            LOG_FIRST(8, "dxgi: present failed, submit %d, present %d", int(r), int(shown));
            return DXGI_ERROR_DEVICE_REMOVED;
        }
        frame_ = (frame_ + 1) % frames_.size();
        current_ = (current_ + 1) % desc_.BufferCount;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetBuffer(UINT i, REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (i >= buffers_.size() || !buffers_[i].resource) return DXGI_ERROR_INVALID_CALL;
        return buffers_[i].resource->QueryInterface(iid, out);
    }

    HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT count, UINT w, UINT h, DXGI_FORMAT fmt, UINT flags) override {
        DXGI_SWAP_CHAIN_DESC1 want = desc_;
        if (count) want.BufferCount = std::max(count, 2u);
        want.Width = w ? w : desc_.Width;
        want.Height = h ? h : desc_.Height;
        if (fmt != DXGI_FORMAT_UNKNOWN) want.Format = fmt;
        want.Flags = flags;
        current_ = 0;
        if (want.BufferCount == desc_.BufferCount && want.Width == desc_.Width && want.Height == desc_.Height &&
            want.Format == desc_.Format) {
            desc_.Flags = flags;
            return S_OK;
        }
        if (!WaitSubmitted()) return DXGI_ERROR_DEVICE_REMOVED;
        vkd3d_acquire_vk_queue(queue_);
        vk_.vkDeviceWaitIdle(vk_device_);
        vkd3d_release_vk_queue(queue_);
        DestroyBuffers();
        desc_ = want;
        return CreateBuffers() ? S_OK : E_OUTOFMEMORY;
    }

    HRESULT STDMETHODCALLTYPE GetDesc1(DXGI_SWAP_CHAIN_DESC1* d) override {
        if (!d) return E_INVALIDARG;
        *d = desc_;
        return S_OK;
    }
    UINT STDMETHODCALLTYPE GetCurrentBackBufferIndex() override { return current_; }
    // SDR only for now: the display swap chain is 8-bit sRGB
    HRESULT STDMETHODCALLTYPE CheckColorSpaceSupport(DXGI_COLOR_SPACE_TYPE space, UINT* support) override {
        if (!support) return E_INVALIDARG;
        *support = space == DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709 ? DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT
                                                                    : 0;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetColorSpace1(DXGI_COLOR_SPACE_TYPE space) override {
        return space == DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709 ? S_OK : E_INVALIDARG;
    }

private:
    struct Buffer {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        ID3D12Resource* resource = nullptr;
    };
    struct Frame {
        VkCommandBuffer commands = VK_NULL_HANDLE;
        VkFence done = VK_NULL_HANDLE;
        VkSemaphore acquired = VK_NULL_HANDLE;
    };

    // vkd3d submits from its own thread: the blit has to queue after everything recorded so far
    bool WaitSubmitted() {
        UINT64 v = ++fence_value_;
        if (FAILED(vkd3d_queue_signal_on_cpu(queue_, fence_, v))) return false;
        if (fence_->GetCompletedValue() >= v) return true;
        if (FAILED(fence_->SetEventOnCompletion(v, event_))) return false;
        return WaitForSingleObject(event_, 10000) == WAIT_OBJECT_0;
    }

    bool CreateSurface() {
        uint32_t n = 0;
        vk_.vkGetPhysicalDeviceDisplayPropertiesKHR(vk_physical_, &n, nullptr);
        std::vector<VkDisplayPropertiesKHR> displays(n);
        vk_.vkGetPhysicalDeviceDisplayPropertiesKHR(vk_physical_, &n, displays.data());
        if (displays.empty()) {
            LOGE("dxgi: no display");
            return false;
        }
        VkDisplayKHR display = displays[0].display;
        vk_.vkGetDisplayModePropertiesKHR(vk_physical_, display, &n, nullptr);
        std::vector<VkDisplayModePropertiesKHR> modes(n);
        vk_.vkGetDisplayModePropertiesKHR(vk_physical_, display, &n, modes.data());
        if (modes.empty()) {
            LOGE("dxgi: the display has no mode");
            return false;
        }
        // the biggest mode, nearest 60 Hz: the game runs at 60 and gets scaled up
        auto score = [](const VkDisplayModePropertiesKHR& m) {
            const auto& p = m.parameters;
            return (long long)p.visibleRegion.width * p.visibleRegion.height * 1000 -
                   std::llabs((long long)p.refreshRate - 60000);
        };
        const VkDisplayModePropertiesKHR* best = &modes[0];
        for (const auto& m : modes) {
            LOGI("dxgi: display mode %ux%u %u mHz", m.parameters.visibleRegion.width,
                 m.parameters.visibleRegion.height, m.parameters.refreshRate);
            if (score(m) > score(*best)) best = &m;
        }
        vk_.vkGetPhysicalDeviceDisplayPlanePropertiesKHR(vk_physical_, &n, nullptr);
        std::vector<VkDisplayPlanePropertiesKHR> planes(n);
        vk_.vkGetPhysicalDeviceDisplayPlanePropertiesKHR(vk_physical_, &n, planes.data());
        uint32_t plane = 0;
        for (uint32_t i = 0; i < planes.size(); i++) {
            if (planes[i].currentDisplay != VK_NULL_HANDLE && planes[i].currentDisplay != display) continue;
            uint32_t m = 0;
            vk_.vkGetDisplayPlaneSupportedDisplaysKHR(vk_physical_, i, &m, nullptr);
            std::vector<VkDisplayKHR> ok(m);
            vk_.vkGetDisplayPlaneSupportedDisplaysKHR(vk_physical_, i, &m, ok.data());
            if (std::find(ok.begin(), ok.end(), display) != ok.end()) {
                plane = i;
                break;
            }
        }
        VkDisplayPlaneCapabilitiesKHR caps{};
        vk_.vkGetDisplayPlaneCapabilitiesKHR(vk_physical_, best->displayMode, plane, &caps);
        VkDisplayPlaneAlphaFlagBitsKHR alpha = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR;
        for (auto a : {VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR, VK_DISPLAY_PLANE_ALPHA_GLOBAL_BIT_KHR,
                       VK_DISPLAY_PLANE_ALPHA_PER_PIXEL_BIT_KHR, VK_DISPLAY_PLANE_ALPHA_PER_PIXEL_PREMULTIPLIED_BIT_KHR}) {
            if (caps.supportedAlpha & a) {
                alpha = a;
                break;
            }
        }
        VkDisplaySurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR};
        info.displayMode = best->displayMode;
        info.planeIndex = plane;
        info.planeStackIndex = planes.empty() ? 0 : planes[plane].currentStackIndex;
        info.transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
        info.globalAlpha = 1.0f;
        info.alphaMode = alpha;
        info.imageExtent = best->parameters.visibleRegion;
        if (VkResult r = vk_.vkCreateDisplayPlaneSurfaceKHR(vk_instance_, &info, nullptr, &surface_); r != VK_SUCCESS) {
            LOGE("dxgi: vkCreateDisplayPlaneSurfaceKHR %d", int(r));
            return false;
        }
        return true;
    }

    bool CreateDisplaySwapchain() {
        VkSurfaceCapabilitiesKHR caps{};
        vk_.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk_physical_, surface_, &caps);
        uint32_t n = 0;
        vk_.vkGetPhysicalDeviceSurfaceFormatsKHR(vk_physical_, surface_, &n, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(n);
        vk_.vkGetPhysicalDeviceSurfaceFormatsKHR(vk_physical_, surface_, &n, formats.data());
        if (formats.empty()) {
            LOGE("dxgi: the display has no format");
            return false;
        }
        VkSurfaceFormatKHR chosen = formats[0];
        for (const auto& f : formats) {
            if (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) {
                chosen = f;
                break;
            }
        }
        display_format_ = chosen.format;
        extent_ = caps.currentExtent;
        if (extent_.width == UINT32_MAX || !extent_.width) extent_ = {1920, 1080};
        uint32_t images = std::max(3u, caps.minImageCount);
        if (caps.maxImageCount) images = std::min(images, caps.maxImageCount);
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface = surface_;
        info.minImageCount = images;
        info.imageFormat = chosen.format;
        info.imageColorSpace = chosen.colorSpace;
        info.imageExtent = extent_;
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
        info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        info.clipped = VK_TRUE;
        if (VkResult r = vk_.vkCreateSwapchainKHR(vk_device_, &info, nullptr, &display_swap_); r != VK_SUCCESS) {
            LOGE("dxgi: vkCreateSwapchainKHR %d", int(r));
            return false;
        }
        vk_.vkGetSwapchainImagesKHR(vk_device_, display_swap_, &n, nullptr);
        display_images_.resize(n);
        vk_.vkGetSwapchainImagesKHR(vk_device_, display_swap_, &n, display_images_.data());
        blitted_.resize(n);
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (VkSemaphore& s : blitted_) vk_.vkCreateSemaphore(vk_device_, &si, nullptr, &s);
        return true;
    }

    bool CreateFrames() {
        VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool.queueFamilyIndex = family_;
        if (vk_.vkCreateCommandPool(vk_device_, &pool, nullptr, &pool_) != VK_SUCCESS) return false;
        for (Frame& f : frames_) {
            VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            ai.commandPool = pool_;
            ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            ai.commandBufferCount = 1;
            if (vk_.vkAllocateCommandBuffers(vk_device_, &ai, &f.commands) != VK_SUCCESS) return false;
            VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            vk_.vkCreateFence(vk_device_, &fi, nullptr, &f.done);
            VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            vk_.vkCreateSemaphore(vk_device_, &si, nullptr, &f.acquired);
        }
        return true;
    }

    bool CreateBuffers() {
        VkPhysicalDeviceMemoryProperties mem{};
        vk_.vkGetPhysicalDeviceMemoryProperties(vk_physical_, &mem);
        buffers_.assign(desc_.BufferCount, Buffer{});
        for (Buffer& b : buffers_) {
            VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ii.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
            ii.imageType = VK_IMAGE_TYPE_2D;
            ii.format = vkd3d_get_vk_format(desc_.Format);
            ii.extent = {desc_.Width, desc_.Height, 1};
            ii.mipLevels = 1;
            ii.arrayLayers = 1;
            ii.samples = VK_SAMPLE_COUNT_1_BIT;
            ii.tiling = VK_IMAGE_TILING_OPTIMAL;
            ii.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
            ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            if (vk_.vkCreateImage(vk_device_, &ii, nullptr, &b.image) != VK_SUCCESS) {
                LOGE("dxgi: no %ux%u buffer", desc_.Width, desc_.Height);
                return false;
            }
            VkMemoryRequirements req{};
            vk_.vkGetImageMemoryRequirements(vk_device_, b.image, &req);
            uint32_t type = UINT32_MAX;
            for (uint32_t i = 0; i < mem.memoryTypeCount && type == UINT32_MAX; i++) {
                if ((req.memoryTypeBits & (1u << i)) &&
                    (mem.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
                    type = i;
            }
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.allocationSize = req.size;
            ai.memoryTypeIndex = type;
            if (type == UINT32_MAX || vk_.vkAllocateMemory(vk_device_, &ai, nullptr, &b.memory) != VK_SUCCESS ||
                vk_.vkBindImageMemory(vk_device_, b.image, b.memory, 0) != VK_SUCCESS) {
                LOGE("dxgi: no memory for a %ux%u buffer", desc_.Width, desc_.Height);
                return false;
            }
            vkd3d_image_resource_create_info ri{};
            ri.type = VKD3D_STRUCTURE_TYPE_IMAGE_RESOURCE_CREATE_INFO;
            ri.vk_image = b.image;
            ri.desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            ri.desc.Width = desc_.Width;
            ri.desc.Height = desc_.Height;
            ri.desc.DepthOrArraySize = 1;
            ri.desc.MipLevels = 1;
            ri.desc.Format = desc_.Format;
            ri.desc.SampleDesc.Count = 1;
            ri.desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
            ri.desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            ri.flags = VKD3D_RESOURCE_INITIAL_STATE_TRANSITION | VKD3D_RESOURCE_PRESENT_STATE_TRANSITION;
            ri.present_state = D3D12_RESOURCE_STATE_COPY_SOURCE;
            if (HRESULT hr = vkd3d_create_image_resource(device_, &ri, &b.resource); FAILED(hr)) {
                LOGE("dxgi: vkd3d_create_image_resource %08X", unsigned(hr));
                return false;
            }
        }
        return true;
    }

    void RecordBlit(VkCommandBuffer cb, VkImage src, VkImage dst) {
        vk_.vkResetCommandBuffer(cb, 0);
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk_.vkBeginCommandBuffer(cb, &begin);
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkImageMemoryBarrier in[2]{};
        // the buffer is already in the copy-source layout, its PRESENT state: only the frame's writes to see
        in[0] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        in[0].srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        in[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        in[0].oldLayout = in[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        in[0].srcQueueFamilyIndex = in[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        in[0].image = src;
        in[0].subresourceRange = range;
        in[1] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        in[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        in[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        in[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        in[1].srcQueueFamilyIndex = in[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        in[1].image = dst;
        in[1].subresourceRange = range;
        vk_.vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr,
                                 0, nullptr, 2, in);
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[1] = {int32_t(desc_.Width), int32_t(desc_.Height), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[1] = {int32_t(extent_.width), int32_t(extent_.height), 1};
        vk_.vkCmdBlitImage(cb, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                           &blit, VK_FILTER_LINEAR);
        VkImageMemoryBarrier out{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        out.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        out.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        out.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        out.srcQueueFamilyIndex = out.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        out.image = dst;
        out.subresourceRange = range;
        vk_.vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0,
                                 nullptr, 0, nullptr, 1, &out);
        vk_.vkEndCommandBuffer(cb);
    }

    void DestroyBuffers() {
        for (Buffer& b : buffers_) {
            if (b.resource) b.resource->Release();
            if (b.image) vk_.vkDestroyImage(vk_device_, b.image, nullptr);
            if (b.memory) vk_.vkFreeMemory(vk_device_, b.memory, nullptr);
        }
        buffers_.clear();
    }

    void Destroy() {
        if (vk_device_ && vk_.vkDeviceWaitIdle && queue_) {
            WaitSubmitted();
            vkd3d_acquire_vk_queue(queue_);
            vk_.vkDeviceWaitIdle(vk_device_);
            vkd3d_release_vk_queue(queue_);
            DestroyBuffers();
            for (Frame& f : frames_) {
                if (f.done) vk_.vkDestroyFence(vk_device_, f.done, nullptr);
                if (f.acquired) vk_.vkDestroySemaphore(vk_device_, f.acquired, nullptr);
            }
            for (VkSemaphore s : blitted_) vk_.vkDestroySemaphore(vk_device_, s, nullptr);
            if (pool_) vk_.vkDestroyCommandPool(vk_device_, pool_, nullptr);
            if (display_swap_) vk_.vkDestroySwapchainKHR(vk_device_, display_swap_, nullptr);
            if (surface_) vk_.vkDestroySurfaceKHR(vk_instance_, surface_, nullptr);
        }
        if (fence_) fence_->Release();
        if (event_) CloseHandle(event_);
        if (device_) device_->Release();
        if (queue_) queue_->Release();
    }

    Vulkan vk_;
    ID3D12CommandQueue* queue_ = nullptr;
    ID3D12Device* device_ = nullptr;
    ID3D12Fence* fence_ = nullptr;
    UINT64 fence_value_ = 0;
    HANDLE event_ = nullptr;
    VkInstance vk_instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice vk_physical_ = VK_NULL_HANDLE;
    VkDevice vk_device_ = VK_NULL_HANDLE;
    uint32_t family_ = 0;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkSwapchainKHR display_swap_ = VK_NULL_HANDLE;
    VkFormat display_format_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{};
    std::vector<VkImage> display_images_;
    std::vector<VkSemaphore> blitted_;
    VkCommandPool pool_ = VK_NULL_HANDLE;
    std::array<Frame, 3> frames_{};
    size_t frame_ = 0;
    std::vector<Buffer> buffers_;
    DXGI_SWAP_CHAIN_DESC1 desc_{};
    UINT current_ = 0;
};

class Factory final : public Object<IDXGIFactory6> {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        return Query<IDXGIObject, IDXGIFactory, IDXGIFactory1, IDXGIFactory2, IDXGIFactory3, IDXGIFactory4,
                     IDXGIFactory5, IDXGIFactory6>(iid, out);
    }
    HRESULT STDMETHODCALLTYPE MakeWindowAssociation(HWND, UINT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE EnumAdapters1(UINT i, IDXGIAdapter1** out) override {
        if (!out) return E_INVALIDARG;
        *out = i ? nullptr : new Adapter;
        return i ? DXGI_ERROR_NOT_FOUND : S_OK;
    }
    BOOL STDMETHODCALLTYPE IsCurrent() override { return TRUE; }
    HRESULT STDMETHODCALLTYPE CreateSwapChainForHwnd(IUnknown* device, HWND, const DXGI_SWAP_CHAIN_DESC1* desc,
                                                     const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*,
                                                     IDXGISwapChain1** out) override {
        if (!device || !desc || !out) return E_INVALIDARG;
        *out = nullptr;
        ID3D12CommandQueue* queue = nullptr;
        if (FAILED(device->QueryInterface(__uuidof(ID3D12CommandQueue), reinterpret_cast<void**>(&queue))))
            return E_INVALIDARG;
        auto* chain = new SwapChain;
        HRESULT hr = chain->Init(queue, *desc);
        queue->Release();
        if (FAILED(hr)) {
            chain->Release();
            return hr;
        }
        *out = chain;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CheckFeatureSupport(DXGI_FEATURE feature, void* data, UINT size) override {
        if (feature != DXGI_FEATURE_PRESENT_ALLOW_TEARING || !data || size != sizeof(BOOL)) return E_INVALIDARG;
        *static_cast<BOOL*>(data) = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE EnumAdapterByGpuPreference(UINT i, DXGI_GPU_PREFERENCE, REFIID iid, void** out) override {
        if (!out) return E_INVALIDARG;
        *out = nullptr;
        if (i) return DXGI_ERROR_NOT_FOUND;
        auto* a = new Adapter;
        HRESULT hr = a->QueryInterface(iid, out);
        a->Release();
        return hr;
    }
};

}  // namespace

extern "C" HRESULT WINAPI CreateDXGIFactory2(UINT, REFIID iid, void** out) {
    if (!out) return E_POINTER;
    auto* f = new Factory;
    HRESULT hr = f->QueryInterface(iid, out);
    f->Release();
    return hr;
}
