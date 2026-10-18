#pragma once
// ---------------------------------------------------------------------------
// gfxprogram.h -- shader programs on the render device.
//
// The device in gfx.h keeps the renderer's fixed-function state model.  Code
// that brings its own shaders -- the Red Alert 3 renderer, whose SPIR-V is
// converted from the RA3 effects -- draws through this interface instead: into
// the same frame, with the same depth buffer, ordered with the device's draws.
// ---------------------------------------------------------------------------
#include "vk8_core.h"

typedef VK8_ProgramApi GfxProgramApi;

/// The program interface (null before the backend exists).
const GfxProgramApi *GfxGetProgramApi();

/// Whether draws currently reach the screen.  Off-screen render targets are not
/// drawn into yet; the device drops its own draws while one is set, and program
/// draws must be skipped the same way.
bool GfxDrawingToBackBuffer();

/// The 3D scene of this frame is complete.  The scene is drawn into an
/// off-screen image (where anti-aliasing and other post-processing apply); this
/// puts it on the screen, and everything drawn afterwards -- the user interface --
/// goes straight onto the screen.  Without a call this happens at Present.
void GfxEndScene();

/// Anti-aliasing of the 3D scene (VK8_AntiAliasing: VK8_AA_NONE, VK8_AA_FXAA, VK8_AA_MSAA2/4/8).
void GfxSetAntiAliasing(int mode);
int  GfxGetAntiAliasing();
