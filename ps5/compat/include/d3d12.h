#pragma once
// Direct3D 12 is vkd3d's: its widl headers declare the same C++ interfaces as the Windows SDK, over
// vkd3d's C objects. Struct-returning methods take a hidden result pointer, as vkd3d implements them.
#include <windows.h>

#define WIDL_EXPLICIT_AGGREGATE_RETURNS
#include <vkd3d_d3d12.h>
#include <vkd3d_d3d12sdklayers.h>

#ifndef IID_PPV_ARGS
#define IID_PPV_ARGS(pp) __uuidof(**(pp)), reinterpret_cast<void**>(pp)
#endif

extern "C" {
HRESULT WINAPI D3D12CreateDevice(IUnknown* adapter, D3D_FEATURE_LEVEL level, REFIID iid, void** device);
HRESULT WINAPI D3D12GetDebugInterface(REFIID iid, void** debug);
HRESULT WINAPI D3D12SerializeRootSignature(const D3D12_ROOT_SIGNATURE_DESC* desc, D3D_ROOT_SIGNATURE_VERSION version,
                                           ID3DBlob** blob, ID3DBlob** error);
HRESULT WINAPI D3D12SerializeVersionedRootSignature(const D3D12_VERSIONED_ROOT_SIGNATURE_DESC* desc, ID3DBlob** blob,
                                                    ID3DBlob** error);
}
