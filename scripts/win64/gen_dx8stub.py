#!/usr/bin/env python3
"""Generate the Vulkan-backed D3D8 COM-interface stub.

Parses the real d3d8.h (vendored min-dx8-sdk) and emits:

  vulkan_d3d8_stub.h   -- one stub class per D3D8 interface, each a thin
                          COM object with reference counting
  vulkan_d3d8_stub.cpp -- method bodies: reference counting plus one-line
                          forwards into vulkan_d3d8_support (the hand-written
                          D3D8 -> Vulkan translation layer) for every call the
                          engine actually depends on

Anything without a hook stays a safe no-op placeholder; those are listed in
NOOP_IFACES / NOOP_METHODS at the bottom so the remaining work is explicit.

Usage: gen_dx8stub.py [d3d8.h] [output-dir]
Regenerating from the same inputs is byte-for-byte deterministic.
"""
import os
import re
import sys

_here = os.path.dirname(os.path.abspath(__file__))
_repo = os.path.normpath(os.path.join(_here, os.pardir, os.pardir))

# d3d8.h comes from the vendored min-dx8-sdk snapshot; the generated stub is
# checked in, so this script is a maintenance tool only (not part of the build).
DX8H = os.environ.get("DX8H") or os.path.join(
    _repo, "Dependencies", "x64-deps", "min-dx8-sdk", "d3d8.h")
OUTDIR = os.environ.get("OUTDIR") or os.path.join(
    _repo, "Core", "Libraries", "Source", "WWVegas", "WW3D2", "vulkan")

if len(sys.argv) > 1:
    DX8H = sys.argv[1]
if len(sys.argv) > 2:
    OUTDIR = sys.argv[2]

if not os.path.isfile(DX8H):
    raise SystemExit("d3d8.h not found: %s" % DX8H)

os.makedirs(OUTDIR, exist_ok=True)

src = open(DX8H, encoding="utf-8", errors="replace").read()
lines = src.splitlines()

# ---- parse interfaces + methods -------------------------------------------
iface_re = re.compile(r"DECLARE_INTERFACE_?\(([A-Za-z0-9_]+)(?:,\s*([A-Za-z0-9_]+))?\)")
stm_re = re.compile(r"STDMETHOD_?\(\s*([A-Za-z0-9_]+)\s*,\s*([A-Za-z0-9_]+)\s*\)\s*\((THIS[^)]*)\)\s*PURE;")
stm2_re = re.compile(r"STDMETHOD\(\s*([A-Za-z0-9_]+)\s*\)\s*\((THIS[^)]*)\)\s*PURE;")

interfaces = {}   # name -> {"base": str|None, "methods": [(ret, name, params, is_hr)]}
cur = None
for ln in lines:
    m = iface_re.search(ln)
    if m:
        interfaces[m.group(1)] = {"base": m.group(2), "methods": []}
        cur = m.group(1)
        continue
    if cur is None:
        continue
    mh = stm_re.search(ln)
    if mh:
        interfaces[cur]["methods"].append((mh.group(1), mh.group(2), mh.group(3), False))
        continue
    mt = stm2_re.search(ln)
    if mt:
        interfaces[cur]["methods"].append(("HRESULT", mt.group(1), mt.group(2), True))
        continue


# A few declarations in d3d8.h leave parameters unnamed; hooks need the names.
PARAM_OVERRIDES = {
    ("IDirect3DDevice8", "DrawIndexedPrimitive"):
        "THIS_ D3DPRIMITIVETYPE PrimitiveType,UINT minIndex,UINT NumVertices,UINT startIndex,UINT primCount",
    ("IDirect3DDevice8", "MultiplyTransform"):
        "THIS_ D3DTRANSFORMSTATETYPE State,CONST D3DMATRIX* pMatrix",
    ("IDirect3DDevice8", "SetLight"):
        "THIS_ DWORD Index,CONST D3DLIGHT8* pLight",
    ("IDirect3DDevice8", "GetLight"):
        "THIS_ DWORD Index,D3DLIGHT8* pLight",
}
for (iface, method), params in PARAM_OVERRIDES.items():
    methods = interfaces[iface]["methods"]
    for i, (ret, mn, _old, is_hr) in enumerate(methods):
        if mn == method:
            methods[i] = (ret, mn, params, is_hr)
            break
    else:
        raise SystemExit("PARAM_OVERRIDES: %s::%s not found in d3d8.h" % (iface, method))


