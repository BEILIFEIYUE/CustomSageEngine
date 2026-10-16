// ---------------------------------------------------------------------------
// vk8_smoketest -- end-to-end verification of the Vulkan backend.
//
// Runs its phases against a real window and reports pass/fail on stdout (and
// optionally into a log file given as argv[1]):
//
//   Phase 0  checks the D3DX compatibility math (d3dx8_compat.cpp); pure CPU,
//            runs even when no GPU is available.
//   Phase 1  drives the backend directly (vk8_core) -- instance, physical
//            device, logical device, swapchain, acquire/clear/present.
//   Phase 2  drives it the way the game does: LoadLibrary("D3D8.DLL") by bare
//            name, GetProcAddress("Direct3DCreate8"), then the D3D8 COM calls
//            (CreateDevice / GetDeviceCaps / BeginScene / Clear / Present).
//            This also proves the d3d8.dll shim is found through the normal
//            DLL search order.
//   Phase 3  draws through the same D3D8 interface the engine uses (vertex and
//            index buffers, SetStreamSource/SetIndices/SetVertexShader,
//            DrawIndexedPrimitive, DrawPrimitiveUP), captures the presented
//            frame and checks individual pixels: colour, orientation, culling
//            and D3D8's pixel-centre convention.
//
// Exit code 0 only when every check passed.
// ---------------------------------------------------------------------------
#define NOMINMAX
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "d3d8.h"
#include <d3dx8core.h>
#include <d3dx8math.h>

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

static bool IsIdentityMatrix(const D3DXMATRIX& m)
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

static void CheckProduct(const char* what, const D3DXMATRIX& a, const D3DXMATRIX& b)
{
    D3DXMATRIX product = {};
    D3DXMatrixMultiply(&product, &a, &b);
    Check(IsIdentityMatrix(product), what);
}

static void CheckSize(const char* what, DWORD fvf, UINT expected)
{
    const UINT actual = D3DXGetFVFVertexSize(fvf);
    Check(actual == expected, what);
    if (actual != expected) {
        Say("      fvf 0x%03X: expected %u bytes, got %u\n", (unsigned)fvf, expected, actual);
    }
}

