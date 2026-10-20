// ---------------------------------------------------------------------------
// vk8_smoketest -- end-to-end verification of the Vulkan backend.
//
// Runs its phases against a real window and reports pass/fail on stdout (and
// optionally into a log file given as argv[1]):
//
//   Phase 0  checks the D3DX compatibility math (gfx/gfxx.cpp); pure CPU,
//            runs even when no GPU is available.
//   Phase 1  drives the backend directly (vk8_core) -- instance, physical
//            device, logical device, swapchain, acquire/clear/present.
//   Phase 2  drives it the way the game does: GfxCreateAdapter, then the device
//            calls (CreateDevice / GetDeviceCaps / BeginScene / Clear / Present).
//   Phase 3  draws through the same D3D8 interface the engine uses (vertex and
//            index buffers, SetStreamSource/SetIndices/SetVertexShader,
//            DrawIndexedPrimitive, DrawPrimitiveUP), captures the presented
//            frame and checks individual pixels: colour, orientation, culling
//            and D3D8's pixel-centre convention.
//   Phase 4  textures (A8R8G8B8, R5G6B5, DXT1, UpdateTexture, GfxFilterTexture),
//            the texture stage combiner, texture factor, alpha blending, alpha
//            test, depth test, stencil and rectangle clears, again checked
//            pixel by pixel.
//
// Exit code 0 only when every check passed.
// ---------------------------------------------------------------------------
#define NOMINMAX
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "gfx.h"
#include "gfxx.h"

#include "vk8_core.h"

static int   g_failures = 0;
static FILE* g_log = nullptr;

static void Say(const char* fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    std::fputs(buf, stdout);
    std::fflush(stdout);
    if (g_log) {
        std::fputs(buf, g_log);
        std::fflush(g_log);
    }
}

static void Check(bool ok, const char* what)
{
    Say("[%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

static void Section(const char* title)
{
    Say("\n=== %s ===\n", title);
}

// ---------------------------------------------------------------------------
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void Pump(void)
{
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

static HWND CreateTestWindow(void)
{
    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"vk8_smoketest_window";
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"vk8 smoke test",
                                WS_OVERLAPPEDWINDOW, 80, 80, 800, 600,
                                nullptr, nullptr, wc.hInstance, nullptr);
    if (hwnd) {
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
    }
    return hwnd;
}

// ---------------------------------------------------------------------------
// Phase 0 -- D3DX compatibility math, the part that replaces the 32-bit-only
// d3dx8.lib. Runs before any GPU work: the checks are pure CPU arithmetic, so
// they are valid even when Vulkan is unavailable.
// ---------------------------------------------------------------------------
static bool NearlyEqual(FLOAT a, FLOAT b)
{
    const FLOAT d = a - b;
    return (d < 0.0f ? -d : d) <= 1e-4f;
}

static bool IsIdentityMatrix(const GfxMatrix4& m)
{
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            if (!NearlyEqual(m.m[row][col], (row == col) ? 1.0f : 0.0f)) {
                return false;
            }
        }
    }
    return true;
}

static void CheckProduct(const char* what, const GfxMatrix4& a, const GfxMatrix4& b)
{
    GfxMatrix4 product = {};
    GfxMatrixMultiply(&product, &a, &b);
    Check(IsIdentityMatrix(product), what);
}

static void CheckSize(const char* what, DWORD fvf, UINT expected)
{
    const UINT actual = GfxGetFVFVertexSize(fvf);
    Check(actual == expected, what);
    if (actual != expected) {
        Say("      fvf 0x%03X: expected %u bytes, got %u\n", (unsigned)fvf, expected, actual);
    }
}

static void RunPhase0()
{
    Section("Phase 0 - D3DX compatibility math");

    GfxMatrix4 inv = {};
    FLOAT det = 0.0f;

    // Identity.
    {
        const GfxMatrix4 m(1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1);
        Check(GfxMatrixInverse(&inv, &det, &m) != nullptr && IsIdentityMatrix(inv),
              "inverse: identity maps to identity");
    }

    // Translation: the inverse negates the translation row.
    const GfxMatrix4 translation(1,0,0,0, 0,1,0,0, 0,0,1,0, 3,-4,5,1);
    {
        det = -1.0f;
        Check(GfxMatrixInverse(&inv, &det, &translation) != nullptr, "inverse: translation is invertible");
        Check(NearlyEqual(det, 1.0f), "inverse: translation determinant is 1");
        CheckProduct("inverse: translation * inverse == identity", translation, inv);
        Check(NearlyEqual(inv.m[3][0], -3.0f) && NearlyEqual(inv.m[3][1], 4.0f) && NearlyEqual(inv.m[3][2], -5.0f),
              "inverse: translation row is negated");
    }

    // Anti-diagonal permutation: forces both row and column pivoting, and the inverse
    // equals the matrix itself. This is the regression case for the column swaps that
    // full-pivot elimination performs on the left half.
    const GfxMatrix4 antiDiag(0,0,0,1, 0,0,1,0, 0,1,0,0, 1,0,0,0);
    {
        det = 0.0f;
        Check(GfxMatrixInverse(&inv, &det, &antiDiag) != nullptr, "inverse: permutation is invertible");
        Check(NearlyEqual(det, 1.0f), "inverse: permutation determinant is 1 (even permutation)");
        CheckProduct("inverse: permutation * inverse == identity", antiDiag, inv);
        CheckProduct("inverse: inverse * permutation == identity", inv, antiDiag);
    }

    // Swapped 2x2 block plus a scale of 5: determinant -30. The elimination order here
    // combines a row swap with a column swap in a non-permutation matrix.
    const GfxMatrix4 mixed(0,2,0,0, 3,0,0,0, 0,0,1,0, 0,0,0,5);
    {
        det = 0.0f;
        Check(GfxMatrixInverse(&inv, &det, &mixed) != nullptr, "inverse: mixed-pivot matrix is invertible");
        Check(NearlyEqual(det, -30.0f), "inverse: mixed-pivot determinant is -30");
        CheckProduct("inverse: mixed-pivot * inverse == identity", mixed, inv);
    }

    // A singular matrix must fail and report determinant 0.
    {
        const GfxMatrix4 singular(1,2,3,4, 1,2,3,4, 0,0,1,0, 0,0,0,1);   // rows 0 and 1 equal
        det = 7.0f;
        Check(GfxMatrixInverse(&inv, &det, &singular) == nullptr, "inverse: singular matrix returns NULL");
        Check(det == 0.0f, "inverse: singular determinant is 0");
    }

    // A NULL determinant pointer is allowed by the D3DX contract.
    Check(GfxMatrixInverse(&inv, nullptr, &translation) != nullptr, "inverse: NULL determinant pointer is accepted");

    // GfxVec3Transform applies the translation row with w = 1 (row-vector convention).
    {
        GfxVector3 point;
        point.x = 1.0f;
        point.y = 2.0f;
        point.z = 3.0f;
        GfxVector4 out = {};
        GfxVec3Transform(&out, &point, &translation);
        Check(NearlyEqual(out.x, 4.0f) && NearlyEqual(out.y, -2.0f) && NearlyEqual(out.z, 8.0f) && NearlyEqual(out.w, 1.0f),
              "vec3 transform: (1,2,3) through translate(3,-4,5) is (4,-2,8)");
    }

    // Vertex sizes for the FVFs the engine actually uses (dx8fvf.h) ...
    CheckSize("fvf size: XYZ (DX8_FVF_XYZ)", GFXFVF_XYZ, 12);
    CheckSize("fvf size: XYZ|NORMAL (DX8_FVF_XYZN)", GFXFVF_XYZ | GFXFVF_NORMAL, 24);
    CheckSize("fvf size: XYZ|TEX1 (DX8_FVF_XYZUV1)", GFXFVF_XYZ | GFXFVF_TEX1, 20);
    CheckSize("fvf size: XYZ|NORMAL|TEX1 (DX8_FVF_XYZNUV1)", GFXFVF_XYZ | GFXFVF_NORMAL | GFXFVF_TEX1, 32);
    CheckSize("fvf size: XYZ|NORMAL|TEX2 (DX8_FVF_XYZNUV2)", GFXFVF_XYZ | GFXFVF_NORMAL | GFXFVF_TEX2, 40);
    CheckSize("fvf size: XYZ|NORMAL|DIFFUSE|TEX1 (DX8_FVF_XYZNDUV1)",
              GFXFVF_XYZ | GFXFVF_NORMAL | GFXFVF_DIFFUSE | GFXFVF_TEX1, 36);

    // ... and for the shader FVF with mixed texcoord sizes (2+3+3+3 floats).
    const DWORD fvfTg3 = GFXFVF_XYZ | GFXFVF_NORMAL | GFXFVF_DIFFUSE | GFXFVF_TEX4 |
                         GFXFVF_TEXCOORDSIZE2(0) | GFXFVF_TEXCOORDSIZE3(1) |
                         GFXFVF_TEXCOORDSIZE3(2) | GFXFVF_TEXCOORDSIZE3(3);
    CheckSize("fvf size: XYZNDUV1TG3 (texcoords 2+3+3+3)", fvfTg3, 72);

    // Blend-weight FVFs: the XYZBn codes are spaced two apart and a LASTBETA_UBYTE4
    // weight is a packed DWORD (still four bytes), like a FLOAT weight.
    CheckSize("fvf size: XYZB1", GFXFVF_XYZB1, 16);
    CheckSize("fvf size: XYZB2", GFXFVF_XYZB2, 20);
    CheckSize("fvf size: XYZB4|LASTBETA_UBYTE4", GFXFVF_XYZB4 | GFXFVF_LASTBETA_UBYTE4, 28);
    CheckSize("fvf size: XYZB5", GFXFVF_XYZB5, 32);
}