def ancestors(name, seen=None):
    if seen is None:
        seen = []
    b = interfaces.get(name, {}).get("base")
    if b and b in interfaces and b not in seen:
        seen.append(b)
        ancestors(b, seen)
    return seen


def flatten_methods(name):
    seen = {}
    order = []
    for inf in [name] + ancestors(name):
        for (ret, mn, params, is_hr) in interfaces[inf]["methods"]:
            if mn not in seen:
                seen[mn] = (ret, params, is_hr)
                order.append(mn)
    return [(k, seen[k]) for k in order]


# ---- hooks: real behaviour per (interface, method) ------------------------
# Bodies are emitted verbatim.  `${...}` is not used; argument names come
# straight from d3d8.h so they match the declaration.
HOOKS = {
    # ---- IDirect3D8 -------------------------------------------------------
    ("IDirect3D8", "GetAdapterCount"):     ["    return 1;"],
    ("IDirect3D8", "GetAdapterModeCount"): ["    return 1;   // mode 0 == this adapter's current mode"],
    ("IDirect3D8", "GetAdapterIdentifier"): ["    return vk8s::FillAdapterIdentifier(pIdentifier);"],
    ("IDirect3D8", "GetAdapterDisplayMode"): ["    return vk8s::FillAdapterDisplayMode(pMode);"],
    ("IDirect3D8", "EnumAdapterModes"):     ["    return vk8s::FillAdapterMode(Mode, pMode);"],
    ("IDirect3D8", "GetAdapterMonitor"):    ["    return vk8s::AdapterMonitor();"],
    ("IDirect3D8", "GetDeviceCaps"):        ["    return vk8s::FillCaps(pCaps);"],
    ("IDirect3D8", "CreateDevice"): [
        "    // Boot the Vulkan backend from the D3D8 presentation parameters.",
        "    vk8s::CreateDeviceFromPresentParams(pPresentationParameters);",
        "    if (ppReturnedDeviceInterface) *ppReturnedDeviceInterface = new VulkanIDirect3DDevice8Stub();",
        "    return hr_ok();",
    ],

    # ---- IDirect3DDevice8 -------------------------------------------------
    ("IDirect3DDevice8", "GetDeviceCaps"):      ["    return vk8s::FillCaps(pCaps);"],
    ("IDirect3DDevice8", "GetDisplayMode"):     ["    return vk8s::FillAdapterDisplayMode(pMode);"],
    ("IDirect3DDevice8", "GetCreationParameters"): ["    return vk8s::FillCreationParameters(pParameters);"],
    ("IDirect3DDevice8", "GetAvailableTextureMem"): ["    return vk8s::AvailableTextureMem();"],
    # GetGammaRamp is declared void in D3D8, so it must not return a value.
    ("IDirect3DDevice8", "GetGammaRamp"): [
        "    vk8s::FillGammaRamp(pRamp);",
        "    return;",
    ],
    ("IDirect3DDevice8", "GetRasterStatus"):    ["    return vk8s::FillRasterStatus(pRasterStatus);"],
    ("IDirect3DDevice8", "ShowCursor"):         ["    return TRUE;"],
    ("IDirect3DDevice8", "ValidateDevice"): [
        "    if (pNumPasses) *pNumPasses = 1;",
        "    return hr_ok();",
    ],
    ("IDirect3DDevice8", "Clear"):
        ["    return vk8s::Clear(Count, pRects, Flags, Color, Z, Stencil);"],
    ("IDirect3DDevice8", "Present"):            ["    return vk8s::Present();"],
    ("IDirect3DDevice8", "Reset"):              ["    return vk8s::ResetFromPresentParams(pPresentationParameters);"],

    # resources (vulkan_d3d8_draw.cpp)
    ("IDirect3DDevice8", "CreateVertexBuffer"):
        ["    return vk8s::CreateVertexBuffer(Length, Usage, FVF, Pool, ppVertexBuffer);"],
    ("IDirect3DDevice8", "CreateIndexBuffer"):
        ["    return vk8s::CreateIndexBuffer(Length, Usage, Format, Pool, ppIndexBuffer);"],
    ("IDirect3DVertexBuffer8", "Lock"):
        ["    return vk8s::LockBuffer(buf_, OffsetToLock, SizeToLock, ppbData, Flags);"],
    ("IDirect3DVertexBuffer8", "GetDesc"):  ["    return vk8s::FillVertexBufferDesc(buf_, pDesc);"],
    ("IDirect3DVertexBuffer8", "GetType"):  ["    return D3DRTYPE_VERTEXBUFFER;"],
    ("IDirect3DIndexBuffer8", "Lock"):
        ["    return vk8s::LockBuffer(buf_, OffsetToLock, SizeToLock, ppbData, Flags);"],
    ("IDirect3DIndexBuffer8", "GetDesc"):   ["    return vk8s::FillIndexBufferDesc(buf_, pDesc);"],
    ("IDirect3DIndexBuffer8", "GetType"):   ["    return D3DRTYPE_INDEXBUFFER;"],

    # device state (vulkan_d3d8_draw.cpp)
    ("IDirect3DDevice8", "SetStreamSource"):
        ["    return vk8s::SetStreamSource(StreamNumber, pStreamData, Stride);"],
    ("IDirect3DDevice8", "GetStreamSource"):
        ["    return vk8s::GetStreamSource(StreamNumber, ppStreamData, pStride);"],
    ("IDirect3DDevice8", "SetIndices"):     ["    return vk8s::SetIndices(pIndexData, BaseVertexIndex);"],
    ("IDirect3DDevice8", "GetIndices"):     ["    return vk8s::GetIndices(ppIndexData, pBaseVertexIndex);"],
    ("IDirect3DDevice8", "SetVertexShader"): ["    return vk8s::SetVertexShader(Handle);"],
    ("IDirect3DDevice8", "GetVertexShader"): ["    return vk8s::GetVertexShader(pHandle);"],
    # Programmable shaders are not implemented (the caps report VS/PS version 0).
    # Failing creation, with a zero handle, is what makes the engine fall back
    # to its fixed-function paths; succeeding silently left a garbage handle and
    # drew effects such as the terrain with the shader's stage setup, i.e. black.
    ("IDirect3DDevice8", "CreateVertexShader"):
        ["    if (pHandle) *pHandle = 0;",
         "    return D3DERR_INVALIDCALL;"],
    ("IDirect3DDevice8", "CreatePixelShader"):
        ["    if (pHandle) *pHandle = 0;",
         "    return D3DERR_INVALIDCALL;"],
    ("IDirect3DDevice8", "GetPixelShader"):
        ["    if (pHandle) *pHandle = 0;",
         "    return D3D_OK;"],
    ("IDirect3DDevice8", "SetTransform"):   ["    return vk8s::SetTransform(State, pMatrix);"],
    ("IDirect3DDevice8", "GetTransform"):   ["    return vk8s::GetTransform(State, pMatrix);"],
    ("IDirect3DDevice8", "MultiplyTransform"): ["    return vk8s::MultiplyTransform(State, pMatrix);"],
    ("IDirect3DDevice8", "SetRenderState"): ["    return vk8s::SetRenderState(State, Value);"],
    ("IDirect3DDevice8", "GetRenderState"): ["    return vk8s::GetRenderState(State, pValue);"],
    ("IDirect3DDevice8", "SetViewport"):    ["    return vk8s::SetViewport(pViewport);"],
    ("IDirect3DDevice8", "SetMaterial"):    ["    return vk8s::SetMaterial(pMaterial);"],
    ("IDirect3DDevice8", "GetMaterial"):    ["    return vk8s::GetMaterial(pMaterial);"],
    ("IDirect3DDevice8", "SetLight"):       ["    return vk8s::SetLight(Index, pLight);"],
    ("IDirect3DDevice8", "GetLight"):       ["    return vk8s::GetLight(Index, pLight);"],
    ("IDirect3DDevice8", "LightEnable"):    ["    return vk8s::LightEnable(Index, Enable);"],
    ("IDirect3DDevice8", "GetLightEnable"): ["    return vk8s::GetLightEnable(Index, pEnable);"],
    ("IDirect3DDevice8", "GetViewport"):    ["    return vk8s::GetViewport(pViewport);"],

    # drawing (vulkan_d3d8_draw.cpp)
    ("IDirect3DDevice8", "DrawPrimitive"):
        ["    return vk8s::DrawPrimitive(PrimitiveType, StartVertex, PrimitiveCount);"],
    ("IDirect3DDevice8", "DrawIndexedPrimitive"):
        ["    return vk8s::DrawIndexedPrimitive(PrimitiveType, minIndex, NumVertices, startIndex, primCount);"],
    ("IDirect3DDevice8", "DrawPrimitiveUP"):
        ["    return vk8s::DrawPrimitiveUP(PrimitiveType, PrimitiveCount, pVertexStreamZeroData, VertexStreamZeroStride);"],
    ("IDirect3DDevice8", "DrawIndexedPrimitiveUP"): [
        "    return vk8s::DrawIndexedPrimitiveUP(PrimitiveType, MinVertexIndex, NumVertexIndices, PrimitiveCount,",
        "                                        pIndexData, IndexDataFormat, pVertexStreamZeroData, VertexStreamZeroStride);",
    ],

    # textures and surfaces (vulkan_d3d8_texture.cpp)
    ("IDirect3D8", "CheckDeviceFormat"):
        ["    return vk8s::CheckDeviceFormat(Usage, RType, CheckFormat);"],
    ("IDirect3DDevice8", "CreateTexture"):
        ["    return vk8s::CreateTexture(Width, Height, Levels, Usage, Format, Pool, ppTexture);"],
    ("IDirect3DDevice8", "CreateImageSurface"):
        ["    return vk8s::CreateImageSurface(Width, Height, Format, ppSurface);"],
    ("IDirect3DDevice8", "CopyRects"):
        ["    return vk8s::CopyRects(pSourceSurface, pSourceRectsArray, cRects, pDestinationSurface, pDestPointsArray);"],
    ("IDirect3DDevice8", "UpdateTexture"):
        ["    return vk8s::UpdateTexture(pSourceTexture, pDestinationTexture);"],
    ("IDirect3DDevice8", "GetBackBuffer"):  ["    return vk8s::GetBackBufferSurface(ppBackBuffer);"],
    ("IDirect3DDevice8", "GetRenderTarget"): ["    return vk8s::GetBackBufferSurface(ppRenderTarget);"],
    ("IDirect3DDevice8", "GetDepthStencilSurface"):
        ["    return vk8s::GetDepthStencilSurface(ppZStencilSurface);"],
    ("IDirect3DDevice8", "SetRenderTarget"):
        ["    return vk8s::SetRenderTarget(pRenderTarget, pNewZStencil);"],
    ("IDirect3DTexture8", "GetLevelDesc"):  ["    return vk8s::GetLevelDesc(tex_, Level, pDesc);"],
    ("IDirect3DTexture8", "GetSurfaceLevel"):
        ["    return vk8s::GetSurfaceLevel(this, tex_, Level, ppSurfaceLevel);"],
    ("IDirect3DTexture8", "LockRect"):
        ["    return vk8s::LockTextureLevel(tex_, Level, pLockedRect, pRect, Flags);"],
    ("IDirect3DTexture8", "UnlockRect"):    ["    return vk8s::UnlockTextureLevel(tex_, Level);"],
    ("IDirect3DTexture8", "GetLevelCount"): ["    return tex_.levels;"],
    ("IDirect3DTexture8", "GetType"):       ["    return D3DRTYPE_TEXTURE;"],
    ("IDirect3DCubeTexture8", "GetType"):   ["    return D3DRTYPE_CUBETEXTURE;"],
    ("IDirect3DVolumeTexture8", "GetType"): ["    return D3DRTYPE_VOLUMETEXTURE;"],
    ("IDirect3DSurface8", "GetDesc"):       ["    return vk8s::GetSurfaceDesc(surf_, pDesc);"],
    ("IDirect3DSurface8", "LockRect"):      ["    return vk8s::LockSurface(surf_, pLockedRect, pRect, Flags);"],
    ("IDirect3DSurface8", "UnlockRect"):    ["    return vk8s::UnlockSurface(surf_);"],
    ("IDirect3DSurface8", "GetContainer"):  ["    return vk8s::GetSurfaceContainer(surf_, ppContainer);"],

    # texture stages (vulkan_d3d8_draw.cpp)
    ("IDirect3DDevice8", "SetTexture"):     ["    return vk8s::SetTexture(Stage, pTexture);"],
    ("IDirect3DDevice8", "GetTexture"):     ["    return vk8s::GetTexture(Stage, ppTexture);"],
    ("IDirect3DDevice8", "SetTextureStageState"):
        ["    return vk8s::SetTextureStageState(Stage, Type, Value);"],
    ("IDirect3DDevice8", "GetTextureStageState"):
        ["    return vk8s::GetTextureStageState(Stage, Type, pValue);"],
}

