// ---------------------------------------------------------------------------
// vulkan_d3d8_draw.cpp -- D3D8 resources, device state and draw calls.
//
// The D3D8 device keeps the state the engine sets (stream source, indices,
// FVF, transforms, render states, viewport).  A draw call resolves that state
// into a flat VK8_DrawCall -- vertex layout from the FVF, Vulkan topology from
// the primitive type, the combined world*view*projection matrix -- and hands it
// to vk8_core, which records it.  Nothing here touches Vulkan directly.
//
// Coverage: position (XYZ / XYZRHW / XYZBn), diffuse and specular colour, up to
// four texture coordinate sets and texture stages, all primitive types, indexed
// and non-indexed draws including the UP variants, viewport, depth/stencil,
// blending, alpha test and the texture stage combiner.  Not yet: lighting,
// fog, vertex blending, texture coordinate generation, programmable shaders.
// ---------------------------------------------------------------------------
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <new>
#include <vector>

#include "vulkan_d3d8_support.h"
#include "vulkan_d3d8_stub.h"

namespace vk8 { void Trace(const char* fmt, ...); }

namespace vk8s {

namespace {

// D3DTS_WORLDMATRIX(n) is 256 + n; everything below 256 is VIEW/PROJECTION/TEXTUREn.
const unsigned kTransformSlots   = 512;
const unsigned kRenderStateSlots = 256;
const unsigned kStages           = 8;      // D3D8 has 8; the backend draws with VK8_MAX_STAGES
const unsigned kStageStates      = 32;
const unsigned kLights           = 32;     // light indices the device accepts (8 can be on at once)

struct DeviceState {
    IDirect3DVertexBuffer8* stream0 = nullptr;
    UINT                    stride0 = 0;
    IDirect3DIndexBuffer8*  indices = nullptr;
    UINT                    baseVertexIndex = 0;
    DWORD                   vertexShader = 0;

    D3DMATRIX    transforms[kTransformSlots];
    DWORD        renderStates[kRenderStateSlots];
    IDirect3DBaseTexture8* textures[kStages] = {};
    DWORD        stageStates[kStages][kStageStates];
    D3DVIEWPORT8 viewport = {};             // Width 0 = whole render target
    D3DMATERIAL8 material = {};
    D3DLIGHT8    lights[kLights] = {};
    bool         lightSet[kLights] = {};
    bool         lightOn[kLights] = {};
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
    out->normalOffset = 0;
    if (fvf & D3DFVF_NORMAL) { out->normalOffset = offset; offset += 12; }
    if (fvf & D3DFVF_PSIZE)  offset += 4;

    out->diffuseOffset = -1;
    out->specularOffset = -1;
    if (fvf & D3DFVF_DIFFUSE)  { out->diffuseOffset  = (int)offset; offset += 4; }
    if (fvf & D3DFVF_SPECULAR) { out->specularOffset = (int)offset; offset += 4; }

