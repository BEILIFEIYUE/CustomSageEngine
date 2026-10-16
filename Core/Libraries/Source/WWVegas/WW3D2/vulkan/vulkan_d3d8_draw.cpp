// ---------------------------------------------------------------------------
// vulkan_d3d8_draw.cpp -- D3D8 resources, device state and draw calls.
//
// The D3D8 device keeps the state the engine sets (stream source, indices,
// FVF, transforms, render states, viewport).  A draw call resolves that state
// into a flat VK8_DrawCall -- vertex layout from the FVF, Vulkan topology from
// the primitive type, the combined world*view*projection matrix -- and hands it
// to vk8_core, which records it.  Nothing here touches Vulkan directly.
//
// Coverage (M1): position (XYZ / XYZRHW / XYZBn) and diffuse colour, all
// primitive types, indexed and non-indexed draws including the UP variants,
// cull mode, viewport.  Textures, lighting, blending and depth come next.
// ---------------------------------------------------------------------------
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <new>

#include "vulkan_d3d8_support.h"
#include "vulkan_d3d8_stub.h"

namespace vk8s {

namespace {

// D3DTS_WORLDMATRIX(n) is 256 + n; everything below 256 is VIEW/PROJECTION/TEXTUREn.
const unsigned kTransformSlots   = 512;
const unsigned kRenderStateSlots = 256;

struct DeviceState {
    IDirect3DVertexBuffer8* stream0 = nullptr;
    UINT                    stride0 = 0;
    IDirect3DIndexBuffer8*  indices = nullptr;
    UINT                    baseVertexIndex = 0;
    DWORD                   vertexShader = 0;

    D3DMATRIX    transforms[kTransformSlots];
    DWORD        renderStates[kRenderStateSlots];
    D3DVIEWPORT8 viewport = {};             // Width 0 = whole render target
};

DeviceState g_state;
bool        g_stateInitialised = false;

void SetIdentity(D3DMATRIX& m)
{
    std::memset(&m, 0, sizeof(m));
    m._11 = m._22 = m._33 = m._44 = 1.0f;
}

// Row-major, row-vector convention (the D3D one): out = a * b.
D3DMATRIX Multiply(const D3DMATRIX& a, const D3DMATRIX& b)
{
    D3DMATRIX r;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j]
                      + a.m[i][2] * b.m[2][j] + a.m[i][3] * b.m[3][j];
        }
    }
    return r;
}

void EnsureState()
{
    if (!g_stateInitialised) ResetDeviceState();
}

BufferData* DataOf(IDirect3DVertexBuffer8* vb)
{
    // Every vertex buffer the engine can hold came from CreateVertexBuffer below.
    return vb ? &static_cast<VulkanIDirect3DVertexBuffer8Stub*>(vb)->buf_ : nullptr;
}

BufferData* DataOf(IDirect3DIndexBuffer8* ib)
{
    return ib ? &static_cast<VulkanIDirect3DIndexBuffer8Stub*>(ib)->buf_ : nullptr;
}

