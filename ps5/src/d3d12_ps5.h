#pragma once
// What the device (d3d12_ps5.cpp) and the swap chain (dxgi_ps5.cpp) share: one vkd3d instance over the
// RADV linked into the title.
#include <d3d12.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <vkd3d.h>

namespace ps5gx {
PFN_vkGetInstanceProcAddr Loader();
vkd3d_instance* Instance();
}  // namespace ps5gx
