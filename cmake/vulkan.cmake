# Vulkan rendering backend (replaces DirectX 8 entirely).
#
# Layout
#   vk8_vulkan.h            includes the vendored Khronos headers (no SDK needed)
#   vk8_core.{h,cpp}        the flat C API; device, swapchain, frames, present
#   vk8_draw.cpp            shaders, descriptor sets, pipeline cache, draw recording
#   vk8_texture.cpp         device memory, textures, uploads, samplers
#   vk8_internal.h          state shared by the three vk8_*.cpp files
#   vk8_shaders_spv.h       pre-compiled SPIR-V (scripts/win64/gen_shaders.py, from shaders/)
#   vulkan_d3d8_support.*   D3D8 <-> Vulkan translation (caps, formats, present)
#   vulkan_d3d8_draw.cpp    D3D8 buffers, device state, texture stages and draw calls
#   vulkan_d3d8_texture.cpp D3D8 textures and surfaces, format conversion, D3DX loaders
#   vulkan_d3d8_stub.*      generated D3D8 COM objects (scripts/win64/gen_dx8stub.py)
#   vulkanbackend.cpp       Direct3DCreate8 / VulkanBackend_CreateD3D8
#   d3d8_shim.cpp           builds d3d8.dll, a forwarder the engine loads by name
#
# We no longer depend on d3d8.dll or d3dx8. The dx8 SDK is fetched ONLY for its
# D3D8 type definitions (d3d8.h / d3d8types.h / d3d8caps.h).

include(FetchContent)

FetchContent_Declare(
    dx8
    GIT_REPOSITORY https://github.com/TheSuperHackers/min-dx8-sdk.git
    GIT_TAG        7bddff8c01f5fb931c3cb73d4aa8e66d303d97bc
)

FetchContent_MakeAvailable(dx8)

set(GGC_VULKAN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/vulkan")

# Vulkan is loaded at runtime (LoadLibrary("vulkan-1.dll")) and resolved through
# vkGetInstanceProcAddr, so no Vulkan SDK and no vulkan-1.lib are required to
# build. That keeps the build reproducible on a plain VS2022 machine.
add_library(core_vulkanbackend STATIC
    "${GGC_VULKAN_DIR}/vk8_core.cpp"
    "${GGC_VULKAN_DIR}/vk8_draw.cpp"
    "${GGC_VULKAN_DIR}/vk8_texture.cpp"
    "${GGC_VULKAN_DIR}/vulkan_d3d8_support.cpp"
    "${GGC_VULKAN_DIR}/vulkan_d3d8_draw.cpp"
    "${GGC_VULKAN_DIR}/vulkan_d3d8_texture.cpp"
    "${GGC_VULKAN_DIR}/vulkan_d3d8_stub.cpp"
    "${GGC_VULKAN_DIR}/vulkanbackend.cpp"
    "${GGC_VULKAN_DIR}/d3dx8_compat.cpp"
)

target_include_directories(core_vulkanbackend PUBLIC
    "${dx8_SOURCE_DIR}"
    "${GGC_VULKAN_DIR}"
)

# Same language level as the rest of the project (the backend does not link
# deps_config, which is where the engine targets get it from).
target_compile_features(core_vulkanbackend PUBLIC cxx_std_20)

# Official Khronos C headers, vendored (Apache-2.0 OR MIT).  Private: only the
# backend's own sources include Vulkan; its public headers stay Vulkan-free.
target_include_directories(core_vulkanbackend PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/x64-deps/vulkan-headers/include"
)

# DirectInput 8 is a plain Win32 API and the Windows SDK ships an x64 import library, so it
# still links. D3DX8 is 32 bit only and is replaced by d3dx8_compat.cpp above.
target_link_libraries(core_vulkanbackend PUBLIC
    dinput8
    dxguid
)

# ---------------------------------------------------------------------------
# d3d8.dll -- 64-bit forwarder so the engine's LoadLibrary("D3D8.DLL") resolves.
#
# WW3D2 loads D3D8 dynamically, and 64-bit Windows has no d3d8.dll at all, so
# without this the backend would never be reached. The DLL is emitted next to
# the game executables, where the loader looks first.
#
# MSVC only: the shim exports the D3D8 name with a linker pragma because
# d3d8.h already declares it without a dllexport attribute. The MinGW path
# keeps its own d3d8 story via cmake/mingw.cmake.
# ---------------------------------------------------------------------------
if(MSVC)
    add_library(z_d3d8_shim SHARED
        "${GGC_VULKAN_DIR}/d3d8_shim.cpp"
    )

    target_link_libraries(z_d3d8_shim PRIVATE core_vulkanbackend)

    set_target_properties(z_d3d8_shim PROPERTIES
        OUTPUT_NAME                 d3d8
        PREFIX                      ""
        RUNTIME_OUTPUT_DIRECTORY    "${CMAKE_BINARY_DIR}/GeneralsMD"
        LIBRARY_OUTPUT_DIRECTORY    "${CMAKE_BINARY_DIR}/GeneralsMD"
        ARCHIVE_OUTPUT_DIRECTORY    "${CMAKE_BINARY_DIR}/lib"
    )
endif()

# ---------------------------------------------------------------------------
# vk8_smoketest -- verifies the whole chain (Vulkan core + D3D8 surface + shim)
# against a real window. On by default so "does Vulkan work?" is one build plus
# one run away.
# ---------------------------------------------------------------------------
option(RTS_BUILD_VULKAN_SMOKETEST "Build the Vulkan backend smoke test" ON)

if(MSVC AND RTS_BUILD_VULKAN_SMOKETEST)
    add_executable(z_vk8_smoketest
        "${CMAKE_CURRENT_SOURCE_DIR}/Core/Tools/vk8_smoketest/vk8_smoketest.cpp"
    )
    target_link_libraries(z_vk8_smoketest PRIVATE core_vulkanbackend)
    # It must sit beside d3d8.dll so the bare LoadLibrary("D3D8.DLL") inside the
    # test resolves exactly the way it will inside the game.
    set_target_properties(z_vk8_smoketest PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/GeneralsMD"
    )
    add_dependencies(z_vk8_smoketest z_d3d8_shim)
endif()