static void RunPhase0()
{
    Section("Phase 0 - D3DX compatibility math");

    D3DXMATRIX inv = {};
    FLOAT det = 0.0f;

    // Identity.
    {
        const D3DXMATRIX m(1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1);
        Check(D3DXMatrixInverse(&inv, &det, &m) != nullptr && IsIdentityMatrix(inv),
              "inverse: identity maps to identity");
    }

    // Translation: the inverse negates the translation row.
    const D3DXMATRIX translation(1,0,0,0, 0,1,0,0, 0,0,1,0, 3,-4,5,1);
    {
        det = -1.0f;
        Check(D3DXMatrixInverse(&inv, &det, &translation) != nullptr, "inverse: translation is invertible");
        Check(NearlyEqual(det, 1.0f), "inverse: translation determinant is 1");
        CheckProduct("inverse: translation * inverse == identity", translation, inv);
        Check(NearlyEqual(inv.m[3][0], -3.0f) && NearlyEqual(inv.m[3][1], 4.0f) && NearlyEqual(inv.m[3][2], -5.0f),
              "inverse: translation row is negated");
    }

    // Anti-diagonal permutation: forces both row and column pivoting, and the inverse
    // equals the matrix itself. This is the regression case for the column swaps that
    // full-pivot elimination performs on the left half.
    const D3DXMATRIX antiDiag(0,0,0,1, 0,0,1,0, 0,1,0,0, 1,0,0,0);
    {
        det = 0.0f;
        Check(D3DXMatrixInverse(&inv, &det, &antiDiag) != nullptr, "inverse: permutation is invertible");
        Check(NearlyEqual(det, 1.0f), "inverse: permutation determinant is 1 (even permutation)");
        CheckProduct("inverse: permutation * inverse == identity", antiDiag, inv);
        CheckProduct("inverse: inverse * permutation == identity", inv, antiDiag);
    }

    // Swapped 2x2 block plus a scale of 5: determinant -30. The elimination order here
    // combines a row swap with a column swap in a non-permutation matrix.
    const D3DXMATRIX mixed(0,2,0,0, 3,0,0,0, 0,0,1,0, 0,0,0,5);
    {
        det = 0.0f;
        Check(D3DXMatrixInverse(&inv, &det, &mixed) != nullptr, "inverse: mixed-pivot matrix is invertible");
        Check(NearlyEqual(det, -30.0f), "inverse: mixed-pivot determinant is -30");
        CheckProduct("inverse: mixed-pivot * inverse == identity", mixed, inv);
    }

    // A singular matrix must fail and report determinant 0.
    {
        const D3DXMATRIX singular(1,2,3,4, 1,2,3,4, 0,0,1,0, 0,0,0,1);   // rows 0 and 1 equal
        det = 7.0f;
        Check(D3DXMatrixInverse(&inv, &det, &singular) == nullptr, "inverse: singular matrix returns NULL");
        Check(det == 0.0f, "inverse: singular determinant is 0");
    }

    // A NULL determinant pointer is allowed by the D3DX contract.
    Check(D3DXMatrixInverse(&inv, nullptr, &translation) != nullptr, "inverse: NULL determinant pointer is accepted");

    // D3DXVec3Transform applies the translation row with w = 1 (row-vector convention).
    {
        D3DXVECTOR3 point;
        point.x = 1.0f;
        point.y = 2.0f;
        point.z = 3.0f;
        D3DXVECTOR4 out = {};
        D3DXVec3Transform(&out, &point, &translation);
        Check(NearlyEqual(out.x, 4.0f) && NearlyEqual(out.y, -2.0f) && NearlyEqual(out.z, 8.0f) && NearlyEqual(out.w, 1.0f),
              "vec3 transform: (1,2,3) through translate(3,-4,5) is (4,-2,8)");
    }

    // Vertex sizes for the FVFs the engine actually uses (dx8fvf.h) ...
    CheckSize("fvf size: XYZ (DX8_FVF_XYZ)", D3DFVF_XYZ, 12);
    CheckSize("fvf size: XYZ|NORMAL (DX8_FVF_XYZN)", D3DFVF_XYZ | D3DFVF_NORMAL, 24);
    CheckSize("fvf size: XYZ|TEX1 (DX8_FVF_XYZUV1)", D3DFVF_XYZ | D3DFVF_TEX1, 20);
    CheckSize("fvf size: XYZ|NORMAL|TEX1 (DX8_FVF_XYZNUV1)", D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX1, 32);
    CheckSize("fvf size: XYZ|NORMAL|TEX2 (DX8_FVF_XYZNUV2)", D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX2, 40);
    CheckSize("fvf size: XYZ|NORMAL|DIFFUSE|TEX1 (DX8_FVF_XYZNDUV1)",
              D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1, 36);

    // ... and for the shader FVF with mixed texcoord sizes (2+3+3+3 floats).
    const DWORD fvfTg3 = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX4 |
                         D3DFVF_TEXCOORDSIZE2(0) | D3DFVF_TEXCOORDSIZE3(1) |
                         D3DFVF_TEXCOORDSIZE3(2) | D3DFVF_TEXCOORDSIZE3(3);
    CheckSize("fvf size: XYZNDUV1TG3 (texcoords 2+3+3+3)", fvfTg3, 72);

    // Blend-weight FVFs: the XYZBn codes are spaced two apart and a LASTBETA_UBYTE4
    // weight is a packed DWORD (still four bytes), like a FLOAT weight.
    CheckSize("fvf size: XYZB1", D3DFVF_XYZB1, 16);
    CheckSize("fvf size: XYZB2", D3DFVF_XYZB2, 20);
    CheckSize("fvf size: XYZB4|LASTBETA_UBYTE4", D3DFVF_XYZB4 | D3DFVF_LASTBETA_UBYTE4, 28);
    CheckSize("fvf size: XYZB5", D3DFVF_XYZB5, 32);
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
        VK8_SetClearColor(0xFF000000u | (r << 16) | (g << 8) | 0x40u);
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
    Section("Phase 2 - through D3D8.DLL the way the game loads it");

    // Exactly what WW3D2 does: a bare, path-less name.
    HMODULE d3d8 = LoadLibraryW(L"D3D8.DLL");
    Check(d3d8 != nullptr, "LoadLibrary(\"D3D8.DLL\") succeeds in a 64-bit process");
    if (!d3d8) {
        Say("     GetLastError=%lu -- the engine would abort DX8Wrapper::Init here\n", GetLastError());
        return 1;
    }

    wchar_t modulePath[MAX_PATH] = {};
    GetModuleFileNameW(d3d8, modulePath, MAX_PATH);
    Say("     resolved to    : %ls\n", modulePath);

    typedef IDirect3D8* (WINAPI *Direct3DCreate8Type)(UINT);
    Direct3DCreate8Type create = (Direct3DCreate8Type)(void*)GetProcAddress(d3d8, "Direct3DCreate8");
    Check(create != nullptr, "export Direct3DCreate8 present");
    if (!create) { FreeLibrary(d3d8); return 1; }

    // The DLL carries its own copy of the backend, so its state must be queried
    // through the shim rather than through this executable's static copy.
    typedef int (*ReadyFn)(void);
    typedef const char* (*DiagFn)(void);
    typedef unsigned (*CountFn)(void);
    ReadyFn    shimReady    = (ReadyFn)(void*)GetProcAddress(d3d8, "D3D8Shim_BackendReady");
    DiagFn     shimDiag     = (DiagFn)(void*)GetProcAddress(d3d8, "D3D8Shim_Diagnostics");
    CountFn    shimPresent  = (CountFn)(void*)GetProcAddress(d3d8, "D3D8Shim_PresentCount");
    CountFn    shimRecreate = (CountFn)(void*)GetProcAddress(d3d8, "D3D8Shim_RecreateCount");
    Check(shimReady && shimDiag && shimPresent && shimRecreate, "shim exposes backend introspection");

    IDirect3D8* d3d = create(D3D_SDK_VERSION);
    Check(d3d != nullptr, "Direct3DCreate8 returns an IDirect3D8");

    D3DADAPTER_IDENTIFIER8 ident = {};
    if (d3d) {
        d3d->GetAdapterIdentifier(0, 0, &ident);
        Say("     adapter        : %s  (driver %s)\n", ident.Description, ident.Driver);
    }

    D3DCAPS8 caps = {};
    if (d3d) {
        d3d->GetDeviceCaps(0, D3DDEVTYPE_HAL, &caps);
        Say("     caps           : maxTex=%ux%u aniso=%u blendStages=%u simultTex=%u\n",
            (unsigned)caps.MaxTextureWidth, (unsigned)caps.MaxTextureHeight,
            (unsigned)caps.MaxAnisotropy, (unsigned)caps.MaxTextureBlendStages,
            (unsigned)caps.MaxSimultaneousTextures);
        Check(caps.MaxSimultaneousTextures > 0, "caps report at least one texture stage");
        Check(caps.MaxTextureWidth >= 1024, "caps report a usable maximum texture size");
    }

    D3DDISPLAYMODE mode = {};
    if (d3d) {
        d3d->GetAdapterDisplayMode(0, &mode);
        Say("     display mode   : %ux%u @%uHz format=%u\n",
            (unsigned)mode.Width, (unsigned)mode.Height, (unsigned)mode.RefreshRate, (unsigned)mode.Format);
    }

    D3DPRESENT_PARAMETERS pp = {};
    pp.BackBufferWidth        = 800;
    pp.BackBufferHeight       = 600;
    pp.BackBufferFormat       = D3DFMT_X8R8G8B8;
    pp.BackBufferCount        = 1;
    pp.MultiSampleType        = D3DMULTISAMPLE_NONE;
    pp.SwapEffect             = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow          = hwnd;
    pp.Windowed               = TRUE;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    pp.Flags                  = 0;
    // Both must stay zero in windowed mode (D3D8 contract).
    pp.FullScreen_RefreshRateInHz       = 0;
    pp.FullScreen_PresentationInterval  = D3DPRESENT_INTERVAL_IMMEDIATE;

    IDirect3DDevice8* dev = nullptr;
    HRESULT hr = d3d ? d3d->CreateDevice(0, D3DDEVTYPE_HAL, hwnd,
                                         D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev)
                     : E_FAIL;
    Check(SUCCEEDED(hr) && dev != nullptr, "IDirect3D8::CreateDevice succeeds");
    if (!dev) {
        Say("     hr=0x%08lX  last error: %s\n", (unsigned long)hr, VK8_LastError());
        if (d3d) d3d->Release();
        FreeLibrary(d3d8);
        return 1;
    }

    const int kFrames = 60;
    unsigned before = shimPresent ? shimPresent() : 0;
    for (int i = 0; i < kFrames; ++i) {
        dev->BeginScene();
        dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER,
                   0xFF103080u, 1.0f, 0);
        dev->EndScene();
        Pump();
        dev->Present(nullptr, nullptr, nullptr, nullptr);
    }
    const unsigned presented = (shimPresent ? shimPresent() : 0) - before;

    Say("     frames presented: %u / %d  (recreates %u)\n",
        presented, kFrames, shimRecreate ? shimRecreate() : 0);
    Check(presented == (unsigned)kFrames, "D3D8 BeginScene/Clear/Present reached Vulkan every frame");
    Check(shimReady && shimReady() != 0, "backend still ready after 60 D3D8 frames");

    Say("\n--- shim diagnostics ---\n%s\n", shimDiag ? shimDiag() : "(n/a)");

    dev->Release();
    if (d3d) d3d->Release();
    Check(shimReady && shimReady() == 0, "releasing the D3D8 device shuts the Vulkan device down");

    FreeLibrary(d3d8);
    return 0;
}