// --- FVF ------------------------------------------------------------------
// Returns false for vertex formats the backend cannot draw yet (no position,
// or a programmable vertex shader handle).
bool LayoutFromFVF(DWORD fvf, UINT stride, VK8_VertexLayout* out)
{
    if (fvf & D3DFVF_RESERVED0) return false;   // a CreateVertexShader handle, not an FVF

    unsigned offset = 0;
    switch (fvf & D3DFVF_POSITION_MASK) {
        case D3DFVF_XYZ:    out->positionType = VK8_POSITION_XYZ;    offset = 12; break;
        case D3DFVF_XYZRHW: out->positionType = VK8_POSITION_XYZRHW; offset = 16; break;
        // Blend weights follow the position; they are skipped (no vertex blending yet).
        case D3DFVF_XYZB1:  out->positionType = VK8_POSITION_XYZ;    offset = 16; break;
        case D3DFVF_XYZB2:  out->positionType = VK8_POSITION_XYZ;    offset = 20; break;
        case D3DFVF_XYZB3:  out->positionType = VK8_POSITION_XYZ;    offset = 24; break;
        case D3DFVF_XYZB4:  out->positionType = VK8_POSITION_XYZ;    offset = 28; break;
        case D3DFVF_XYZB5:  out->positionType = VK8_POSITION_XYZ;    offset = 32; break;
        default: return false;
    }
    if (fvf & D3DFVF_NORMAL) offset += 12;
    if (fvf & D3DFVF_PSIZE)  offset += 4;

    out->diffuseOffset = -1;
    if (fvf & D3DFVF_DIFFUSE) { out->diffuseOffset = (int)offset; offset += 4; }
    if (fvf & D3DFVF_SPECULAR) offset += 4;

    const unsigned texCount = (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
    for (unsigned t = 0; t < texCount; ++t) {
        switch ((fvf >> (16 + t * 2)) & 3u) {
            case D3DFVF_TEXTUREFORMAT1: offset += 4;  break;
            case D3DFVF_TEXTUREFORMAT2: offset += 8;  break;
            case D3DFVF_TEXTUREFORMAT3: offset += 12; break;
            case D3DFVF_TEXTUREFORMAT4: offset += 16; break;
        }
    }

    // The stream stride wins (D3D8 lets it exceed the FVF size); 0 means "use the FVF".
    out->stride = stride ? stride : offset;
    return out->stride >= offset;
}

// --- primitives -----------------------------------------------------------
bool Topology(D3DPRIMITIVETYPE type, UINT primitiveCount, unsigned* topology, unsigned* elementCount)
{
    switch (type) {
        case D3DPT_POINTLIST:     *topology = VK8_TOPOLOGY_POINT_LIST;     *elementCount = primitiveCount;     return true;
        case D3DPT_LINELIST:      *topology = VK8_TOPOLOGY_LINE_LIST;      *elementCount = primitiveCount * 2; return true;
        case D3DPT_LINESTRIP:     *topology = VK8_TOPOLOGY_LINE_STRIP;     *elementCount = primitiveCount + 1; return true;
        case D3DPT_TRIANGLELIST:  *topology = VK8_TOPOLOGY_TRIANGLE_LIST;  *elementCount = primitiveCount * 3; return true;
        case D3DPT_TRIANGLESTRIP: *topology = VK8_TOPOLOGY_TRIANGLE_STRIP; *elementCount = primitiveCount + 2; return true;
        case D3DPT_TRIANGLEFAN:   *topology = VK8_TOPOLOGY_TRIANGLE_FAN;   *elementCount = primitiveCount + 2; return true;
        default: return false;
    }
}

unsigned CullMode()
{
    switch (g_state.renderStates[D3DRS_CULLMODE]) {
        case D3DCULL_NONE: return VK8_CULL_NONE;
        case D3DCULL_CW:   return VK8_CULL_CW;
        case D3DCULL_CCW:
        default:           return VK8_CULL_CCW;
    }
}

// Fills everything that does not depend on the vertex/index data.
bool PrepareCall(D3DPRIMITIVETYPE type, UINT primitiveCount, UINT stride,
                 VK8_DrawCall* call, unsigned* elementCount)
{
    EnsureState();
    if (primitiveCount == 0) return false;

    std::memset(call, 0, sizeof(*call));
    if (!LayoutFromFVF(g_state.vertexShader, stride, &call->layout)) return false;
    if (!Topology(type, primitiveCount, &call->topology, elementCount)) return false;
    call->cullMode = CullMode();

    const D3DMATRIX wvp = Multiply(Multiply(g_state.transforms[D3DTS_WORLDMATRIX(0)],
                                            g_state.transforms[D3DTS_VIEW]),
                                   g_state.transforms[D3DTS_PROJECTION]);
    std::memcpy(call->wvp, &wvp, sizeof(call->wvp));

    call->viewport.x      = g_state.viewport.X;
    call->viewport.y      = g_state.viewport.Y;
    call->viewport.width  = g_state.viewport.Width;
    call->viewport.height = g_state.viewport.Height;
    call->viewport.minZ   = g_state.viewport.MinZ;
    call->viewport.maxZ   = g_state.viewport.MaxZ;
    return true;
}

// Lowest and highest index value actually used, so exactly the vertices the
// draw touches are uploaded - and an out-of-range index can never make the GPU
// read outside the data that was copied.
void IndexRange(const void* indices, unsigned count, unsigned indexSize, unsigned* lo, unsigned* hi)
{
    unsigned mn = 0xFFFFFFFFu, mx = 0;
    if (indexSize == 2) {
        const WORD* p = static_cast<const WORD*>(indices);
        for (unsigned i = 0; i < count; ++i) { mn = std::min<unsigned>(mn, p[i]); mx = std::max<unsigned>(mx, p[i]); }
    } else {
        const DWORD* p = static_cast<const DWORD*>(indices);
        for (unsigned i = 0; i < count; ++i) { mn = std::min<unsigned>(mn, p[i]); mx = std::max<unsigned>(mx, p[i]); }
    }
    *lo = mn;
    *hi = mx;
}

HRESULT Submit(const VK8_DrawCall& call)
{
    // A device without Vulkan (headless) accepts and drops draws, like Present.
    if (!VK8_IsReady()) return D3D_OK;
    VK8_DrawPrimitives(&call);
    return D3D_OK;
}

// Indexed draw over vertex data that starts at `vertexBase` (stream data with
// the stream's base offset already applied).
HRESULT DrawIndexedFrom(VK8_DrawCall& call, unsigned elementCount,
                        const unsigned char* vertexBase, size_t vertexBytesAvailable,
                        const void* indices, unsigned indexSize)
{
    unsigned lo = 0, hi = 0;
    IndexRange(indices, elementCount, indexSize, &lo, &hi);

    const size_t stride = call.layout.stride;
    const size_t first  = (size_t)lo * stride;
    const size_t last   = ((size_t)hi + 1) * stride;
    if (last > vertexBytesAvailable) return D3DERR_INVALIDCALL;   // index points past the buffer

    call.vertices    = vertexBase + first;
    call.vertexCount = hi - lo + 1;
    call.indices     = indices;
    call.indexCount  = elementCount;
    call.indexSize   = indexSize;
    call.baseVertex  = -(int)lo;
    return Submit(call);
}

} // namespace

