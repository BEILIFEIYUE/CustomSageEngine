// ---------------------------------------------------------------------------
// d3d8_shim.cpp -- a 64-bit D3D8.DLL that forwards to the Vulkan backend.
//
// Why this exists
//   WW3D2 does not link d3d8; it does
//       D3D8Lib = LoadLibrary("D3D8.DLL");
//       Direct3DCreate8Ptr = GetProcAddress(D3D8Lib, "Direct3DCreate8");
//   A 64-bit process cannot load the 32-bit d3d8.dll that ships in SysWOW64, and
//   64-bit Windows has no d3d8.dll in System32 at all, so that LoadLibrary()
//   fails and DX8Wrapper::Init() gives up before the Vulkan backend is ever
//   consulted.
//
//   This module is built as `d3d8.dll` and placed next to the game executables.
//   The application directory is searched first for a non-KnownDLL name, so the
//   engine's LoadLibrary("D3D8.DLL") picks it up and the Vulkan backend becomes
//   reachable without patching a single line of engine code.
//
//   It is intentionally a pure forwarder: all logic lives in the backend
//   (vulkanbackend.cpp / vk8_core.cpp) so there is only one implementation.
// ---------------------------------------------------------------------------
#define NOMINMAX
#include <windows.h>

#include "d3d8.h"

#include "vk8_core.h"

// d3d8.h already declares Direct3DCreate8 without a dllexport attribute, so we
// cannot add one to the definition (C2375: redefinition with different
// linkage).  The MSVC linker pragma exports the symbol instead; other toolchains
// get the usual __declspec.
#if defined(_MSC_VER)
#  define GGC_SHIM_EXPORT(name) __pragma(comment(linker, "/export:" name))
#  define GGC_SHIM_DLLEXPORT
#else
#  define GGC_SHIM_EXPORT(name)
#  define GGC_SHIM_DLLEXPORT __declspec(dllexport)
#endif

// Real entry point, implemented in vulkanbackend.cpp (part of
// core_vulkanbackend, which this DLL links).
extern "C" IDirect3D8* VulkanBackend_CreateD3D8(void);

GGC_SHIM_EXPORT("Direct3DCreate8")

extern "C" GGC_SHIM_DLLEXPORT IDirect3D8* WINAPI Direct3DCreate8(UINT SDKVersion)
{
    (void)SDKVersion;   // the backend negotiates its own Vulkan version

    // Pin this DLL for the life of the process.  DX8Wrapper::Shutdown() calls
    // FreeLibrary(D3D8Lib) while textures that the engine still holds (static
    // and leaked ones) have not been released yet; their destructors later
    // call Release() into the unloaded module and crash on exit.
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       reinterpret_cast<LPCWSTR>(&Direct3DCreate8), &self);

    return VulkanBackend_CreateD3D8();
}

// ---------------------------------------------------------------------------
// Backend introspection, exported so callers can observe the state of *this*
// module's backend instance rather than a statically linked copy of it (the
// executables also link core_vulkanbackend).  The smoke test uses these; they
// are cheap read-only getters.
// ---------------------------------------------------------------------------
extern "C" __declspec(dllexport) int D3D8Shim_BackendReady(void)
{
    return VK8_IsReady() ? 1 : 0;
}

extern "C" __declspec(dllexport) const char* D3D8Shim_Diagnostics(void)
{
    return VK8_Diagnostics();
}

extern "C" __declspec(dllexport) unsigned D3D8Shim_PresentCount(void)
{
    return VK8_PresentCount();
}

extern "C" __declspec(dllexport) unsigned D3D8Shim_RecreateCount(void)
{
    return VK8_RecreateCount();
}

extern "C" __declspec(dllexport) unsigned D3D8Shim_DrawCount(void)
{
    return VK8_DrawCount();
}

extern "C" __declspec(dllexport) unsigned D3D8Shim_DroppedDrawCount(void)
{
    return VK8_DroppedDrawCount();
}

// Frame capture: request before Present, read pixels (0xAARRGGBB) after it.
extern "C" __declspec(dllexport) void D3D8Shim_RequestCapture(void)
{
    VK8_RequestCapture();
}

extern "C" __declspec(dllexport) int D3D8Shim_CaptureSize(unsigned* width, unsigned* height)
{
    return VK8_CaptureSize(width, height);
}

extern "C" __declspec(dllexport) int D3D8Shim_ReadCapturedPixel(unsigned x, unsigned y, unsigned* argb)
{
    return VK8_ReadCapturedPixel(x, y, argb);
}

BOOL APIENTRY DllMain(HMODULE, DWORD, LPVOID)
{
    return TRUE;
}

// Shader programs and textures for the Red Alert 3 renderer in the executable
// (see VK8_ProgramApi in vk8_core.h).
extern "C" __declspec(dllexport) const VK8_ProgramApi* D3D8Shim_ProgramApi(void)
{
    return VK8_GetProgramApi();
}