// ---------------------------------------------------------------------------
// Phase 3 -- draw through the D3D8 interface and check the pixels.
// ---------------------------------------------------------------------------
struct ColorVertex {          // D3DFVF_XYZ | D3DFVF_DIFFUSE
    float x, y, z;
    DWORD color;
};

struct ScreenVertex {         // D3DFVF_XYZRHW | D3DFVF_DIFFUSE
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

    HMODULE d3d8 = LoadLibraryW(L"D3D8.DLL");
    typedef IDirect3D8* (WINAPI *Direct3DCreate8Type)(UINT);
    Direct3DCreate8Type create = d3d8 ? (Direct3DCreate8Type)(void*)GetProcAddress(d3d8, "Direct3DCreate8") : nullptr;
    CaptureFn     capture     = d3d8 ? (CaptureFn)(void*)GetProcAddress(d3d8, "D3D8Shim_RequestCapture") : nullptr;
    CaptureSizeFn captureSize = d3d8 ? (CaptureSizeFn)(void*)GetProcAddress(d3d8, "D3D8Shim_CaptureSize") : nullptr;
    g_readPixel               = d3d8 ? (ReadPixelFn)(void*)GetProcAddress(d3d8, "D3D8Shim_ReadCapturedPixel") : nullptr;
    typedef unsigned (*CountFn)(void);
    CountFn drawCount    = d3d8 ? (CountFn)(void*)GetProcAddress(d3d8, "D3D8Shim_DrawCount") : nullptr;
    CountFn droppedCount = d3d8 ? (CountFn)(void*)GetProcAddress(d3d8, "D3D8Shim_DroppedDrawCount") : nullptr;
    typedef const char* (*DiagFn)(void);
    DiagFn diag = d3d8 ? (DiagFn)(void*)GetProcAddress(d3d8, "D3D8Shim_Diagnostics") : nullptr;