// ---------------------------------------------------------------------------
static int RunPhase1(HWND hwnd)
{
    Section("Phase 1 - vk8_core directly");

    Check(VK8_Available() != 0, "vulkan-1.dll is loadable");

    if (!VK8_Init(hwnd, 800, 600, VK8_FORMAT_AUTO)) {
        Check(false, "VK8_Init creates instance/device/swapchain");
        Say("     last error: %s\n", VK8_LastError());
        Say("%s\n", VK8_InitTrace());
        return 1;
    }
    Check(true, "VK8_Init creates instance/device/swapchain");

    Say("\n--- init trace ---\n%s\n", VK8_InitTrace());

    VK8_DeviceInfo info = {};
    Check(VK8_GetDeviceInfo(&info) != 0 && info.valid != 0, "device info available");
    if (info.valid) {
        Say("     gpu            : %s\n", info.deviceName);
        Say("     vendor/device  : 0x%04x / 0x%04x  type=%u\n", info.vendorID, info.deviceID, info.deviceType);
        Say("     api version    : %u.%u.%u\n",
            (info.apiVersion >> 22) & 0x7Fu, (info.apiVersion >> 12) & 0x3FFu, info.apiVersion & 0xFFFu);
        Say("     limits layout  : %s\n", info.limitsValid ? "verified (canaries passed)" : "MISMATCH");
        Say("     maxTex2D/3D    : %u / %u\n", info.maxImageDimension2D, info.maxImageDimension3D);
        Say("     vertex attrs   : %u (bindings %u)\n", info.maxVertexInputAttributes, info.maxVertexInputBindings);
        Say("     anisotropy     : %.1f   maxPointSize %.1f\n", info.maxSamplerAnisotropy, info.maxPointSize);
        Say("     color targets  : %u   maxSamples %u\n", info.maxColorAttachments, info.maxSampleCount);
        Check(info.limitsValid != 0, "VkPhysicalDeviceLimits layout matches the hand-written declaration");
    }

    VK8_DisplayInfo disp = {};
    if (VK8_GetDisplayInfo(&disp)) {
        Say("     swapchain      : %ux%u  vkFormat=%u  images=%u\n",
            disp.width, disp.height, disp.surfaceFormat, disp.swapchainImageCount);
    }

    const int kFrames = 60;
    unsigned before = VK8_PresentCount();
    for (int i = 0; i < kFrames; ++i) {
        // A colour ramp makes the presented frames visibly different.
        const unsigned r = (unsigned)(i * 4) & 0xFFu;
        const unsigned g = (unsigned)(255 - (i * 4)) & 0xFFu;
        VK8_Clear(VK8_CLEAR_COLOR, 0xFF000000u | (r << 16) | (g << 8) | 0x40u, 1.0f, 0, nullptr, 0);
        Pump();
        VK8_Present();
    }
    const unsigned presented = VK8_PresentCount() - before;

    Say("     frames presented: %u / %d  (acquire failures %u, recreates %u)\n",
        presented, kFrames, VK8_AcquireFailCount(), VK8_RecreateCount());
    Check(presented == (unsigned)kFrames, "every frame was acquired, cleared and presented");
    Check(VK8_AcquireFailCount() == 0, "no swapchain acquire failures");

    Say("\n--- diagnostics ---\n%s\n", VK8_Diagnostics());

    VK8_Shutdown();
    Check(VK8_IsReady() == 0, "VK8_Shutdown tears the device down");

    return 0;
}