    for (unsigned t = 0; t < VK8_MAX_TEXCOORDS; ++t) { out->texCoordOffset[t] = -1; out->texCoordSize[t] = 0; }
    const unsigned texCount = (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
    for (unsigned t = 0; t < texCount; ++t) {
        unsigned floats = 2;
        switch ((fvf >> (16 + t * 2)) & 3u) {
            case D3DFVF_TEXTUREFORMAT1: floats = 1; break;
            case D3DFVF_TEXTUREFORMAT2: floats = 2; break;
            case D3DFVF_TEXTUREFORMAT3: floats = 3; break;
            case D3DFVF_TEXTUREFORMAT4: floats = 4; break;
        }
        if (t < VK8_MAX_TEXCOORDS) { out->texCoordOffset[t] = (int)offset; out->texCoordSize[t] = floats; }
        offset += floats * 4;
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

unsigned CullMode();

DWORD RS(D3DRENDERSTATETYPE s) { return g_state.renderStates[s]; }

void FillRenderState(VK8_RenderState* r)
{
    r->cullMode         = CullMode();
    r->fillMode         = RS(D3DRS_FILLMODE);
    r->zEnable          = RS(D3DRS_ZENABLE);
    r->zWriteEnable     = RS(D3DRS_ZWRITEENABLE);
    r->zFunc            = RS(D3DRS_ZFUNC);
    r->zBias            = (int)RS(D3DRS_ZBIAS);
    r->alphaBlendEnable = RS(D3DRS_ALPHABLENDENABLE);
    r->srcBlend         = RS(D3DRS_SRCBLEND);
    r->destBlend        = RS(D3DRS_DESTBLEND);
    r->blendOp          = RS(D3DRS_BLENDOP);
    r->alphaTestEnable  = RS(D3DRS_ALPHATESTENABLE);
    r->alphaFunc        = RS(D3DRS_ALPHAFUNC);
    r->alphaRef         = RS(D3DRS_ALPHAREF);
    r->colorWriteMask   = RS(D3DRS_COLORWRITEENABLE);
    r->stencilEnable    = RS(D3DRS_STENCILENABLE);
    r->stencilFunc      = RS(D3DRS_STENCILFUNC);
    r->stencilRef       = RS(D3DRS_STENCILREF);
    r->stencilMask      = RS(D3DRS_STENCILMASK);
    r->stencilWriteMask = RS(D3DRS_STENCILWRITEMASK);
    r->stencilFail      = RS(D3DRS_STENCILFAIL);
    r->stencilZFail     = RS(D3DRS_STENCILZFAIL);
    r->stencilPass      = RS(D3DRS_STENCILPASS);
    r->textureFactor    = RS(D3DRS_TEXTUREFACTOR);
    r->specularEnable   = RS(D3DRS_SPECULARENABLE);
}

void CopyColor(float* out, const D3DCOLORVALUE& c) { out[0] = c.r; out[1] = c.g; out[2] = c.b; out[3] = c.a; }

void ColorFromDword(float* out, DWORD argb)
{
    out[0] = ((argb >> 16) & 0xFFu) / 255.0f;
    out[1] = ((argb >> 8) & 0xFFu) / 255.0f;
    out[2] = (argb & 0xFFu) / 255.0f;
    out[3] = ((argb >> 24) & 0xFFu) / 255.0f;
}

// Lights move into camera space here, once per draw, so the shader works in the
// same space D3D8 lights in.
void FillLighting(const VK8_VertexLayout& layout, VK8_Lighting* out)
{
    std::memset(out, 0, sizeof(*out));
    out->enabled = (RS(D3DRS_LIGHTING) && layout.positionType != VK8_POSITION_XYZRHW) ? 1u : 0u;
    if (!out->enabled) return;
    out->colorVertex    = RS(D3DRS_COLORVERTEX) ? 1u : 0u;
    out->diffuseSource  = RS(D3DRS_DIFFUSEMATERIALSOURCE);
    out->ambientSource  = RS(D3DRS_AMBIENTMATERIALSOURCE);
    out->specularSource = RS(D3DRS_SPECULARMATERIALSOURCE);
    out->emissiveSource = RS(D3DRS_EMISSIVEMATERIALSOURCE);
    out->localViewer    = RS(D3DRS_LOCALVIEWER) ? 1u : 0u;
    ColorFromDword(out->globalAmbient, RS(D3DRS_AMBIENT));
    const D3DMATERIAL8& m = g_state.material;
    CopyColor(out->matDiffuse, m.Diffuse);
    CopyColor(out->matAmbient, m.Ambient);
    CopyColor(out->matSpecular, m.Specular);
    CopyColor(out->matEmissive, m.Emissive);
    out->matPower = m.Power;

    const D3DMATRIX& v = g_state.transforms[D3DTS_VIEW];
    for (unsigned i = 0; i < kLights && out->lightCount < VK8_MAX_LIGHTS; ++i) {
        if (!g_state.lightOn[i]) continue;
        const D3DLIGHT8& l = g_state.lights[i];
        VK8_Light& o = out->lights[out->lightCount++];
        o.type = (unsigned)l.Type;
        CopyColor(o.diffuse, l.Diffuse);
        CopyColor(o.specular, l.Specular);
        CopyColor(o.ambient, l.Ambient);
        const float px = l.Position.x, py = l.Position.y, pz = l.Position.z;
        o.position[0] = px * v._11 + py * v._21 + pz * v._31 + v._41;
        o.position[1] = px * v._12 + py * v._22 + pz * v._32 + v._42;
        o.position[2] = px * v._13 + py * v._23 + pz * v._33 + v._43;
        const float dx = l.Direction.x, dy = l.Direction.y, dz = l.Direction.z;
        o.direction[0] = dx * v._11 + dy * v._21 + dz * v._31;
        o.direction[1] = dx * v._12 + dy * v._22 + dz * v._32;
        o.direction[2] = dx * v._13 + dy * v._23 + dz * v._33;
        o.range = l.Range;
        o.falloff = l.Falloff;
        o.attenuation[0] = l.Attenuation0;
        o.attenuation[1] = l.Attenuation1;
        o.attenuation[2] = l.Attenuation2;
        o.theta = l.Theta;
        o.phi = l.Phi;
    }
}

void FillStages(VK8_TextureStage* stages)
{
    for (unsigned s = 0; s < VK8_MAX_STAGES; ++s) {
        const DWORD* t = g_state.stageStates[s];
        VK8_TextureStage& o = stages[s];
        o.texture       = VulkanHandle(g_state.textures[s]);
        o.colorOp       = t[D3DTSS_COLOROP];
        o.colorArg0     = t[D3DTSS_COLORARG0];
        o.colorArg1     = t[D3DTSS_COLORARG1];
        o.colorArg2     = t[D3DTSS_COLORARG2];
        o.alphaOp       = t[D3DTSS_ALPHAOP];
        o.alphaArg0     = t[D3DTSS_ALPHAARG0];
        o.alphaArg1     = t[D3DTSS_ALPHAARG1];
        o.alphaArg2     = t[D3DTSS_ALPHAARG2];
        o.resultArg     = t[D3DTSS_RESULTARG];
        o.texCoordIndex = t[D3DTSS_TEXCOORDINDEX] & 0xFFFFu;
        o.texCoordGen   = (t[D3DTSS_TEXCOORDINDEX] >> 16) & 0xFFFFu;   // D3DTSS_TCI_* (1..3)
        o.transformFlags = t[D3DTSS_TEXTURETRANSFORMFLAGS];
        if (o.transformFlags & 0xFFu) {
            std::memcpy(o.transform, &g_state.transforms[D3DTS_TEXTURE0 + s], sizeof(o.transform));
        }
        o.addressU      = t[D3DTSS_ADDRESSU];
        o.addressV      = t[D3DTSS_ADDRESSV];
        o.magFilter     = t[D3DTSS_MAGFILTER];
        o.minFilter     = t[D3DTSS_MINFILTER];
        o.mipFilter     = t[D3DTSS_MIPFILTER];
        o.maxAnisotropy = t[D3DTSS_MAXANISOTROPY];
        o.maxMipLevel   = t[D3DTSS_MAXMIPLEVEL];
        float bias;
        std::memcpy(&bias, &t[D3DTSS_MIPMAPLODBIAS], sizeof(bias));
        o.mipLodBias    = bias;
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
    if (!LayoutFromFVF(g_state.vertexShader, stride, &call->layout) ||
        !Topology(type, primitiveCount, &call->topology, elementCount)) {
        static unsigned s_reported = 0;
        if (s_reported < 32) {
            ++s_reported;
            vk8::Trace("d3d8: draw rejected: FVF/shader %08lx stride %u primitive type %u",
                       (unsigned long)g_state.vertexShader, (unsigned)stride, (unsigned)type);
        }
        return false;
    }
    FillRenderState(&call->state);
    FillStages(call->stages);
    FillLighting(call->layout, &call->lighting);

    const D3DMATRIX wv  = Multiply(g_state.transforms[D3DTS_WORLDMATRIX(0)], g_state.transforms[D3DTS_VIEW]);
    const D3DMATRIX wvp = Multiply(wv, g_state.transforms[D3DTS_PROJECTION]);
    std::memcpy(call->wvp, &wvp, sizeof(call->wvp));
    std::memcpy(call->worldView, &wv, sizeof(call->worldView));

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
    // So do draws aimed at a render target other than the back buffer.
    if (!VK8_IsReady() || !DrawingToBackBuffer()) return D3D_OK;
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
    g_state.renderStates[D3DRS_FILLMODE]  = D3DFILL_SOLID;
    g_state.renderStates[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD;
    g_state.renderStates[D3DRS_BLENDOP]   = D3DBLENDOP_ADD;
    g_state.renderStates[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
    g_state.renderStates[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
    g_state.renderStates[D3DRS_STENCILFAIL] = D3DSTENCILOP_KEEP;
    g_state.renderStates[D3DRS_STENCILZFAIL] = D3DSTENCILOP_KEEP;
    g_state.renderStates[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
    g_state.renderStates[D3DRS_STENCILMASK] = 0xFFFFFFFFu;
    g_state.renderStates[D3DRS_STENCILWRITEMASK] = 0xFFFFFFFFu;
    g_state.renderStates[D3DRS_TEXTUREFACTOR] = 0xFFFFFFFFu;
    g_state.renderStates[D3DRS_COLORVERTEX] = TRUE;
    g_state.renderStates[D3DRS_LOCALVIEWER] = TRUE;
    g_state.renderStates[D3DRS_DIFFUSEMATERIALSOURCE]  = D3DMCS_COLOR1;
    g_state.renderStates[D3DRS_SPECULARMATERIALSOURCE] = D3DMCS_COLOR2;
    g_state.renderStates[D3DRS_AMBIENTMATERIALSOURCE]  = D3DMCS_MATERIAL;
    g_state.renderStates[D3DRS_EMISSIVEMATERIALSOURCE] = D3DMCS_MATERIAL;
    std::memset(&g_state.material, 0, sizeof(g_state.material));
    std::memset(g_state.lights, 0, sizeof(g_state.lights));
    for (unsigned i = 0; i < kLights; ++i) { g_state.lightSet[i] = false; g_state.lightOn[i] = false; }
    for (unsigned s = 0; s < kStages; ++s) {
        DWORD* t = g_state.stageStates[s];
        std::memset(t, 0, sizeof(g_state.stageStates[s]));
        t[D3DTSS_COLOROP]   = s == 0 ? D3DTOP_MODULATE : D3DTOP_DISABLE;
        t[D3DTSS_COLORARG1] = D3DTA_TEXTURE;
        t[D3DTSS_COLORARG2] = D3DTA_CURRENT;
        t[D3DTSS_ALPHAOP]   = s == 0 ? D3DTOP_SELECTARG1 : D3DTOP_DISABLE;
        t[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
        t[D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
        t[D3DTSS_COLORARG0] = D3DTA_CURRENT;
        t[D3DTSS_ALPHAARG0] = D3DTA_CURRENT;
        t[D3DTSS_RESULTARG] = D3DTA_CURRENT;
        t[D3DTSS_TEXCOORDINDEX] = s;
        t[D3DTSS_ADDRESSU]  = D3DTADDRESS_WRAP;
        t[D3DTSS_ADDRESSV]  = D3DTADDRESS_WRAP;
        t[D3DTSS_ADDRESSW]  = D3DTADDRESS_WRAP;
        t[D3DTSS_MAGFILTER] = D3DTEXF_POINT;
        t[D3DTSS_MINFILTER] = D3DTEXF_POINT;
        t[D3DTSS_MIPFILTER] = D3DTEXF_NONE;
        t[D3DTSS_MAXANISOTROPY] = 1;
    }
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
    for (unsigned s = 0; s < kStages; ++s) {
        if (g_state.textures[s]) { g_state.textures[s]->Release(); g_state.textures[s] = nullptr; }
    }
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

// --- lighting -----------------------------------------------------------------
HRESULT SetMaterial(const D3DMATERIAL8* material)
{
    EnsureState();
    if (!material) return D3DERR_INVALIDCALL;
    g_state.material = *material;
    return D3D_OK;
}

HRESULT GetMaterial(D3DMATERIAL8* material)
{
    EnsureState();
    if (!material) return D3DERR_INVALIDCALL;
    *material = g_state.material;
    return D3D_OK;
}

HRESULT SetLight(DWORD index, const D3DLIGHT8* light)
{
    EnsureState();
    if (!light || index >= kLights) return D3DERR_INVALIDCALL;
    g_state.lights[index] = *light;
    g_state.lightSet[index] = true;
    return D3D_OK;
}

HRESULT GetLight(DWORD index, D3DLIGHT8* light)
{
    EnsureState();
    if (!light || index >= kLights || !g_state.lightSet[index]) return D3DERR_INVALIDCALL;
    *light = g_state.lights[index];
    return D3D_OK;
}

HRESULT LightEnable(DWORD index, BOOL enable)
{
    EnsureState();
    if (index >= kLights) return D3DERR_INVALIDCALL;
    if (enable && !g_state.lightSet[index]) {
        // D3D8: enabling a light that was never set enables a default white directional light.
        D3DLIGHT8 l = {};
        l.Type = D3DLIGHT_DIRECTIONAL;
        l.Diffuse.r = l.Diffuse.g = l.Diffuse.b = 1.0f;
        l.Direction.z = 1.0f;
        g_state.lights[index] = l;
        g_state.lightSet[index] = true;
    }
    g_state.lightOn[index] = enable != FALSE;
    return D3D_OK;
}

HRESULT GetLightEnable(DWORD index, BOOL* enable)
{
    EnsureState();
    if (!enable || index >= kLights) return D3DERR_INVALIDCALL;
    *enable = g_state.lightOn[index] ? TRUE : FALSE;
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
    EnsureState();
    if (!DrawingToBackBuffer()) return D3D_OK;
    // D3D8 clears the viewport (or the given rectangles, clipped to it); only a
    // viewport covering the whole target is a whole-target clear.
    VK8_DisplayInfo disp = {};
    VK8_GetDisplayInfo(&disp);
    const D3DVIEWPORT8& vp = g_state.viewport;
    const bool fullViewport = vp.Width == 0 || vp.Height == 0 ||
                              (vp.X == 0 && vp.Y == 0 && vp.Width >= disp.width && vp.Height >= disp.height);
    const LONG vx0 = (LONG)vp.X, vy0 = (LONG)vp.Y;
    const LONG vx1 = vp.Width ? (LONG)(vp.X + vp.Width) : (LONG)disp.width;
    const LONG vy1 = vp.Height ? (LONG)(vp.Y + vp.Height) : (LONG)disp.height;

    std::vector<VK8_Rect> clipped;
    if (count && rects) {
        for (DWORD i = 0; i < count; ++i) {
            const LONG x0 = std::max(rects[i].x1, vx0), y0 = std::max(rects[i].y1, vy0);
            const LONG x1 = std::min(rects[i].x2, vx1), y1 = std::min(rects[i].y2, vy1);
            if (x1 > x0 && y1 > y0) clipped.push_back({ (int)x0, (int)y0, (unsigned)(x1 - x0), (unsigned)(y1 - y0) });
        }
        if (clipped.empty()) return D3D_OK;
    } else if (!fullViewport) {
        clipped.push_back({ (int)vx0, (int)vy0, (unsigned)(vx1 - vx0), (unsigned)(vy1 - vy0) });
    }
    VK8_Clear(flags & 7u, color, z, stencil, clipped.empty() ? nullptr : clipped.data(), (unsigned)clipped.size());
    return D3D_OK;
}

// ---------------------------------------------------------------------------
// texture stages
// ---------------------------------------------------------------------------
HRESULT SetTexture(DWORD stage, IDirect3DBaseTexture8* texture)
{
    EnsureState();
    if (stage >= kStages) return D3DERR_INVALIDCALL;
    // D3D8 holds a reference on bound textures.
    if (texture) texture->AddRef();
    if (g_state.textures[stage]) g_state.textures[stage]->Release();
    g_state.textures[stage] = texture;
    return D3D_OK;
}

HRESULT GetTexture(DWORD stage, IDirect3DBaseTexture8** texture)
{
    EnsureState();
    if (!texture || stage >= kStages) return D3DERR_INVALIDCALL;
    *texture = g_state.textures[stage];
    if (*texture) (*texture)->AddRef();
    return D3D_OK;
}

HRESULT SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value)
{
    EnsureState();
    if (stage >= kStages || (unsigned)type >= kStageStates) return D3DERR_INVALIDCALL;
    g_state.stageStates[stage][type] = value;
    return D3D_OK;
}

HRESULT GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value)
{
    EnsureState();
    if (!value || stage >= kStages || (unsigned)type >= kStageStates) return D3DERR_INVALIDCALL;
    *value = g_state.stageStates[stage][type];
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