# Per-class state, declared as data members of the generated stub class.
MEMBERS = {
    "IDirect3DVertexBuffer8": ["    vk8s::BufferData buf_;"],
    "IDirect3DIndexBuffer8":  ["    vk8s::BufferData buf_;"],
    "IDirect3DTexture8":      ["    vk8s::TextureData tex_;"],
    "IDirect3DSurface8":      ["    vk8s::SurfaceData surf_;"],
}

# Release() needs side effects on the two owner objects.
RELEASE_EXTRA = {
    "IDirect3DDevice8": ["        vk8s::OnDeviceReleased();"],
    "IDirect3D8": ["        vk8s::OnD3D8Released();"],
    "IDirect3DTexture8": ["        vk8s::ReleaseTexture(tex_);"],
    "IDirect3DSurface8": ["        vk8s::ReleaseSurface(surf_);"],
}

CREATORS = {
    "CreateDevice": "VulkanIDirect3DDevice8Stub",
    "CreateTexture": "VulkanIDirect3DTexture8Stub",
    "CreateVolumeTexture": "VulkanIDirect3DVolumeTexture8Stub",
    "CreateCubeTexture": "VulkanIDirect3DCubeTexture8Stub",
    "CreateSurface": "VulkanIDirect3DSurface8Stub",
    "CreateImageSurface": "VulkanIDirect3DSurface8Stub",
    "CreateDepthStencilSurface": "VulkanIDirect3DSurface8Stub",
    "CreateRenderTarget": "VulkanIDirect3DSurface8Stub",
    "GetBackBuffer": "VulkanIDirect3DSurface8Stub",
    "GetRenderTarget": "VulkanIDirect3DSurface8Stub",
    "GetDepthStencilSurface": "VulkanIDirect3DSurface8Stub",
    "CreateAdditionalSwapChain": "VulkanIDirect3DSwapChain8Stub",
    "CreateVertexBuffer": "VulkanIDirect3DVertexBuffer8Stub",
    "CreateIndexBuffer": "VulkanIDirect3DIndexBuffer8Stub",
}

