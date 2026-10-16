#pragma once
// ---------------------------------------------------------------------------
// vulkan_d3d8_support -- the D3D8 <-> Vulkan translation helpers.
//
// The COM stub classes in vulkan_d3d8_stub.* are auto-generated vtable
// plumbing; they forward every interesting call into this module.  That keeps
// the generated file mechanical while the real translation logic (format
// mapping, caps synthesis, adapter identity, present path) lives in readable,
// hand-maintained code.
// ---------------------------------------------------------------------------
#include "d3d8.h"

#include "vk8_core.h"

namespace vk8s {

// --- adapter / display emulation -------------------------------------------
HRESULT  FillAdapterIdentifier(D3DADAPTER_IDENTIFIER8* out);
HRESULT  FillAdapterDisplayMode(D3DDISPLAYMODE* out);
HRESULT  FillAdapterMode(UINT mode, D3DDISPLAYMODE* out);
HMONITOR AdapterMonitor();
HRESULT  FillCaps(D3DCAPS8* out);

// --- device lifecycle -----------------------------------------------------
// Boots the Vulkan backend from the D3D8 presentation parameters.  Returns
// D3D_OK even when Vulkan is unavailable, so the game still starts headless.
HRESULT  CreateDeviceFromPresentParams(D3DPRESENT_PARAMETERS* pp);
HRESULT  ResetFromPresentParams(D3DPRESENT_PARAMETERS* pp);
HRESULT  Present();
void     OnDeviceReleased();
void     OnD3D8Released();

// --- misc -----------------------------------------------------------------
UINT    AvailableTextureMem();
HRESULT FillGammaRamp(D3DGAMMARAMP* out);
HRESULT FillRasterStatus(D3DRASTER_STATUS* out);
HRESULT FillCreationParameters(D3DDEVICE_CREATION_PARAMETERS* out);

// Diagnostics helper for the smoke test / logs.
const char* DescribeBackend();

} // namespace vk8s