// ---------------------------------------------------------------------------
static int RunPhase2(HWND hwnd)
{
    Section("Phase 2 - through the Gfx device the way the game creates it");

    // Exactly what WW3D2 does: GfxWrapper::Init creates the adapter directly.
    typedef int (*ReadyFn)(void);
    typedef const char* (*DiagFn)(void);
    typedef unsigned (*CountFn)(void);
    ReadyFn    backendReady    = VK8_IsReady;
    DiagFn     backendDiag     = VK8_Diagnostics;
    CountFn    presentCount  = VK8_PresentCount;
    CountFn    recreateCount = VK8_RecreateCount;

    GfxAdapter* d3d = GfxCreateAdapter();
    Check(d3d != nullptr, "GfxCreateAdapter returns an adapter");

    GFXADAPTER_IDENTIFIER ident = {};
    if (d3d) {
        d3d->GetAdapterIdentifier(0, 0, &ident);
        Say("     adapter        : %s  (driver %s)\n", ident.Description, ident.Driver);
    }

    GFXCAPS caps = {};
    if (d3d) {
        d3d->GetDeviceCaps(0, GFXDEVTYPE_HAL, &caps);
        Say("     caps           : maxTex=%ux%u aniso=%u blendStages=%u simultTex=%u\n",
            (unsigned)caps.MaxTextureWidth, (unsigned)caps.MaxTextureHeight,
            (unsigned)caps.MaxAnisotropy, (unsigned)caps.MaxTextureBlendStages,
            (unsigned)caps.MaxSimultaneousTextures);
        Check(caps.MaxSimultaneousTextures > 0, "caps report at least one texture stage");
        Check(caps.MaxTextureWidth >= 1024, "caps report a usable maximum texture size");
    }

    GFXDISPLAYMODE mode = {};
    if (d3d) {
        d3d->GetAdapterDisplayMode(0, &mode);
        Say("     display mode   : %ux%u @%uHz format=%u\n",
            (unsigned)mode.Width, (unsigned)mode.Height, (unsigned)mode.RefreshRate, (unsigned)mode.Format);
    }

    GFXPRESENT_PARAMETERS pp = {};
    pp.BackBufferWidth        = 800;
    pp.BackBufferHeight       = 600;
    pp.BackBufferFormat       = GFXFMT_X8R8G8B8;
    pp.BackBufferCount        = 1;
    pp.MultiSampleType        = GFXMULTISAMPLE_NONE;
    pp.SwapEffect             = GFXSWAPEFFECT_DISCARD;
    pp.hDeviceWindow          = hwnd;
    pp.Windowed               = TRUE;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = GFXFMT_D24S8;
    pp.Flags                  = 0;
    // Both must stay zero in windowed mode (D3D8 contract).
    pp.FullScreen_RefreshRateInHz       = 0;
    pp.FullScreen_PresentationInterval  = GFXPRESENT_INTERVAL_IMMEDIATE;

    GfxDevice* dev = nullptr;
    HRESULT hr = d3d ? d3d->CreateDevice(0, GFXDEVTYPE_HAL, hwnd,
                                         GFXCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev)
                     : E_FAIL;
    Check(SUCCEEDED(hr) && dev != nullptr, "GfxAdapter::CreateDevice succeeds");
    if (!dev) {
        Say("     hr=0x%08lX  last error: %s\n", (unsigned long)hr, VK8_LastError());
        if (d3d) d3d->Release();
        return 1;
    }

    const int kFrames = 60;
    unsigned before = presentCount ? presentCount() : 0;
    for (int i = 0; i < kFrames; ++i) {
        dev->BeginScene();
        dev->Clear(0, nullptr, GFXCLEAR_TARGET | GFXCLEAR_ZBUFFER,
                   0xFF103080u, 1.0f, 0);
        dev->EndScene();
        Pump();
        dev->Present(nullptr, nullptr, nullptr, nullptr);
    }
    const unsigned presented = (presentCount ? presentCount() : 0) - before;

    Say("     frames presented: %u / %d  (recreates %u)\n",
        presented, kFrames, recreateCount ? recreateCount() : 0);
    Check(presented == (unsigned)kFrames, "D3D8 BeginScene/Clear/Present reached Vulkan every frame");
    Check(backendReady && backendReady() != 0, "backend still ready after 60 device frames");

    Say("\n--- backend diagnostics ---\n%s\n", backendDiag ? backendDiag() : "(n/a)");

    dev->Release();
    if (d3d) d3d->Release();
    Check(backendReady && backendReady() == 0, "releasing the device shuts the Vulkan device down");

    return 0;
}

// ---------------------------------------------------------------------------
// Phase 3 -- draw through the D3D8 interface and check the pixels.
// ---------------------------------------------------------------------------
struct ColorVertex {          // GFXFVF_XYZ | GFXFVF_DIFFUSE
    float x, y, z;
    DWORD color;
};

struct ScreenVertex {         // GFXFVF_XYZRHW | GFXFVF_DIFFUSE
    float x, y, z, rhw;
    DWORD color;
};

static const DWORD kClear = 0xFF103080u;
static const DWORD kRed   = 0xFFFF0000u;
static const DWORD kGreen = 0xFF00FF00u;
static const DWORD kBlue  = 0xFF0000FFu;

typedef void (*CaptureFn)(void);
typedef int  (*CaptureSizeFn)(unsigned*, unsigned*);
typedef int  (*ReadPixelFn)(unsigned, unsigned, unsigned*);

static ReadPixelFn g_readPixel = nullptr;

static void CheckPixel(unsigned x, unsigned y, DWORD expected, const char* what)
{
    unsigned got = 0;
    const bool read = g_readPixel && g_readPixel(x, y, &got) != 0;
    const bool ok = read && (got & 0x00FFFFFFu) == (expected & 0x00FFFFFFu);
    char line[256];
    std::snprintf(line, sizeof(line), "%s  (pixel %u,%u = %06X, want %06X)",
                  what, x, y, read ? (got & 0x00FFFFFFu) : 0xFFFFFFu, (unsigned)(expected & 0x00FFFFFFu));
    Check(ok, line);
}

// Saves the captured frame as a 32-bit BMP so a person can look at it.
static bool SaveCaptureBmp(const char* path, unsigned w, unsigned h)
{
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;

    BITMAPFILEHEADER fh = {};
    BITMAPINFOHEADER ih = {};
    ih.biSize        = sizeof(ih);
    ih.biWidth       = (LONG)w;
    ih.biHeight      = -(LONG)h;          // top-down rows
    ih.biPlanes      = 1;
    ih.biBitCount    = 32;
    ih.biCompression = BI_RGB;
    ih.biSizeImage   = w * h * 4u;
    fh.bfType    = 0x4D42;                // "BM"
    fh.bfOffBits = sizeof(fh) + sizeof(ih);
    fh.bfSize    = fh.bfOffBits + ih.biSizeImage;

    bool ok = std::fwrite(&fh, sizeof(fh), 1, f) == 1 && std::fwrite(&ih, sizeof(ih), 1, f) == 1;
    for (unsigned y = 0; ok && y < h; ++y) {
        for (unsigned x = 0; ok && x < w; ++x) {
            unsigned argb = 0;
            g_readPixel(x, y, &argb);
            const unsigned bgra = argb | 0xFF000000u;   // BMP stores B,G,R,X in memory
            ok = std::fwrite(&bgra, 4, 1, f) == 1;
        }
    }
    std::fclose(f);
    return ok;
}