BANNER = "// AUTO-GENERATED D3D8 COM-interface stub (Vulkan-backed). Do not edit by hand.\n"

# ---- emit header ---------------------------------------------------------
H = ["""#pragma once
// AUTO-GENERATED D3D8 COM-interface stub (Vulkan-backed). Do not edit by hand.
//
// One class per D3D8 COM interface.  Each object owns a reference count and
// forwards the calls the engine depends on into vk8s:: (see
// vulkan_d3d8_support.h).  Regenerate with scripts/win64/gen_dx8stub.py.
#include "d3d8.h"
#include <cstring>

#include "vulkan_d3d8_support.h"
"""]

for name in interfaces:
    stub = "Vulkan" + name + "Stub"
    H.append(f"class {stub} final : public {name} {{")
    H.append("public:")
    H.append(f"    {stub}() = default;")
    for (mn, (ret, params, is_hr)) in flatten_methods(name):
        H.append(f"    STDMETHOD_({ret}, {mn})({params}) override;")
    H.append("")
    H.append("    // COM lifetime. The D3D8 layer hands these out as raw")
    H.append("    // interface pointers, so the count has to be real.")
    H.append("    long refs_ = 1;")
    if name in MEMBERS:
        H.append("")
        H.extend(MEMBERS[name])
    H.append("};")
    H.append("")