// ---------------------------------------------------------------------------
// resources
// ---------------------------------------------------------------------------
HRESULT CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer8** out)
{
    if (!out) return D3DERR_INVALIDCALL;
    *out = nullptr;
    if (length == 0) return D3DERR_INVALIDCALL;

    VulkanIDirect3DVertexBuffer8Stub* vb = new (std::nothrow) VulkanIDirect3DVertexBuffer8Stub();
    if (!vb) return E_OUTOFMEMORY;
    try {
        vb->buf_.bytes.assign(length, 0);
    } catch (...) {
        delete vb;
        return E_OUTOFMEMORY;
    }
    vb->buf_.usage = usage;
    vb->buf_.fvf   = fvf;
    vb->buf_.pool  = pool;
    *out = vb;
    return D3D_OK;
}

HRESULT CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer8** out)
{
    if (!out) return D3DERR_INVALIDCALL;
    *out = nullptr;
    if (length == 0 || (format != D3DFMT_INDEX16 && format != D3DFMT_INDEX32)) return D3DERR_INVALIDCALL;

    VulkanIDirect3DIndexBuffer8Stub* ib = new (std::nothrow) VulkanIDirect3DIndexBuffer8Stub();
    if (!ib) return E_OUTOFMEMORY;
    try {
        ib->buf_.bytes.assign(length, 0);
    } catch (...) {
        delete ib;
        return E_OUTOFMEMORY;
    }
    ib->buf_.usage  = usage;
    ib->buf_.format = format;
    ib->buf_.pool   = pool;
    *out = ib;
    return D3D_OK;
}