static int RunPhase3(HWND hwnd)
{
    Section("Phase 3 - drawing through D3D8 (buffers, FVF, draw calls, pixel readback)");

    CaptureFn     capture     = VK8_RequestCapture;
    CaptureSizeFn captureSize = VK8_CaptureSize;
    g_readPixel               = VK8_ReadCapturedPixel;
    typedef unsigned (*CountFn)(void);
    CountFn drawCount    = VK8_DrawCount;
    CountFn droppedCount = VK8_DroppedDrawCount;
    typedef const char* (*DiagFn)(void);
    DiagFn diag = VK8_Diagnostics;
    (void)drawCount; (void)diag;

    GfxAdapter* d3d = GfxCreateAdapter();
    GFXPRESENT_PARAMETERS pp = {};
    pp.BackBufferWidth        = 800;
    pp.BackBufferHeight       = 600;
    pp.BackBufferFormat       = GFXFMT_X8R8G8B8;
    pp.BackBufferCount        = 1;
    pp.SwapEffect             = GFXSWAPEFFECT_DISCARD;
    pp.hDeviceWindow          = hwnd;
    pp.Windowed               = TRUE;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = GFXFMT_D24S8;
    pp.FullScreen_PresentationInterval = GFXPRESENT_INTERVAL_IMMEDIATE;

    GfxDevice* dev = nullptr;
    HRESULT hr = d3d ? d3d->CreateDevice(0, GFXDEVTYPE_HAL, hwnd, GFXCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev) : E_FAIL;
    Check(SUCCEEDED(hr) && dev != nullptr, "CreateDevice for drawing");
    if (!dev) {
        if (d3d) d3d->Release();
        return 1;
    }

    // --- resources, filled through Lock/Unlock exactly like WW3D2 does -------
    // A clockwise triangle (D3D8's front face) around the centre of the screen,
    // apex at the top: (-0.5,-0.5) -> (0,0.5) -> (0.5,-0.5) in clip space.
    const ColorVertex tri[3] = {
        { -0.5f, -0.5f, 0.5f, kRed },
        {  0.0f,  0.5f, 0.5f, kRed },
        {  0.5f, -0.5f, 0.5f, kRed },
    };
    const WORD triIndices[3] = { 0, 1, 2 };

    GfxVertexBuffer* vb = nullptr;
    GfxIndexBuffer*  ib = nullptr;
    hr = dev->CreateVertexBuffer(sizeof(tri), GFXUSAGE_WRITEONLY, GFXFVF_XYZ | GFXFVF_DIFFUSE, GFXPOOL_MANAGED, &vb);
    Check(SUCCEEDED(hr) && vb != nullptr, "CreateVertexBuffer");
    hr = dev->CreateIndexBuffer(sizeof(triIndices), GFXUSAGE_WRITEONLY, GFXFMT_INDEX16, GFXPOOL_MANAGED, &ib);
    Check(SUCCEEDED(hr) && ib != nullptr, "CreateIndexBuffer");

    bool filled = false;
    if (vb && ib) {
        BYTE* p = nullptr;
        if (SUCCEEDED(vb->Lock(0, 0, &p, 0)) && p) { std::memcpy(p, tri, sizeof(tri)); vb->Unlock(); filled = true; }
        p = nullptr;
        if (SUCCEEDED(ib->Lock(0, sizeof(triIndices), &p, 0)) && p) { std::memcpy(p, triIndices, sizeof(triIndices)); ib->Unlock(); }
        else filled = false;
    }
    Check(filled, "Lock/Unlock hands out writable buffer memory");

    GFXVERTEXBUFFER_DESC vdesc = {};
    if (vb) vb->GetDesc(&vdesc);
    Check(vdesc.Size == sizeof(tri) && vdesc.FVF == (GFXFVF_XYZ | GFXFVF_DIFFUSE), "vertex buffer GetDesc reports size and FVF");

    // --- draw ------------------------------------------------------------------
    GFXMATRIX identity = {};
    identity._11 = identity._22 = identity._33 = identity._44 = 1.0f;
    dev->SetTransform(GFXTS_WORLD, &identity);
    dev->SetTransform(GFXTS_VIEW, &identity);
    dev->SetTransform(GFXTS_PROJECTION, &identity);
    dev->SetRenderState(GFXRS_LIGHTING, FALSE);
    dev->SetRenderState(GFXRS_ZENABLE, GFXZB_FALSE);

    const unsigned drawsBefore = drawCount();
    const unsigned droppedBefore = droppedCount();

    dev->BeginScene();
    dev->Clear(0, nullptr, GFXCLEAR_TARGET, kClear, 1.0f, 0);

    // 1. Indexed triangle from buffers, default cull mode (CCW): it is clockwise, so visible.
    dev->SetVertexShader(GFXFVF_XYZ | GFXFVF_DIFFUSE);
    dev->SetStreamSource(0, vb, sizeof(ColorVertex));
    dev->SetIndices(ib, 0);
    dev->DrawIndexedPrimitive(GFXPT_TRIANGLELIST, 0, 3, 0, 1);

    // 2. A counter-clockwise blue triangle in the lower-left corner: culled by GFXCULL_CCW.
    const ColorVertex ccw[3] = {
        { -0.95f, -0.95f, 0.5f, kBlue },
        { -0.65f, -0.95f, 0.5f, kBlue },
        { -0.95f, -0.65f, 0.5f, kBlue },
    };
    dev->DrawPrimitiveUP(GFXPT_TRIANGLELIST, 1, ccw, sizeof(ColorVertex));

    // 3. The same triangle in the upper-right corner with culling off: drawn.
    const ColorVertex ccwTop[3] = {
        {  0.65f,  0.65f, 0.5f, kBlue },
        {  0.95f,  0.65f, 0.5f, kBlue },
        {  0.65f,  0.95f, 0.5f, kBlue },
    };
    dev->SetRenderState(GFXRS_CULLMODE, GFXCULL_NONE);
    dev->SetVertexShader(GFXFVF_XYZ | GFXFVF_DIFFUSE);
    dev->DrawPrimitiveUP(GFXPT_TRIANGLELIST, 1, ccwTop, sizeof(ColorVertex));

    // 4. A pre-transformed (XYZRHW) green square covering window pixels
    //    x 20..119, y 20..119 -- D3D8 pixel centres are at integer coordinates.
    const ScreenVertex quad[4] = {
        {  20.0f,  20.0f, 0.5f, 1.0f, kGreen },
        { 120.0f,  20.0f, 0.5f, 1.0f, kGreen },
        {  20.0f, 120.0f, 0.5f, 1.0f, kGreen },
        { 120.0f, 120.0f, 0.5f, 1.0f, kGreen },
    };
    dev->SetVertexShader(GFXFVF_XYZRHW | GFXFVF_DIFFUSE);
    dev->DrawPrimitiveUP(GFXPT_TRIANGLESTRIP, 2, quad, sizeof(ScreenVertex));

    dev->EndScene();
    capture();
    Pump();
    dev->Present(nullptr, nullptr, nullptr, nullptr);

    const unsigned draws = drawCount() - drawsBefore;
    const unsigned dropped = droppedCount() - droppedBefore;
    Say("     draws recorded : %u  (dropped %u)\n", draws, dropped);
    Check(draws == 4 && dropped == 0, "all four draw calls reached Vulkan");

    unsigned w = 0, h = 0;
    const bool captured = captureSize(&w, &h) != 0 && w >= 200 && h >= 200;
    Say("     captured frame : %ux%u\n", w, h);
    Check(captured, "presented frame was captured for readback");

    if (captured) {
        // Clip space x in [-1,1] maps to pixels [0,w); y is up in clip space, down on screen.
        auto px = [w](float ndcX) { return (unsigned)((ndcX + 1.0f) * 0.5f * (float)w); };
        auto py = [h](float ndcY) { return (unsigned)((1.0f - ndcY) * 0.5f * (float)h); };

        CheckPixel(w - 5, h - 5, kClear, "Clear() colour fills the frame");
        CheckPixel(px(0.0f), py(0.0f), kRed, "indexed triangle covers the screen centre");
        // Orientation: the triangle is wide at the bottom (clip y = -0.4) and
        // narrow at the top (clip y = +0.4).  Mirrored in Y, these two swap.
        CheckPixel(px(0.3f), py(-0.4f), kRed, "triangle is wide near its base (image not flipped)");
        CheckPixel(px(0.3f), py(0.4f), kClear, "triangle is narrow near its apex (image not flipped)");
        CheckPixel(px(-0.88f), py(-0.88f), kClear, "counter-clockwise triangle is culled with GFXCULL_CCW");
        CheckPixel(px(0.72f), py(0.72f), kBlue, "the same triangle is drawn with GFXCULL_NONE");

        CheckPixel(70, 70, kGreen, "XYZRHW square drawn at window coordinates");
        CheckPixel(20, 20, kGreen, "XYZRHW: first covered pixel is (20,20)");
        CheckPixel(119, 119, kGreen, "XYZRHW: last covered pixel is (119,119)");
        CheckPixel(19, 70, kClear, "XYZRHW: pixel 19 is outside (D3D8 pixel centres)");
        CheckPixel(120, 70, kClear, "XYZRHW: pixel 120 is outside (D3D8 pixel centres)");

        if (SaveCaptureBmp("vk8_smoketest_phase3.bmp", w, h)) {
            Say("     frame saved    : vk8_smoketest_phase3.bmp\n");
        }
    }

    // The device holds references on the bound buffers; dropping the bindings
    // and our own references must free them without trouble.
    dev->SetStreamSource(0, nullptr, 0);
    dev->SetIndices(nullptr, 0);
    if (vb) Check(vb->Release() == 0, "vertex buffer released (bindings dropped their references)");
    if (ib) Check(ib->Release() == 0, "index buffer released (bindings dropped their references)");

    if (diag) Say("\n--- backend diagnostics ---\n%s\n", diag());

    dev->Release();
    if (d3d) d3d->Release();
    g_readPixel = nullptr;
    return 0;
}