header = "\n".join(H)

# ---- emit cpp ------------------------------------------------------------
C = ["""// AUTO-GENERATED D3D8 COM-interface stub (Vulkan-backed). Do not edit by hand.
//
// Reference-counted COM objects whose interesting methods delegate to the
// hand-written D3D8 -> Vulkan translation layer in vulkan_d3d8_support.cpp.
// The Vulkan device itself lives in vk8_core.cpp.
#include "vulkan_d3d8_stub.h"

#include "vk8_core.h"

static inline HRESULT hr_ok() { return 0; } // D3D_OK == 0
"""]


def out_param_name(params):
    toks = re.findall(r"([A-Za-z_][A-Za-z0-9_]*\*+\s+[A-Za-z_][A-Za-z0-9_]*)", params)
    if toks:
        return toks[-1].split()[-1].replace("*", "")
    return None


for name in interfaces:
    stub = "Vulkan" + name + "Stub"
    for (mn, (ret, params, is_hr)) in flatten_methods(name):
        p = params.strip()
        if p.startswith("THIS_"):
            p = p[5:].strip()
        elif p in ("THIS", ""):
            p = "void"
        C.append(f"{ret} STDMETHODCALLTYPE {stub}::{mn}({p}) {{")

        hook = HOOKS.get((name, mn))

        if mn == "QueryInterface":
            C.append("    if (ppvObj) { *ppvObj = this; ++refs_; }")
            C.append("    return hr_ok();")
        elif mn == "AddRef":
            C.append("    return (ULONG)++refs_;")
        elif mn == "Release":
            C.append("    if (refs_ <= 0) return 0;")
            C.append("    if (--refs_ == 0) {")
            C.extend(RELEASE_EXTRA.get(name, []))
            C.append("        delete this;")
            C.append("        return 0;")
            C.append("    }")
            C.append("    return (ULONG)refs_;")
        elif hook is not None:
            # Catch a hook that returns a value from a void method (C2562).
            if ret.strip() == "void":
                for line in hook:
                    if line.strip().startswith("return ") and line.strip() != "return;":
                        raise SystemExit(
                            "hook for %s::%s returns a value but the D3D8 declaration is void"
                            % (name, mn))
            C.extend(hook)
        elif mn in CREATORS:
            cls = CREATORS[mn]
            op = out_param_name(params)
            C.append(f"    if ({op}) *{op} = new {cls}();")
            C.append("    return hr_ok();")
        elif mn == "GetDevice" and name.endswith(
                ("Texture8", "Surface8", "VertexBuffer8", "IndexBuffer8", "SwapChain8",
                 "Volume8", "VolumeTexture8", "CubeTexture8", "BaseTexture8", "Resource8")):
            C.append("    if (ppDevice) *ppDevice = nullptr;")
            C.append("    return hr_ok();")
        else:
            r = ret.strip()
            if r == "void":
                C.append("    return;")
            elif r == "HRESULT" or is_hr:
                C.append("    return hr_ok();")
            else:
                C.append(f"    return ({r})0;")
        C.append("}")
        C.append("")

cpp = "\n".join(C)

open(os.path.join(OUTDIR, "vulkan_d3d8_stub.h"), "w", encoding="utf-8").write(header)
open(os.path.join(OUTDIR, "vulkan_d3d8_stub.cpp"), "w", encoding="utf-8").write(cpp)

# ---- report --------------------------------------------------------------
COM_METHODS = ("QueryInterface", "AddRef", "Release")
real = 0
total = 0
for name in interfaces:
    for (mn, _) in flatten_methods(name):
        total += 1
        if (name, mn) in HOOKS or mn in COM_METHODS:
            real += 1

print("Interfaces parsed:", len(interfaces))
print("Total stub methods generated:", total)
print("Stub classes:", len(interfaces))
print("Methods with real behaviour:", real)
print("Methods still no-op:", total - real)