HRESULT LockBuffer(BufferData& buffer, UINT offset, UINT size, BYTE** out, DWORD flags)
{
    (void)flags;   // DISCARD / NOOVERWRITE need nothing: draws copy at draw time
    if (!out) return D3DERR_INVALIDCALL;
    *out = nullptr;
    // D3D8: a size of 0 locks everything from the offset to the end.
    if (offset > buffer.bytes.size()) return D3DERR_INVALIDCALL;
    if (size != 0 && (size_t)offset + size > buffer.bytes.size()) return D3DERR_INVALIDCALL;
    *out = buffer.bytes.data() + offset;
    return D3D_OK;
}

HRESULT FillVertexBufferDesc(const BufferData& buffer, D3DVERTEXBUFFER_DESC* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    out->Format = D3DFMT_VERTEXDATA;
    out->Type   = D3DRTYPE_VERTEXBUFFER;
    out->Usage  = buffer.usage;
    out->Pool   = buffer.pool;
    out->Size   = (UINT)buffer.bytes.size();
    out->FVF    = buffer.fvf;
    return D3D_OK;
}

HRESULT FillIndexBufferDesc(const BufferData& buffer, D3DINDEXBUFFER_DESC* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    out->Format = buffer.format;
    out->Type   = D3DRTYPE_INDEXBUFFER;
    out->Usage  = buffer.usage;
    out->Pool   = buffer.pool;
    out->Size   = (UINT)buffer.bytes.size();
    return D3D_OK;
}

// ---------------------------------------------------------------------------
// device state
// ---------------------------------------------------------------------------
void ResetDeviceState()
{
    ReleaseDeviceState();
    for (unsigned i = 0; i < kTransformSlots; ++i) SetIdentity(g_state.transforms[i]);
    std::memset(g_state.renderStates, 0, sizeof(g_state.renderStates));
    // The D3D8 defaults the backend currently honours.
    g_state.renderStates[D3DRS_CULLMODE] = D3DCULL_CCW;
    g_state.renderStates[D3DRS_LIGHTING] = TRUE;
    g_state.renderStates[D3DRS_ZENABLE]  = D3DZB_TRUE;
    g_state.renderStates[D3DRS_ZWRITEENABLE] = TRUE;
    g_state.renderStates[D3DRS_ZFUNC]    = D3DCMP_LESSEQUAL;
    g_state.renderStates[D3DRS_SRCBLEND] = D3DBLEND_ONE;
    g_state.renderStates[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
    g_state.renderStates[D3DRS_COLORWRITEENABLE] = 0x0000000Fu;
    g_state.vertexShader = 0;
    std::memset(&g_state.viewport, 0, sizeof(g_state.viewport));
    g_state.viewport.MaxZ = 1.0f;
    g_stateInitialised = true;
}

void ReleaseDeviceState()
{
    // D3D8 holds a reference on the bound stream source and index buffer.
    if (g_state.stream0) { g_state.stream0->Release(); g_state.stream0 = nullptr; }
    if (g_state.indices) { g_state.indices->Release(); g_state.indices = nullptr; }
    g_state.stride0 = 0;
    g_state.baseVertexIndex = 0;
}

HRESULT SetStreamSource(UINT stream, IDirect3DVertexBuffer8* vb, UINT stride)
{
    EnsureState();
    if (stream != 0) return D3D_OK;   // only stream 0 is used by FVF rendering
    if (vb) vb->AddRef();
    if (g_state.stream0) g_state.stream0->Release();
    g_state.stream0 = vb;
    g_state.stride0 = vb ? stride : 0;
    return D3D_OK;
}

HRESULT GetStreamSource(UINT stream, IDirect3DVertexBuffer8** vb, UINT* stride)
{
    EnsureState();
    if (!vb || !stride) return D3DERR_INVALIDCALL;
    *vb = stream == 0 ? g_state.stream0 : nullptr;
    *stride = stream == 0 ? g_state.stride0 : 0;
    if (*vb) (*vb)->AddRef();
    return D3D_OK;
}

HRESULT SetIndices(IDirect3DIndexBuffer8* ib, UINT baseVertexIndex)
{
    EnsureState();
    if (ib) ib->AddRef();
    if (g_state.indices) g_state.indices->Release();
    g_state.indices = ib;
    g_state.baseVertexIndex = baseVertexIndex;
    return D3D_OK;
}

HRESULT GetIndices(IDirect3DIndexBuffer8** ib, UINT* baseVertexIndex)
{
    EnsureState();
    if (!ib || !baseVertexIndex) return D3DERR_INVALIDCALL;
    *ib = g_state.indices;
    *baseVertexIndex = g_state.baseVertexIndex;
    if (*ib) (*ib)->AddRef();
    return D3D_OK;
}

HRESULT SetVertexShader(DWORD handle)
{
    EnsureState();
    g_state.vertexShader = handle;
    return D3D_OK;
}

HRESULT GetVertexShader(DWORD* handle)
{
    EnsureState();
    if (!handle) return D3DERR_INVALIDCALL;
    *handle = g_state.vertexShader;
    return D3D_OK;
}

HRESULT SetTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m)
{
    EnsureState();
    if (!m || (unsigned)state >= kTransformSlots) return D3DERR_INVALIDCALL;
    g_state.transforms[state] = *m;
    return D3D_OK;
}