    Check(create && capture && captureSize && g_readPixel && drawCount && droppedCount,
          "shim exposes draw counters and frame capture");
    if (!create || !capture || !captureSize || !g_readPixel || !drawCount || !droppedCount) {
        if (d3d8) FreeLibrary(d3d8);
        return 1;
    }

    IDirect3D8* d3d = create(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS pp = {};
    pp.BackBufferWidth        = 800;
    pp.BackBufferHeight       = 600;
    pp.BackBufferFormat       = D3DFMT_X8R8G8B8;
    pp.BackBufferCount        = 1;
    pp.SwapEffect             = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow          = hwnd;
    pp.Windowed               = TRUE;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    pp.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;

    IDirect3DDevice8* dev = nullptr;
    HRESULT hr = d3d ? d3d->CreateDevice(0, D3DDEVTYPE_HAL, hwnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev) : E_FAIL;
    Check(SUCCEEDED(hr) && dev != nullptr, "CreateDevice for drawing");
    if (!dev) {
        if (d3d) d3d->Release();
        FreeLibrary(d3d8);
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

    IDirect3DVertexBuffer8* vb = nullptr;
    IDirect3DIndexBuffer8*  ib = nullptr;
    hr = dev->CreateVertexBuffer(sizeof(tri), D3DUSAGE_WRITEONLY, D3DFVF_XYZ | D3DFVF_DIFFUSE, D3DPOOL_MANAGED, &vb);
    Check(SUCCEEDED(hr) && vb != nullptr, "CreateVertexBuffer");
    hr = dev->CreateIndexBuffer(sizeof(triIndices), D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ib);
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

    D3DVERTEXBUFFER_DESC vdesc = {};
    if (vb) vb->GetDesc(&vdesc);
    Check(vdesc.Size == sizeof(tri) && vdesc.FVF == (D3DFVF_XYZ | D3DFVF_DIFFUSE), "vertex buffer GetDesc reports size and FVF");

    // --- draw ------------------------------------------------------------------
    D3DMATRIX identity = {};
    identity._11 = identity._22 = identity._33 = identity._44 = 1.0f;
    dev->SetTransform(D3DTS_WORLD, &identity);
    dev->SetTransform(D3DTS_VIEW, &identity);
    dev->SetTransform(D3DTS_PROJECTION, &identity);
    dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);

    const unsigned drawsBefore = drawCount();
    const unsigned droppedBefore = droppedCount();

    dev->BeginScene();
    dev->Clear(0, nullptr, D3DCLEAR_TARGET, kClear, 1.0f, 0);

    // 1. Indexed triangle from buffers, default cull mode (CCW): it is clockwise, so visible.
    dev->SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE);
    dev->SetStreamSource(0, vb, sizeof(ColorVertex));
    dev->SetIndices(ib, 0);
    dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 3, 0, 1);

    // 2. A counter-clockwise blue triangle in the lower-left corner: culled by D3DCULL_CCW.
    const ColorVertex ccw[3] = {
        { -0.95f, -0.95f, 0.5f, kBlue },
        { -0.65f, -0.95f, 0.5f, kBlue },
        { -0.95f, -0.65f, 0.5f, kBlue },
    };
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, ccw, sizeof(ColorVertex));

    // 3. The same triangle in the upper-right corner with culling off: drawn.
    const ColorVertex ccwTop[3] = {
        {  0.65f,  0.65f, 0.5f, kBlue },
        {  0.95f,  0.65f, 0.5f, kBlue },
        {  0.65f,  0.95f, 0.5f, kBlue },
    };
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, ccwTop, sizeof(ColorVertex));

    // 4. A pre-transformed (XYZRHW) green square covering window pixels
    //    x 20..119, y 20..119 -- D3D8 pixel centres are at integer coordinates.
    const ScreenVertex quad[4] = {
        {  20.0f,  20.0f, 0.5f, 1.0f, kGreen },
        { 120.0f,  20.0f, 0.5f, 1.0f, kGreen },
        {  20.0f, 120.0f, 0.5f, 1.0f, kGreen },
        { 120.0f, 120.0f, 0.5f, 1.0f, kGreen },
    };
    dev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(ScreenVertex));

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
        CheckPixel(px(-0.88f), py(-0.88f), kClear, "counter-clockwise triangle is culled with D3DCULL_CCW");
        CheckPixel(px(0.72f), py(0.72f), kBlue, "the same triangle is drawn with D3DCULL_NONE");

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

    if (diag) Say("\n--- shim diagnostics ---\n%s\n", diag());

    dev->Release();
    if (d3d) d3d->Release();
    FreeLibrary(d3d8);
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
