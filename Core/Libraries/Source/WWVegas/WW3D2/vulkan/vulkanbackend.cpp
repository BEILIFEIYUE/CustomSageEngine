// ---------------------------------------------------------------------------
// Vulkan rendering backend for the 64-bit build.
//
// DirectX 8 has been removed as a dependency.  The IDirect3D8/IDirect3DDevice8
// COM surfaces are satisfied by generated stub classes (vulkan_d3d8_stub.*)
// that translate into the real Vulkan implementation in vk8_core.cpp.  The
// existing WW3D2 rendering code therefore compiles, links and runs unchanged.
//
// Entry points
//   VulkanBackend_CreateD3D8()  -- the actual factory
//   Direct3DCreate8()           -- D3D8-compatible name, used when this library
//                                  is linked directly (the d3d8.dll shim
//                                  forwards here too)
#include "vulkan_d3d8_stub.h"
#include "vk8_core.h"

#include <windows.h>

// Loader diagnostics: real Vulkan handle, resolved on demand so no Vulkan SDK
// and no vulkan-1.lib are required at build time.
static HMODULE g_vkModule = nullptr;

extern "C" bool VulkanBackend_LoadModule()
{
    return VK8_Available() != 0;
}

extern "C" void* VulkanBackend_Resolve(const char* name)
{
    if (!g_vkModule) g_vkModule = LoadLibraryA("vulkan-1.dll");
    if (!g_vkModule) return nullptr;
    return (void*)GetProcAddress(g_vkModule, name);
}

extern "C" bool VulkanBackend_IsReady()
{
    return VK8_IsReady() != 0;
}

extern "C" const char* VulkanBackend_Diagnostics()
{
    return VK8_Diagnostics();
}

// The real factory. Everything the D3D8 surface needs hangs off this object.
//
// Note there is deliberately no Direct3DCreate8() here: that D3D8-compatible
// name is defined by d3d8_shim.cpp, which is compiled into d3d8.dll.  Defining
// it here as well would give two definitions in the same image (the shim links
// this library), and the engine only ever reaches it through the DLL anyway.
extern "C" IDirect3D8* VulkanBackend_CreateD3D8(void)
{
    // Probe the loader (non-fatal when absent: the game still starts headless).
    VulkanBackend_LoadModule();
    return new VulkanIDirect3D8Stub();
}