// ---------------------------------------------------------------------------
// Phase 4 -- textures, texture stages, blending, alpha test, depth, stencil.
// ---------------------------------------------------------------------------
struct TexVertex {            // GFXFVF_XYZRHW | GFXFVF_DIFFUSE | GFXFVF_TEX1
    float x, y, z, rhw;
    DWORD color;
    float u, v;
};
static const DWORD kTexFVF = GFXFVF_XYZRHW | GFXFVF_DIFFUSE | GFXFVF_TEX1;

static void DrawQuad(GfxDevice* dev, float x, float y, float w, float h, float z, DWORD color)
{
    const TexVertex q[4] = {
        { x,     y,     z, 1.0f, color, 0.0f, 0.0f },
        { x + w, y,     z, 1.0f, color, 1.0f, 0.0f },
        { x,     y + h, z, 1.0f, color, 0.0f, 1.0f },
        { x + w, y + h, z, 1.0f, color, 1.0f, 1.0f },
    };
    dev->SetVertexShader(kTexFVF);
    dev->DrawPrimitiveUP(GFXPT_TRIANGLESTRIP, 2, q, sizeof(TexVertex));
}

// Fills every pixel of a texture level through LockRect (32-bit formats).
static bool FillTexture32(GfxTexture* t, UINT w, UINT h, DWORD (*pixel)(UINT, UINT))
{
    GFXLOCKED_RECT lr = {};
    if (!t || FAILED(t->LockRect(0, &lr, nullptr, 0))) return false;
    for (UINT y = 0; y < h; ++y) {
        DWORD* row = (DWORD*)((BYTE*)lr.pBits + y * lr.Pitch);
        for (UINT x = 0; x < w; ++x) row[x] = pixel(x, y);
    }
    t->UnlockRect(0);
    return true;
}

static DWORD Quadrants(UINT x, UINT y)
{
    // 4x4: red | green over blue | white, alpha 255 except the white quadrant.
    if (y < 2) return x < 2 ? kRed : kGreen;
    return x < 2 ? kBlue : 0x00FFFFFFu;   // white with alpha 0
}

static void CheckPixelNear(unsigned x, unsigned y, DWORD expected, unsigned tolerance, const char* what)
{
    unsigned got = 0;
    const bool read = g_readPixel && g_readPixel(x, y, &got) != 0;
    bool ok = read;
    for (int s = 0; ok && s < 24; s += 8) {
        const int a = (int)((got >> s) & 255), b = (int)((expected >> s) & 255);
        ok = (unsigned)std::abs(a - b) <= tolerance;
    }
    char line[256];
    std::snprintf(line, sizeof(line), "%s  (pixel %u,%u = %06X, want %06X +-%u)",
                  what, x, y, read ? (got & 0x00FFFFFFu) : 0xFFFFFFu, (unsigned)(expected & 0x00FFFFFFu), tolerance);
    Check(ok, line);
}