HRESULT GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX* m)
{
    EnsureState();
    if (!m || (unsigned)state >= kTransformSlots) return D3DERR_INVALIDCALL;
    *m = g_state.transforms[state];
    return D3D_OK;
}

HRESULT MultiplyTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m)
{
    EnsureState();
    if (!m || (unsigned)state >= kTransformSlots) return D3DERR_INVALIDCALL;
    // D3D8: the new matrix is m * current.
    g_state.transforms[state] = Multiply(*m, g_state.transforms[state]);
    return D3D_OK;
}

HRESULT SetRenderState(D3DRENDERSTATETYPE state, DWORD value)
{
    EnsureState();
    if ((unsigned)state >= kRenderStateSlots) return D3DERR_INVALIDCALL;
    g_state.renderStates[state] = value;
    return D3D_OK;
}

HRESULT GetRenderState(D3DRENDERSTATETYPE state, DWORD* value)
{
    EnsureState();
    if (!value || (unsigned)state >= kRenderStateSlots) return D3DERR_INVALIDCALL;
    *value = g_state.renderStates[state];
    return D3D_OK;
}

HRESULT SetViewport(const D3DVIEWPORT8* vp)
{
    EnsureState();
    if (!vp) return D3DERR_INVALIDCALL;
    g_state.viewport = *vp;
    return D3D_OK;
}

