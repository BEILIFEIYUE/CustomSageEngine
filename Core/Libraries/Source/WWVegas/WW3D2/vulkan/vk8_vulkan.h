#pragma once
// ---------------------------------------------------------------------------
// vk8_vulkan.h -- the one place the backend includes Vulkan.
//
// The official Khronos headers are vendored in Dependencies/x64-deps/vulkan-headers
// (C headers only, Apache-2.0 OR MIT), so no Vulkan SDK is needed to build.
// VK_NO_PROTOTYPES keeps the build from linking vulkan-1.lib: every entry point
// is resolved at runtime through vkGetInstanceProcAddr / vkGetDeviceProcAddr
// after vulkan-1.dll is loaded with LoadLibrary.
//
// Using the real headers (instead of hand-written declarations) removes the
// whole "struct layout drifted from the driver's" class of bug.
// ---------------------------------------------------------------------------
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <vulkan/vulkan.h>