static int RunPhase4(HWND hwnd)
{
    Section("Phase 4 - textures, stages, blending, alpha test, depth, stencil");

    CaptureFn     capture     = VK8_RequestCapture;
    CaptureSizeFn captureSize = VK8_CaptureSize;
    g_readPixel               = VK8_ReadCapturedPixel;
    typedef unsigned (*CountFn)(void);
    CountFn drawCount    = VK8_DrawCount;
    CountFn droppedCount = VK8_DroppedDrawCount;
    typedef const char* (*DiagFn)(void);
    DiagFn diag = VK8_Diagnostics;
    (void)drawCount; (void)diag;

    GfxAdapter* d3d = GfxCreateAdapter();
    GFXPRESENT_PARAMETERS pp = {};
    pp.BackBufferWidth = 800; pp.BackBufferHeight = 600;
    pp.BackBufferFormat = GFXFMT_X8R8G8B8; pp.BackBufferCount = 1;
    pp.SwapEffect = GFXSWAPEFFECT_DISCARD; pp.hDeviceWindow = hwnd; pp.Windowed = TRUE;
    pp.EnableAutoDepthStencil = TRUE; pp.AutoDepthStencilFormat = GFXFMT_D24S8;
    GfxDevice* dev = nullptr;
    if (d3d) d3d->CreateDevice(0, GFXDEVTYPE_HAL, hwnd, GFXCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev);
    Check(dev != nullptr, "CreateDevice for phase 4");
    if (!dev) { if (d3d) d3d->Release(); return 1; }

    // --- caps and formats -------------------------------------------------------
    GFXCAPS caps = {};
    dev->GetDeviceCaps(&caps);
    Check(caps.VertexShaderVersion == 0 && caps.PixelShaderVersion == 0,
          "caps report fixed function only (engine takes its non-shader paths)");
    Check(d3d->CheckDeviceFormat(0, GFXDEVTYPE_HAL, GFXFMT_X8R8G8B8, 0, GFXRTYPE_TEXTURE, GFXFMT_DXT1) == GFX_OK &&
          d3d->CheckDeviceFormat(0, GFXDEVTYPE_HAL, GFXFMT_X8R8G8B8, 0, GFXRTYPE_TEXTURE, GFXFMT_R5G6B5) == GFX_OK,
          "CheckDeviceFormat accepts DXT1 and R5G6B5 textures");
    Check(d3d->CheckDeviceFormat(0, GFXDEVTYPE_HAL, GFXFMT_X8R8G8B8, 0, GFXRTYPE_TEXTURE, GFXFMT_P8) != GFX_OK,
          "CheckDeviceFormat rejects palettised P8");

    // --- textures ---------------------------------------------------------------------
    GfxTexture *quad = nullptr, *r565 = nullptr, *dxt1 = nullptr, *white = nullptr, *sysmem = nullptr, *video = nullptr;
    dev->CreateTexture(4, 4, 1, 0, GFXFMT_A8R8G8B8, GFXPOOL_MANAGED, &quad);
    dev->CreateTexture(4, 4, 1, 0, GFXFMT_R5G6B5, GFXPOOL_MANAGED, &r565);
    dev->CreateTexture(4, 4, 1, 0, GFXFMT_DXT1, GFXPOOL_MANAGED, &dxt1);
    dev->CreateTexture(2, 2, 2, 0, GFXFMT_A8R8G8B8, GFXPOOL_MANAGED, &white);
    dev->CreateTexture(4, 4, 1, 0, GFXFMT_A8R8G8B8, GFXPOOL_SYSTEMMEM, &sysmem);
    dev->CreateTexture(4, 4, 1, 0, GFXFMT_A8R8G8B8, GFXPOOL_DEFAULT, &video);
    Check(quad && r565 && dxt1 && white && sysmem && video, "CreateTexture for A8R8G8B8, R5G6B5, DXT1, SYSTEMMEM, DEFAULT");
    if (!(quad && r565 && dxt1 && white && sysmem && video)) { dev->Release(); d3d->Release(); return 1; }

    FillTexture32(quad, 4, 4, Quadrants);
    FillTexture32(white, 2, 2, [](UINT, UINT) -> DWORD { return 0xFFFFFFFFu; });
    FillTexture32(sysmem, 4, 4, [](UINT, UINT) -> DWORD { return 0xFFFF00FFu; });   // magenta
    {
        GFXLOCKED_RECT lr = {};
        if (SUCCEEDED(r565->LockRect(0, &lr, nullptr, 0))) {
            for (UINT y = 0; y < 4; ++y) for (UINT x = 0; x < 4; ++x) ((WORD*)((BYTE*)lr.pBits + y * lr.Pitch))[x] = 0x001F;  // blue
            r565->UnlockRect(0);
        }
        // One DXT1 block, both endpoints pure red (0xF800), every index 0.
        const BYTE block[8] = { 0x00, 0xF8, 0x00, 0xF8, 0, 0, 0, 0 };
        if (SUCCEEDED(dxt1->LockRect(0, &lr, nullptr, 0))) { std::memcpy(lr.pBits, block, 8); dxt1->UnlockRect(0); }
    }
    Check(SUCCEEDED(dev->UpdateTexture(sysmem, video)), "UpdateTexture SYSTEMMEM -> DEFAULT");

    GFXSURFACE_DESC sd = {};
    dxt1->GetLevelDesc(0, &sd);
    Check(sd.Format == GFXFMT_DXT1 && sd.Width == 4 && sd.Height == 4 && sd.Size == 8, "GetLevelDesc of a DXT1 level");

    // GfxFilterTexture (pure CPU here): level 1 of a black/white checker is grey.
    {
        GfxTexture* checker = nullptr;
        dev->CreateTexture(2, 2, 2, 0, GFXFMT_A8R8G8B8, GFXPOOL_MANAGED, &checker);
        FillTexture32(checker, 2, 2, [](UINT x, UINT y) -> DWORD { return ((x + y) & 1) ? 0xFFFFFFFFu : 0xFF000000u; });
        bool ok = checker && SUCCEEDED(GfxFilterTexture(checker, nullptr, 0, GFX_FILTER_BOX));
        GFXLOCKED_RECT lr = {};
        if (ok && SUCCEEDED(checker->LockRect(1, &lr, nullptr, GFXLOCK_READONLY))) {
            const DWORD v = *(DWORD*)lr.pBits;
            ok = (v & 0xFF) >= 126 && (v & 0xFF) <= 129;
            checker->UnlockRect(1);
        } else ok = false;
        Check(ok, "GfxFilterTexture averages level 0 into level 1");
        if (checker) checker->Release();
    }

    // --- draw ---------------------------------------------------------------------------
    const unsigned droppedBefore = droppedCount();
    dev->BeginScene();
    dev->Clear(0, nullptr, GFXCLEAR_TARGET | GFXCLEAR_ZBUFFER | GFXCLEAR_STENCIL, kClear, 1.0f, 0);
    dev->SetRenderState(GFXRS_LIGHTING, FALSE);
    dev->SetRenderState(GFXRS_CULLMODE, GFXCULL_NONE);
    dev->SetRenderState(GFXRS_ZENABLE, GFXZB_FALSE);
    dev->SetTextureStageState(0, GFXTSS_MAGFILTER, GFXTEXF_POINT);
    dev->SetTextureStageState(0, GFXTSS_MINFILTER, GFXTEXF_POINT);

    // A. 4x4 texture on a 64x64 quad, colour = texture.
    dev->SetTexture(0, quad);
    dev->SetTextureStageState(0, GFXTSS_COLOROP, GFXTOP_SELECTARG1);
    dev->SetTextureStageState(0, GFXTSS_COLORARG1, GFXTA_TEXTURE);
    dev->SetTextureStageState(0, GFXTSS_ALPHAOP, GFXTOP_SELECTARG1);
    dev->SetTextureStageState(0, GFXTSS_ALPHAARG1, GFXTA_TEXTURE);
    DrawQuad(dev, 20, 20, 64, 64, 0.5f, 0xFFFFFFFFu);

    // B. Format conversion: R5G6B5 and DXT1.
    dev->SetTexture(0, r565);
    DrawQuad(dev, 100, 20, 32, 32, 0.5f, 0xFFFFFFFFu);
    dev->SetTexture(0, dxt1);
    DrawQuad(dev, 140, 20, 32, 32, 0.5f, 0xFFFFFFFFu);
    // UpdateTexture result.
    dev->SetTexture(0, video);
    DrawQuad(dev, 180, 20, 32, 32, 0.5f, 0xFFFFFFFFu);

    // C. Default stage 0 (MODULATE texture * diffuse) with a grey diffuse.
    dev->SetTexture(0, white);
    dev->SetTextureStageState(0, GFXTSS_COLOROP, GFXTOP_MODULATE);
    dev->SetTextureStageState(0, GFXTSS_COLORARG2, GFXTA_DIFFUSE);
    DrawQuad(dev, 220, 20, 32, 32, 0.5f, 0xFF808080u);

    // D. Texture factor.
    dev->SetTexture(0, nullptr);
    dev->SetRenderState(GFXRS_TEXTUREFACTOR, 0xFF00FFFFu);
    dev->SetTextureStageState(0, GFXTSS_COLOROP, GFXTOP_SELECTARG1);
    dev->SetTextureStageState(0, GFXTSS_COLORARG1, GFXTA_TFACTOR);
    DrawQuad(dev, 260, 20, 32, 32, 0.5f, 0xFFFFFFFFu);

    // E. Alpha blending: half-transparent green over opaque red.
    dev->SetTextureStageState(0, GFXTSS_COLORARG1, GFXTA_DIFFUSE);
    dev->SetTextureStageState(0, GFXTSS_ALPHAOP, GFXTOP_SELECTARG1);
    dev->SetTextureStageState(0, GFXTSS_ALPHAARG1, GFXTA_DIFFUSE);
    DrawQuad(dev, 300, 20, 32, 32, 0.5f, kRed);
    dev->SetRenderState(GFXRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(GFXRS_SRCBLEND, GFXBLEND_SRCALPHA);
    dev->SetRenderState(GFXRS_DESTBLEND, GFXBLEND_INVSRCALPHA);
    DrawQuad(dev, 300, 20, 32, 32, 0.5f, 0x8000FF00u);
    dev->SetRenderState(GFXRS_ALPHABLENDENABLE, FALSE);

    // F. Alpha test: the quadrant texture again; its white quadrant has alpha 0.
    dev->SetTexture(0, quad);
    dev->SetTextureStageState(0, GFXTSS_COLORARG1, GFXTA_TEXTURE);
    dev->SetTextureStageState(0, GFXTSS_ALPHAARG1, GFXTA_TEXTURE);
    dev->SetRenderState(GFXRS_ALPHATESTENABLE, TRUE);
    dev->SetRenderState(GFXRS_ALPHAFUNC, GFXCMP_GREATER);
    dev->SetRenderState(GFXRS_ALPHAREF, 128);
    DrawQuad(dev, 340, 20, 64, 64, 0.5f, 0xFFFFFFFFu);
    dev->SetRenderState(GFXRS_ALPHATESTENABLE, FALSE);
    dev->SetTexture(0, nullptr);
    dev->SetTextureStageState(0, GFXTSS_COLORARG1, GFXTA_DIFFUSE);
    dev->SetTextureStageState(0, GFXTSS_ALPHAARG1, GFXTA_DIFFUSE);

    // G. Depth: near blue first, then a far red one on top fails LESSEQUAL.
    dev->SetRenderState(GFXRS_ZENABLE, GFXZB_TRUE);
    dev->SetRenderState(GFXRS_ZWRITEENABLE, TRUE);
    dev->SetRenderState(GFXRS_ZFUNC, GFXCMP_LESSEQUAL);
    DrawQuad(dev, 20, 120, 64, 64, 0.2f, kBlue);
    DrawQuad(dev, 52, 120, 64, 64, 0.8f, kRed);     // overlaps the right half of the blue one
    dev->SetRenderState(GFXRS_ZENABLE, GFXZB_FALSE);

    // H. Stencil: write 1 into a square without touching colour, then a big
    //    green quad that only passes where the stencil is 1.
    dev->SetRenderState(GFXRS_STENCILENABLE, TRUE);
    dev->SetRenderState(GFXRS_STENCILFUNC, GFXCMP_ALWAYS);
    dev->SetRenderState(GFXRS_STENCILREF, 1);
    dev->SetRenderState(GFXRS_STENCILPASS, GFXSTENCILOP_REPLACE);
    dev->SetRenderState(GFXRS_COLORWRITEENABLE, 0);
    DrawQuad(dev, 160, 140, 32, 32, 0.5f, kRed);
    dev->SetRenderState(GFXRS_COLORWRITEENABLE, 0xF);
    dev->SetRenderState(GFXRS_STENCILFUNC, GFXCMP_EQUAL);
    dev->SetRenderState(GFXRS_STENCILPASS, GFXSTENCILOP_KEEP);
    DrawQuad(dev, 140, 120, 72, 72, 0.5f, kGreen);
    dev->SetRenderState(GFXRS_STENCILENABLE, FALSE);

    // I. A mid-frame Clear with a rectangle.
    GFXRECT rect = { 240, 120, 272, 152 };
    dev->Clear(1, &rect, GFXCLEAR_TARGET, kGreen, 1.0f, 0);

    // J. Render to texture, in the middle of the scene: a 64x64 target cleared
    //    blue, a red quad in its top-left quarter, a near green and a far red quad
    //    with depth (its own depth buffer: the device's is another size) in the
    //    bottom half; then back to the back buffer, the target drawn as a texture,
    //    and one more quad to show the scene goes on.
    Check(d3d->CheckDeviceFormat(0, GFXDEVTYPE_HAL, GFXFMT_X8R8G8B8, GFXUSAGE_RENDERTARGET, GFXRTYPE_TEXTURE,
                                 GFXFMT_A8R8G8B8) == GFX_OK, "CheckDeviceFormat accepts A8R8G8B8 render targets");
    GfxTexture* target = nullptr;
    GfxSurface *targetLevel = nullptr, *backBuffer = nullptr, *depthBuffer = nullptr;
    dev->CreateTexture(64, 64, 1, GFXUSAGE_RENDERTARGET, GFXFMT_A8R8G8B8, GFXPOOL_DEFAULT, &target);
    if (target) target->GetSurfaceLevel(0, &targetLevel);
    dev->GetRenderTarget(&backBuffer);
    dev->GetDepthStencilSurface(&depthBuffer);
    const bool rtMade = target && targetLevel && backBuffer && depthBuffer;
    Check(rtMade, "J: render target texture made");
    if (rtMade) {
        Check(SUCCEEDED(dev->SetRenderTarget(targetLevel, depthBuffer)), "J: SetRenderTarget to the texture");
        GFXVIEWPORT vp = {};
        dev->GetViewport(&vp);
        Check(vp.Width == 64 && vp.Height == 64, "J: the viewport is the whole target");
        dev->Clear(0, nullptr, GFXCLEAR_TARGET | GFXCLEAR_ZBUFFER, kBlue, 1.0f, 0);
        DrawQuad(dev, 0, 0, 32, 32, 0.5f, kRed);
        dev->SetRenderState(GFXRS_ZENABLE, GFXZB_TRUE);
        dev->SetRenderState(GFXRS_ZWRITEENABLE, TRUE);
        DrawQuad(dev, 32, 32, 32, 32, 0.2f, kGreen);
        DrawQuad(dev, 0, 32, 64, 32, 0.8f, kRed);
        dev->SetRenderState(GFXRS_ZENABLE, GFXZB_FALSE);
        Check(SUCCEEDED(dev->SetRenderTarget(backBuffer, depthBuffer)), "J: SetRenderTarget back to the back buffer");
        dev->SetTexture(0, target);
        dev->SetTextureStageState(0, GFXTSS_COLOROP, GFXTOP_SELECTARG1);
        dev->SetTextureStageState(0, GFXTSS_COLORARG1, GFXTA_TEXTURE);
        DrawQuad(dev, 440, 20, 64, 64, 0.5f, 0xFFFFFFFFu);
        dev->SetTexture(0, nullptr);
        dev->SetTextureStageState(0, GFXTSS_COLORARG1, GFXTA_DIFFUSE);
        DrawQuad(dev, 520, 20, 16, 16, 0.5f, kGreen);
    }
    if (targetLevel) targetLevel->Release();
    if (backBuffer) backBuffer->Release();
    if (depthBuffer) depthBuffer->Release();

    dev->EndScene();
    capture();
    Pump();
    dev->Present(nullptr, nullptr, nullptr, nullptr);
    Check(droppedCount() == droppedBefore, "no draw was dropped");

    unsigned w = 0, h = 0;
    if (captureSize(&w, &h) && w >= 420 && h >= 200) {
        CheckPixel(28, 28, kRed,   "A: texture top-left quadrant (red)");
        CheckPixel(76, 28, kGreen, "A: texture top-right quadrant (green)");
        CheckPixel(28, 76, kBlue,  "A: texture bottom-left quadrant (blue)");
        CheckPixel(76, 76, 0xFFFFFFu, "A: texture bottom-right quadrant (white)");
        CheckPixel(116, 36, kBlue, "B: R5G6B5 texture converted (blue)");
        CheckPixel(156, 36, kRed,  "B: DXT1 texture decoded (red)");
        CheckPixel(196, 36, 0xFF00FFu, "UpdateTexture copied the system-memory texture (magenta)");
        CheckPixelNear(236, 36, 0x808080u, 2, "C: MODULATE texture x diffuse (grey)");
        CheckPixel(276, 36, 0x00FFFFu, "D: TFACTOR selected (cyan)");
        CheckPixelNear(316, 36, 0x7F8000u, 3, "E: SRCALPHA/INVSRCALPHA blend of green over red");
        CheckPixel(348, 28, kRed,   "F: alpha test keeps opaque texels");
        CheckPixel(396, 76, kClear, "F: alpha test discards alpha-0 texels");
        CheckPixel(36, 150, kBlue,  "G: depth: near quad visible");
        CheckPixel(76, 150, kBlue,  "G: depth: far quad hidden where they overlap");
        CheckPixel(108, 150, kRed,  "G: depth: far quad visible where nothing is in front");
        CheckPixel(176, 156, kGreen, "H: stencil: drawn where the stencil was set");
        CheckPixel(146, 126, kClear, "H: stencil: rejected elsewhere");
        CheckPixel(256, 136, kGreen, "I: Clear with a rectangle");
        CheckPixel(280, 136, kClear, "I: ...and only inside it");
        if (rtMade) {
            CheckPixel(448, 28, kRed,   "J: render to texture: the quad drawn into the target");
            CheckPixel(496, 28, kBlue,  "J: render to texture: the target's clear");
            CheckPixel(496, 76, kGreen, "J: render to texture: depth test inside the target (near quad)");
            CheckPixel(448, 76, kRed,   "J: render to texture: depth test inside the target (far quad)");
            CheckPixel(528, 28, kGreen, "J: the scene goes on after the target");
        }
        if (SaveCaptureBmp("vk8_smoketest_phase4.bmp", w, h)) Say("     frame saved    : vk8_smoketest_phase4.bmp\n");
    } else {
        Check(false, "phase 4 frame captured");
    }

    dev->SetTexture(0, nullptr);
    if (target) target->Release();
    GfxTexture* all[] = { quad, r565, dxt1, white, sysmem, video };
    bool released = true;
    for (GfxTexture* t : all) released = released && t->Release() == 0;
    Check(released, "textures released (SetTexture dropped its reference)");

    if (diag) Say("\n--- backend diagnostics ---\n%s\n", diag());
    dev->Release();
    d3d->Release();
    g_readPixel = nullptr;
    return 0;
}

// ---------------------------------------------------------------------------
int main(int argc, char** argv)
{
    if (argc > 1) g_log = std::fopen(argv[1], "w");

    Say("vk8_smoketest - Vulkan backend verification\n");
    Say("build: %s %s\n", __DATE__, __TIME__);

    RunPhase0();

    HWND hwnd = CreateTestWindow();
    Check(hwnd != nullptr, "test window created");
    if (!hwnd) {
        Say("GetLastError=%lu\n", GetLastError());
        if (g_log) std::fclose(g_log);
        return 2;
    }

    RunPhase1(hwnd);
    RunPhase2(hwnd);
    RunPhase3(hwnd);
    RunPhase4(hwnd);

    Section("Summary");
    if (g_failures == 0) {
        Say("ALL CHECKS PASSED\n");
    } else {
        Say("%d CHECK(S) FAILED\n", g_failures);
    }

    DestroyWindow(hwnd);
    if (g_log) std::fclose(g_log);
    return g_failures == 0 ? 0 : 1;
}