HRESULT GetViewport(D3DVIEWPORT8* vp)
{
    EnsureState();
    if (!vp) return D3DERR_INVALIDCALL;
    *vp = g_state.viewport;
    if (vp->Width == 0 || vp->Height == 0) {
        // Never set: report the whole render target, as D3D8 does after CreateDevice.
        VK8_DisplayInfo disp = {};
        if (VK8_GetDisplayInfo(&disp)) {
            vp->X = 0; vp->Y = 0;
            vp->Width = disp.width; vp->Height = disp.height;
            vp->MinZ = 0.0f; vp->MaxZ = 1.0f;
        }
    }
    return D3D_OK;
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------
HRESULT Clear(DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
    (void)count; (void)rects; (void)z; (void)stencil;
    // Rectangle lists, depth and stencil clears arrive with the depth buffer.
    if (flags & D3DCLEAR_TARGET) VK8_Clear(color);
    return D3D_OK;
}

HRESULT DrawPrimitive(D3DPRIMITIVETYPE type, UINT startVertex, UINT primitiveCount)
{
    VK8_DrawCall call;
    unsigned count = 0;
    if (!PrepareCall(type, primitiveCount, g_state.stride0, &call, &count)) return D3D_OK;

    BufferData* vb = DataOf(g_state.stream0);
    if (!vb) return D3DERR_INVALIDCALL;

    const size_t first = (size_t)startVertex * call.layout.stride;
    const size_t bytes = (size_t)count * call.layout.stride;
    if (first + bytes > vb->bytes.size()) return D3DERR_INVALIDCALL;

    call.vertices    = vb->bytes.data() + first;
    call.vertexCount = count;
    return Submit(call);
}

HRESULT DrawIndexedPrimitive(D3DPRIMITIVETYPE type, UINT minIndex, UINT numVertices,
                             UINT startIndex, UINT primitiveCount)
{
    (void)minIndex; (void)numVertices;   // the real range is read from the indices
    VK8_DrawCall call;
    unsigned count = 0;
    if (!PrepareCall(type, primitiveCount, g_state.stride0, &call, &count)) return D3D_OK;

    BufferData* vb = DataOf(g_state.stream0);
    BufferData* ib = DataOf(g_state.indices);
    if (!vb || !ib) return D3DERR_INVALIDCALL;

    const unsigned indexSize = ib->format == D3DFMT_INDEX32 ? 4u : 2u;
    const size_t   ifirst    = (size_t)startIndex * indexSize;
    if (ifirst + (size_t)count * indexSize > ib->bytes.size()) return D3DERR_INVALIDCALL;

    const size_t vfirst = (size_t)g_state.baseVertexIndex * call.layout.stride;
    if (vfirst > vb->bytes.size()) return D3DERR_INVALIDCALL;

    return DrawIndexedFrom(call, count, vb->bytes.data() + vfirst, vb->bytes.size() - vfirst,
                           ib->bytes.data() + ifirst, indexSize);
}

HRESULT DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT primitiveCount, const void* vertices, UINT stride)
{
    // D3D8 resets stream 0 after a UP draw, so do that whatever happens.
    SetStreamSource(0, nullptr, 0);

    VK8_DrawCall call;
    unsigned count = 0;
    if (!vertices || !stride) return D3DERR_INVALIDCALL;
    if (!PrepareCall(type, primitiveCount, stride, &call, &count)) return D3D_OK;

    call.vertices    = vertices;
    call.vertexCount = count;
    return Submit(call);
}

HRESULT DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minVertexIndex, UINT numVertices,
                               UINT primitiveCount, const void* indices, D3DFORMAT indexFormat,
                               const void* vertices, UINT stride)
{
    // D3D8 resets stream 0 and the indices after a UP draw.
    SetStreamSource(0, nullptr, 0);
    SetIndices(nullptr, 0);

    VK8_DrawCall call;
    unsigned count = 0;
    if (!indices || !vertices || !stride) return D3DERR_INVALIDCALL;
    if (indexFormat != D3DFMT_INDEX16 && indexFormat != D3DFMT_INDEX32) return D3DERR_INVALIDCALL;
    if (!PrepareCall(type, primitiveCount, stride, &call, &count)) return D3D_OK;

    // Only the caller knows how much vertex data there is: trust the declared range.
    const size_t available = ((size_t)minVertexIndex + numVertices) * stride;
    return DrawIndexedFrom(call, count, static_cast<const unsigned char*>(vertices), available,
                           indices, indexFormat == D3DFMT_INDEX32 ? 4u : 2u);
}

} // namespace vk8s
