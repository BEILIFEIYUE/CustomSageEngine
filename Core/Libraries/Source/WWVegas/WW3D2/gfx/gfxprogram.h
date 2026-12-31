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

/// (CustomSageEngine, R11) The 3D scene in 16-bit floats (linear colours, blended in linear space, kept above 1: Red Alert 3's
/// HDR frame target), when the device can; set before the device is made (VK8_SetHdrScene).
void GfxSetHdrScene(bool on);

/// Anti-aliasing of the 3D scene (VK8_AntiAliasing: VK8_AA_NONE, VK8_AA_FXAA,
/// VK8_AA_SMAA, VK8_AA_TAA, VK8_AA_MSAA2/4/8).  Can change between frames.
void GfxSetAntiAliasing(int mode);
int  GfxGetAntiAliasing();
bool GfxAntiAliasingAvailable(int mode);   ///< works on this device

/// Render scale: the 3D scene is drawn at this fraction (0.33 .. 1) of the window's
/// size and the upscaler brings it up to the window's size.  Only with temporal
/// AA; otherwise the scene is drawn at the window's size.  The interface is always
/// drawn at the window's size.  Can change between frames.
void  GfxSetRenderScale(float scale);
float GfxGetRenderScale();

/// The upscaler used with temporal AA (VK8_Upscaler: VK8_UPSCALER_TAAU, built in;
/// VK8_UPSCALER_FSR, VK8_UPSCALER_DLSS).  Unavailable ones fall back to TAAU;
/// GfxGetUpscaler tells the one in use.
void GfxSetUpscaler(int upscaler);
int  GfxGetUpscaler();
bool GfxUpscalerAvailable(int upscaler);

/// Frame generation with temporal AA (VK8_FrameGeneration: VK8_FRAMEGEN_OFF,
/// VK8_FRAMEGEN_FSR, VK8_FRAMEGEN_DLSS): a frame made up between every two drawn.
/// Unavailable ones are off; GfxGetFrameGeneration tells the one in use.
void GfxSetFrameGeneration(int mode);
int  GfxGetFrameGeneration();
bool GfxFrameGenerationAvailable(int mode);

/// Where the game is in its frame (VK8_FrameMarker: VK8_MARKER_SIMULATION_START before
/// the input for the next frame is read, VK8_MARKER_RENDER_START when drawing begins),
/// for low latency and DLSS frame generation.
void GfxFrameMarker(int marker);

/// Low latency (VK8_LowLatency: VK8_LOWLATENCY_OFF, _ON, _BOOST): NVIDIA Reflex or AMD
/// Anti-Lag 2, whichever the GPU has (GfxLowLatencyTechnique names it, "" for none).
void        GfxSetLowLatency(int mode);
int         GfxGetLowLatency();
bool        GfxLowLatencyAvailable(int mode);
const char* GfxLowLatencyTechnique();

/// DLSS and DLSS frame generation need NVIDIA Streamline, started with the renderer:
/// true when it is not running now but would start the next time the game starts.
bool GfxStreamlineAfterRestart();

/// The camera the 3D scene of this frame is drawn with: D3D view and projection
/// matrices and its viewport in pixels.  Temporal anti-aliasing uses it to find
/// where the scene was in the previous frame.  Call once per frame.
void GfxSetSceneCamera(const float view[16], const float projection[16], int x, int y, int width, int height);

/// Whether moving objects should tell the device where they were in the previous
/// frame (GfxWrapper::Set_Previous_World_Transform, GfxDevice::SetPreviousBlendMatrices):
/// temporal anti-aliasing is on.
bool GfxWantsMotion();
