// ---------------------------------------------------------------------------
// gfx_draw.cpp -- buffers, device state and draw calls (see gfx.h).
//
// The device keeps the state the engine sets (stream source, indices,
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

#include "gfx_support.h"
#include "gfx.h"

namespace vk8 { void Trace(const char* fmt, ...); }

namespace vk8s {

namespace {

// GFXTS_WORLDMATRIX(n) is 256 + n; everything below 256 is VIEW/PROJECTION/TEXTUREn.
const unsigned kTransformSlots   = 512;
const unsigned kRenderStateSlots = 256;
const unsigned kStages           = 8;      // D3D8 has 8; the backend draws with VK8_MAX_STAGES
const unsigned kStageStates      = 32;
const unsigned kLights           = 32;     // light indices the device accepts (8 can be on at once)

struct DeviceState {
    GfxVertexBuffer* stream0 = nullptr;
    UINT                    stride0 = 0;
    GfxIndexBuffer*  indices = nullptr;
    UINT                    baseVertexIndex = 0;
    DWORD                   vertexShader = 0;

    GFXMATRIX    transforms[kTransformSlots];
    DWORD        renderStates[kRenderStateSlots];
    GfxBaseTexture* textures[kStages] = {};
    DWORD        stageStates[kStages][kStageStates];
    GFXVIEWPORT viewport = {};             // Width 0 = whole render target
    GFXMATERIAL material = {};
    GFXLIGHT    lights[kLights] = {};
    bool         lightSet[kLights] = {};
    bool         lightOn[kLights] = {};
    UINT         blendMatrixCount = 0;     // GFXTS_WORLDMATRIX(0..n-1) used by indexed vertex blending
    // Temporal AA motion (engine extension): the previous frame's world matrix of
    // the object being drawn, and the previous blend matrices of a skin.  Setting
    // the world matrix / a blend matrix forgets them.
    bool         prevWorldSet = false;
    GFXMATRIX    prevWorld;
    UINT         prevBlendCount = 0;
    GFXMATRIX    prevBlend[256];
};

DeviceState g_state;
bool        g_stateInitialised = false;

void SetIdentity(GFXMATRIX& m)
{
    std::memset(&m, 0, sizeof(m));
    m._11 = m._22 = m._33 = m._44 = 1.0f;
}

// Row-major, row-vector convention (the D3D one): out = a * b.
GFXMATRIX Multiply(const GFXMATRIX& a, const GFXMATRIX& b)
{
    GFXMATRIX r;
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

BufferData* DataOf(GfxVertexBuffer* vb)
{
    // Every vertex buffer the engine can hold came from CreateVertexBuffer below.
    return vb ? &static_cast<GfxVertexBuffer*>(vb)->buf_ : nullptr;
}

BufferData* DataOf(GfxIndexBuffer* ib)
{
    return ib ? &static_cast<GfxIndexBuffer*>(ib)->buf_ : nullptr;
}

// --- FVF ------------------------------------------------------------------
// Returns false for vertex formats the backend cannot draw yet (no position,
// or a programmable vertex shader handle).
bool LayoutFromFVF(DWORD fvf, UINT stride, VK8_VertexLayout* out)
{
    if (fvf & GFXFVF_RESERVED0) return false;   // a CreateVertexShader handle, not an FVF

    unsigned offset = 0;
    switch (fvf & GFXFVF_POSITION_MASK) {
        case GFXFVF_XYZ:    out->positionType = VK8_POSITION_XYZ;    offset = 12; break;
        case GFXFVF_XYZRHW: out->positionType = VK8_POSITION_XYZRHW; offset = 16; break;
        // Blend weights follow the position.  Only indexed blending with one matrix
        // per vertex is drawn (see PrepareCall); with GFXFVF_LASTBETA_UBYTE4 the last
        // "weight" holds the matrix indices.
        case GFXFVF_XYZB1:  out->positionType = VK8_POSITION_XYZ;    offset = 16; break;
        case GFXFVF_XYZB2:  out->positionType = VK8_POSITION_XYZ;    offset = 20; break;
        case GFXFVF_XYZB3:  out->positionType = VK8_POSITION_XYZ;    offset = 24; break;
        case GFXFVF_XYZB4:  out->positionType = VK8_POSITION_XYZ;    offset = 28; break;
        case GFXFVF_XYZB5:  out->positionType = VK8_POSITION_XYZ;    offset = 32; break;
        default: return false;
    }
    out->boneIndexOffset = (fvf & GFXFVF_LASTBETA_UBYTE4) && out->positionType == VK8_POSITION_XYZ && offset > 12
                         ? offset - 4 : 0;
    out->normalOffset = 0;
    if (fvf & GFXFVF_NORMAL) { out->normalOffset = offset; offset += 12; }
    if (fvf & GFXFVF_PSIZE)  offset += 4;

    out->diffuseOffset = -1;
    out->specularOffset = -1;
    if (fvf & GFXFVF_DIFFUSE)  { out->diffuseOffset  = (int)offset; offset += 4; }
    if (fvf & GFXFVF_SPECULAR) { out->specularOffset = (int)offset; offset += 4; }

    for (unsigned t = 0; t < VK8_MAX_TEXCOORDS; ++t) { out->texCoordOffset[t] = -1; out->texCoordSize[t] = 0; }
    const unsigned texCount = (fvf & GFXFVF_TEXCOUNT_MASK) >> GFXFVF_TEXCOUNT_SHIFT;
    for (unsigned t = 0; t < texCount; ++t) {
        unsigned floats = 2;
        switch ((fvf >> (16 + t * 2)) & 3u) {
            case GFXFVF_TEXTUREFORMAT1: floats = 1; break;
            case GFXFVF_TEXTUREFORMAT2: floats = 2; break;
            case GFXFVF_TEXTUREFORMAT3: floats = 3; break;
            case GFXFVF_TEXTUREFORMAT4: floats = 4; break;
        }
        if (t < VK8_MAX_TEXCOORDS) { out->texCoordOffset[t] = (int)offset; out->texCoordSize[t] = floats; }
        offset += floats * 4;
    }

    // The stream stride wins (D3D8 lets it exceed the FVF size); 0 means "use the FVF".
    out->stride = stride ? stride : offset;
    return out->stride >= offset;
}

// --- primitives -----------------------------------------------------------
bool Topology(GFXPRIMITIVETYPE type, UINT primitiveCount, unsigned* topology, unsigned* elementCount)
{
    switch (type) {
        case GFXPT_POINTLIST:     *topology = VK8_TOPOLOGY_POINT_LIST;     *elementCount = primitiveCount;     return true;
        case GFXPT_LINELIST:      *topology = VK8_TOPOLOGY_LINE_LIST;      *elementCount = primitiveCount * 2; return true;
        case GFXPT_LINESTRIP:     *topology = VK8_TOPOLOGY_LINE_STRIP;     *elementCount = primitiveCount + 1; return true;
        case GFXPT_TRIANGLELIST:  *topology = VK8_TOPOLOGY_TRIANGLE_LIST;  *elementCount = primitiveCount * 3; return true;
        case GFXPT_TRIANGLESTRIP: *topology = VK8_TOPOLOGY_TRIANGLE_STRIP; *elementCount = primitiveCount + 2; return true;
        case GFXPT_TRIANGLEFAN:   *topology = VK8_TOPOLOGY_TRIANGLE_FAN;   *elementCount = primitiveCount + 2; return true;
        default: return false;
    }
}

unsigned CullMode();

DWORD RS(GFXRENDERSTATETYPE s) { return g_state.renderStates[s]; }

void FillRenderState(VK8_RenderState* r)
{
    r->cullMode         = CullMode();
    r->fillMode         = RS(GFXRS_FILLMODE);
    r->zEnable          = RS(GFXRS_ZENABLE);
    r->zWriteEnable     = RS(GFXRS_ZWRITEENABLE);
    r->zFunc            = RS(GFXRS_ZFUNC);
    r->zBias            = (int)RS(GFXRS_ZBIAS);
    r->alphaBlendEnable = RS(GFXRS_ALPHABLENDENABLE);
    r->srcBlend         = RS(GFXRS_SRCBLEND);
    r->destBlend        = RS(GFXRS_DESTBLEND);
    r->blendOp          = RS(GFXRS_BLENDOP);
    r->alphaTestEnable  = RS(GFXRS_ALPHATESTENABLE);
    r->alphaFunc        = RS(GFXRS_ALPHAFUNC);
    r->alphaRef         = RS(GFXRS_ALPHAREF);
    r->colorWriteMask   = RS(GFXRS_COLORWRITEENABLE);
    r->stencilEnable    = RS(GFXRS_STENCILENABLE);
    r->stencilFunc      = RS(GFXRS_STENCILFUNC);
    r->stencilRef       = RS(GFXRS_STENCILREF);
    r->stencilMask      = RS(GFXRS_STENCILMASK);
    r->stencilWriteMask = RS(GFXRS_STENCILWRITEMASK);
    r->stencilFail      = RS(GFXRS_STENCILFAIL);
    r->stencilZFail     = RS(GFXRS_STENCILZFAIL);
    r->stencilPass      = RS(GFXRS_STENCILPASS);
    r->textureFactor    = RS(GFXRS_TEXTUREFACTOR);
    r->specularEnable   = RS(GFXRS_SPECULARENABLE);
}

void CopyColor(float* out, const GFXCOLORVALUE& c) { out[0] = c.r; out[1] = c.g; out[2] = c.b; out[3] = c.a; }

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
    out->enabled = (RS(GFXRS_LIGHTING) && layout.positionType != VK8_POSITION_XYZRHW) ? 1u : 0u;
    if (!out->enabled) return;
    out->colorVertex    = RS(GFXRS_COLORVERTEX) ? 1u : 0u;
    out->diffuseSource  = RS(GFXRS_DIFFUSEMATERIALSOURCE);
    out->ambientSource  = RS(GFXRS_AMBIENTMATERIALSOURCE);
    out->specularSource = RS(GFXRS_SPECULARMATERIALSOURCE);
    out->emissiveSource = RS(GFXRS_EMISSIVEMATERIALSOURCE);
    out->localViewer    = RS(GFXRS_LOCALVIEWER) ? 1u : 0u;
    ColorFromDword(out->globalAmbient, RS(GFXRS_AMBIENT));
    const GFXMATERIAL& m = g_state.material;
    CopyColor(out->matDiffuse, m.Diffuse);
    CopyColor(out->matAmbient, m.Ambient);
    CopyColor(out->matSpecular, m.Specular);
    CopyColor(out->matEmissive, m.Emissive);
    out->matPower = m.Power;

    const GFXMATRIX& v = g_state.transforms[GFXTS_VIEW];
    for (unsigned i = 0; i < kLights && out->lightCount < VK8_MAX_LIGHTS; ++i) {
        if (!g_state.lightOn[i]) continue;
        const GFXLIGHT& l = g_state.lights[i];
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
        o.colorOp       = t[GFXTSS_COLOROP];
        o.colorArg0     = t[GFXTSS_COLORARG0];
        o.colorArg1     = t[GFXTSS_COLORARG1];
        o.colorArg2     = t[GFXTSS_COLORARG2];
        o.alphaOp       = t[GFXTSS_ALPHAOP];
        o.alphaArg0     = t[GFXTSS_ALPHAARG0];
        o.alphaArg1     = t[GFXTSS_ALPHAARG1];
        o.alphaArg2     = t[GFXTSS_ALPHAARG2];
        o.resultArg     = t[GFXTSS_RESULTARG];
        o.texCoordIndex = t[GFXTSS_TEXCOORDINDEX] & 0xFFFFu;
        o.texCoordGen   = (t[GFXTSS_TEXCOORDINDEX] >> 16) & 0xFFFFu;   // GFXTSS_TCI_* (1..3)
        o.transformFlags = t[GFXTSS_TEXTURETRANSFORMFLAGS];
        if (o.transformFlags & 0xFFu) {
            std::memcpy(o.transform, &g_state.transforms[GFXTS_TEXTURE0 + s], sizeof(o.transform));
        }
        o.addressU      = t[GFXTSS_ADDRESSU];
        o.addressV      = t[GFXTSS_ADDRESSV];
        o.magFilter     = t[GFXTSS_MAGFILTER];
        o.minFilter     = t[GFXTSS_MINFILTER];
        o.mipFilter     = t[GFXTSS_MIPFILTER];
        o.maxAnisotropy = t[GFXTSS_MAXANISOTROPY];
        o.maxMipLevel   = t[GFXTSS_MAXMIPLEVEL];
        float bias;
        std::memcpy(&bias, &t[GFXTSS_MIPMAPLODBIAS], sizeof(bias));
        o.mipLodBias    = bias;
    }
}

unsigned CullMode()
{
    switch (g_state.renderStates[GFXRS_CULLMODE]) {
        case GFXCULL_NONE: return VK8_CULL_NONE;
        case GFXCULL_CW:   return VK8_CULL_CW;
        case GFXCULL_CCW:
        default:           return VK8_CULL_CCW;
    }
}

// Fills everything that does not depend on the vertex/index data.
bool PrepareCall(GFXPRIMITIVETYPE type, UINT primitiveCount, UINT stride,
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

    // Indexed vertex blending, one matrix per vertex (GFXVBF_0WEIGHTS): the
    // vertex picks its world matrix, so the shader gets view and view*projection.
    // Other blend modes are not supported; their vertices are drawn unblended.
    const bool blend = call->layout.boneIndexOffset && g_state.blendMatrixCount &&
                       g_state.renderStates[GFXRS_INDEXEDVERTEXBLENDENABLE] &&
                       g_state.renderStates[GFXRS_VERTEXBLEND] == GFXVBF_0WEIGHTS;
    if (blend) {
        call->blendMatrices    = &g_state.transforms[GFXTS_WORLDMATRIX(0)].m[0][0];
        call->blendMatrixCount = g_state.blendMatrixCount;
    } else {
        call->layout.boneIndexOffset = 0;
    }
    const GFXMATRIX wv  = blend ? g_state.transforms[GFXTS_VIEW]
                                : Multiply(g_state.transforms[GFXTS_WORLDMATRIX(0)], g_state.transforms[GFXTS_VIEW]);
    const GFXMATRIX wvp = Multiply(wv, g_state.transforms[GFXTS_PROJECTION]);
    std::memcpy(call->wvp, &wvp, sizeof(call->wvp));
    std::memcpy(call->worldView, &wv, sizeof(call->worldView));

    // Temporal AA: where a moving object was in the previous frame.
    if (blend) {
        if (g_state.prevBlendCount == g_state.blendMatrixCount) {
            call->motion            = VK8_MOTION_BLEND;
            call->prevBlendMatrices = &g_state.prevBlend[0].m[0][0];
        }
    } else if (g_state.prevWorldSet) {
        const GFXMATRIX prev = Multiply(Multiply(g_state.prevWorld, g_state.transforms[GFXTS_VIEW]),
                                        g_state.transforms[GFXTS_PROJECTION]);
        call->motion = VK8_MOTION_TRANSFORM;
        std::memcpy(call->motionWvp, &prev, sizeof(call->motionWvp));
    }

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
    if (!VK8_IsReady() || !DrawingToBackBuffer()) return GFX_OK;
    VK8_DrawPrimitives(&call);
    return GFX_OK;
}

// GPU-resident copy of a static buffer, or 0 when the draw should copy the data
// from memory.  The copy is refreshed when the buffer was written since its last
// upload -- unless the open frame already drew from it (D3D8 lets a buffer change
// between draws of one frame; the earlier draws must keep the old contents).
constexpr unsigned long long kRewriteWindow = 30;   // frames
constexpr unsigned           kMaxRewrites   = 2;

VK8_Buffer GpuBufferFor(BufferData& b)
{
    if (b.streaming || (b.usage & GFXUSAGE_DYNAMIC) || !VK8_IsReady()) return 0;
    const unsigned long long serial = VK8_FrameSerial();
    VK8_Buffer result = 0;
    if (!b.gpuDirty) {
        result = b.gpu;
    } else if (b.lastDrawSerial != serial) {
        if (b.gpu && b.lastUploadSerial) {
            // Rewritten after its first upload: count it, and give up on keeping
            // it on the GPU when it happens every few frames.
            if (serial - b.lastUploadSerial <= kRewriteWindow) {
                if (++b.rewrites >= kMaxRewrites) {
                    b.streaming = true;
                    VK8_DestroyBuffer(b.gpu);
                    b.gpu = 0;
                    return 0;
                }
            } else {
                b.rewrites = 0;
            }
        }
        if (!b.gpu) b.gpu = VK8_CreateBuffer(b.bytes.size());
        if (b.gpu && VK8_UploadBuffer(b.gpu, 0, b.bytes.data(), b.bytes.size())) {
            b.gpuDirty = false;
            b.lastUploadSerial = serial;
            result = b.gpu;
        }
    }
    b.lastDrawSerial = serial;
    return result;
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
    if (last > vertexBytesAvailable) return GFXERR_INVALIDCALL;   // index points past the buffer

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
HRESULT CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, GFXPOOL pool, GfxVertexBuffer** out)
{
    if (!out) return GFXERR_INVALIDCALL;
    *out = nullptr;
    if (length == 0) return GFXERR_INVALIDCALL;

    GfxVertexBuffer* vb = new (std::nothrow) GfxVertexBuffer();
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
    return GFX_OK;
}

HRESULT CreateIndexBuffer(UINT length, DWORD usage, GFXFORMAT format, GFXPOOL pool, GfxIndexBuffer** out)
{
    if (!out) return GFXERR_INVALIDCALL;
    *out = nullptr;
    if (length == 0 || (format != GFXFMT_INDEX16 && format != GFXFMT_INDEX32)) return GFXERR_INVALIDCALL;

    GfxIndexBuffer* ib = new (std::nothrow) GfxIndexBuffer();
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
    return GFX_OK;
}

BufferData::~BufferData()
{
    if (gpu) VK8_DestroyBuffer(gpu);
}

HRESULT LockBuffer(BufferData& buffer, UINT offset, UINT size, BYTE** out, DWORD flags)
{
    // DISCARD / NOOVERWRITE need nothing: draws copy at draw time, and a
    // GPU-resident copy is refreshed before the next draw that uses it.
    if (!(flags & GFXLOCK_READONLY)) buffer.gpuDirty = true;
    if (!out) return GFXERR_INVALIDCALL;
    *out = nullptr;
    // D3D8: a size of 0 locks everything from the offset to the end.
    if (offset > buffer.bytes.size()) return GFXERR_INVALIDCALL;
    if (size != 0 && (size_t)offset + size > buffer.bytes.size()) return GFXERR_INVALIDCALL;
    *out = buffer.bytes.data() + offset;
    return GFX_OK;
}

HRESULT FillVertexBufferDesc(const BufferData& buffer, GFXVERTEXBUFFER_DESC* out)
{
    if (!out) return GFXERR_INVALIDCALL;
    out->Format = GFXFMT_VERTEXDATA;
    out->Type   = GFXRTYPE_VERTEXBUFFER;
    out->Usage  = buffer.usage;
    out->Pool   = buffer.pool;
    out->Size   = (UINT)buffer.bytes.size();
    out->FVF    = buffer.fvf;
    return GFX_OK;
}

HRESULT FillIndexBufferDesc(const BufferData& buffer, GFXINDEXBUFFER_DESC* out)
{
    if (!out) return GFXERR_INVALIDCALL;
    out->Format = buffer.format;
    out->Type   = GFXRTYPE_INDEXBUFFER;
    out->Usage  = buffer.usage;
    out->Pool   = buffer.pool;
    out->Size   = (UINT)buffer.bytes.size();
    return GFX_OK;
}

// ---------------------------------------------------------------------------
// device state
// ---------------------------------------------------------------------------
void ResetDeviceState()
{
    ReleaseDeviceState();
    g_state.prevWorldSet   = false;
    g_state.prevBlendCount = 0;
    for (unsigned i = 0; i < kTransformSlots; ++i) SetIdentity(g_state.transforms[i]);
    std::memset(g_state.renderStates, 0, sizeof(g_state.renderStates));
    // The D3D8 defaults the backend currently honours.
    g_state.renderStates[GFXRS_CULLMODE] = GFXCULL_CCW;
    g_state.renderStates[GFXRS_LIGHTING] = TRUE;
    g_state.renderStates[GFXRS_ZENABLE]  = GFXZB_TRUE;
    g_state.renderStates[GFXRS_ZWRITEENABLE] = TRUE;
    g_state.renderStates[GFXRS_ZFUNC]    = GFXCMP_LESSEQUAL;
    g_state.renderStates[GFXRS_SRCBLEND] = GFXBLEND_ONE;
    g_state.renderStates[GFXRS_DESTBLEND] = GFXBLEND_ZERO;
    g_state.renderStates[GFXRS_COLORWRITEENABLE] = 0x0000000Fu;
    g_state.renderStates[GFXRS_FILLMODE]  = GFXFILL_SOLID;
    g_state.renderStates[GFXRS_SHADEMODE] = GFXSHADE_GOURAUD;
    g_state.renderStates[GFXRS_BLENDOP]   = GFXBLENDOP_ADD;
    g_state.renderStates[GFXRS_ALPHAFUNC] = GFXCMP_ALWAYS;
    g_state.renderStates[GFXRS_STENCILFUNC] = GFXCMP_ALWAYS;
    g_state.renderStates[GFXRS_STENCILFAIL] = GFXSTENCILOP_KEEP;
    g_state.renderStates[GFXRS_STENCILZFAIL] = GFXSTENCILOP_KEEP;
    g_state.renderStates[GFXRS_STENCILPASS] = GFXSTENCILOP_KEEP;
    g_state.renderStates[GFXRS_STENCILMASK] = 0xFFFFFFFFu;
    g_state.renderStates[GFXRS_STENCILWRITEMASK] = 0xFFFFFFFFu;
    g_state.renderStates[GFXRS_TEXTUREFACTOR] = 0xFFFFFFFFu;
    g_state.renderStates[GFXRS_COLORVERTEX] = TRUE;
    g_state.renderStates[GFXRS_LOCALVIEWER] = TRUE;
    g_state.renderStates[GFXRS_DIFFUSEMATERIALSOURCE]  = GFXMCS_COLOR1;
    g_state.renderStates[GFXRS_SPECULARMATERIALSOURCE] = GFXMCS_COLOR2;
    g_state.renderStates[GFXRS_AMBIENTMATERIALSOURCE]  = GFXMCS_MATERIAL;
    g_state.renderStates[GFXRS_EMISSIVEMATERIALSOURCE] = GFXMCS_MATERIAL;
    std::memset(&g_state.material, 0, sizeof(g_state.material));
    std::memset(g_state.lights, 0, sizeof(g_state.lights));
    for (unsigned i = 0; i < kLights; ++i) { g_state.lightSet[i] = false; g_state.lightOn[i] = false; }
    for (unsigned s = 0; s < kStages; ++s) {
        DWORD* t = g_state.stageStates[s];
        std::memset(t, 0, sizeof(g_state.stageStates[s]));
        t[GFXTSS_COLOROP]   = s == 0 ? GFXTOP_MODULATE : GFXTOP_DISABLE;
        t[GFXTSS_COLORARG1] = GFXTA_TEXTURE;
        t[GFXTSS_COLORARG2] = GFXTA_CURRENT;
        t[GFXTSS_ALPHAOP]   = s == 0 ? GFXTOP_SELECTARG1 : GFXTOP_DISABLE;
        t[GFXTSS_ALPHAARG1] = GFXTA_TEXTURE;
        t[GFXTSS_ALPHAARG2] = GFXTA_CURRENT;
        t[GFXTSS_COLORARG0] = GFXTA_CURRENT;
        t[GFXTSS_ALPHAARG0] = GFXTA_CURRENT;
        t[GFXTSS_RESULTARG] = GFXTA_CURRENT;
        t[GFXTSS_TEXCOORDINDEX] = s;
        t[GFXTSS_ADDRESSU]  = GFXTADDRESS_WRAP;
        t[GFXTSS_ADDRESSV]  = GFXTADDRESS_WRAP;
        t[GFXTSS_ADDRESSW]  = GFXTADDRESS_WRAP;
        t[GFXTSS_MAGFILTER] = GFXTEXF_POINT;
        t[GFXTSS_MINFILTER] = GFXTEXF_POINT;
        t[GFXTSS_MIPFILTER] = GFXTEXF_NONE;
        t[GFXTSS_MAXANISOTROPY] = 1;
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

HRESULT SetStreamSource(UINT stream, GfxVertexBuffer* vb, UINT stride)
{
    EnsureState();
    if (stream != 0) return GFX_OK;   // only stream 0 is used by FVF rendering
    if (vb) vb->AddRef();
    if (g_state.stream0) g_state.stream0->Release();
    g_state.stream0 = vb;
    g_state.stride0 = vb ? stride : 0;
    return GFX_OK;
}

HRESULT GetStreamSource(UINT stream, GfxVertexBuffer** vb, UINT* stride)
{
    EnsureState();
    if (!vb || !stride) return GFXERR_INVALIDCALL;
    *vb = stream == 0 ? g_state.stream0 : nullptr;
    *stride = stream == 0 ? g_state.stride0 : 0;
    if (*vb) (*vb)->AddRef();
    return GFX_OK;
}

HRESULT SetIndices(GfxIndexBuffer* ib, UINT baseVertexIndex)
{
    EnsureState();
    if (ib) ib->AddRef();
    if (g_state.indices) g_state.indices->Release();
    g_state.indices = ib;
    g_state.baseVertexIndex = baseVertexIndex;
    return GFX_OK;
}

HRESULT GetIndices(GfxIndexBuffer** ib, UINT* baseVertexIndex)
{
    EnsureState();
    if (!ib || !baseVertexIndex) return GFXERR_INVALIDCALL;
    *ib = g_state.indices;
    *baseVertexIndex = g_state.baseVertexIndex;
    if (*ib) (*ib)->AddRef();
    return GFX_OK;
}

HRESULT SetVertexShader(DWORD handle)
{
    EnsureState();
    g_state.vertexShader = handle;
    return GFX_OK;
}

HRESULT GetVertexShader(DWORD* handle)
{
    EnsureState();
    if (!handle) return GFXERR_INVALIDCALL;
    *handle = g_state.vertexShader;
    return GFX_OK;
}

HRESULT SetTransform(GFXTRANSFORMSTATETYPE state, const GFXMATRIX* m)
{
    EnsureState();
    if (!m || (unsigned)state >= kTransformSlots) return GFXERR_INVALIDCALL;
    g_state.transforms[state] = *m;
    if ((unsigned)state == (unsigned)GFXTS_WORLDMATRIX(0)) g_state.prevWorldSet = false;
    else if ((unsigned)state > (unsigned)GFXTS_WORLDMATRIX(0)) g_state.prevBlendCount = 0;
    return GFX_OK;
}

HRESULT SetPreviousWorld(const GFXMATRIX* m)
{
    EnsureState();
    g_state.prevWorldSet = m != nullptr &&
                           std::memcmp(m, &g_state.transforms[GFXTS_WORLDMATRIX(0)], sizeof(GFXMATRIX)) != 0;
    if (g_state.prevWorldSet) g_state.prevWorld = *m;
    return GFX_OK;
}

HRESULT SetPreviousBlendMatrices(const GFXMATRIX* m, UINT count)
{
    EnsureState();
    if (count > 256) return GFXERR_INVALIDCALL;
    g_state.prevBlendCount = m ? count : 0;
    if (g_state.prevBlendCount) std::memcpy(g_state.prevBlend, m, sizeof(GFXMATRIX) * count);
    return GFX_OK;
}

HRESULT GetTransform(GFXTRANSFORMSTATETYPE state, GFXMATRIX* m)
{
    EnsureState();
    if (!m || (unsigned)state >= kTransformSlots) return GFXERR_INVALIDCALL;
    *m = g_state.transforms[state];
    return GFX_OK;
}

HRESULT SetVertexBlendMatrixCount(UINT count)
{
    EnsureState();
    if (count > 256) return GFXERR_INVALIDCALL;
    g_state.blendMatrixCount = count;
    return GFX_OK;
}

HRESULT MultiplyTransform(GFXTRANSFORMSTATETYPE state, const GFXMATRIX* m)
{
    EnsureState();
    if (!m || (unsigned)state >= kTransformSlots) return GFXERR_INVALIDCALL;
    if ((unsigned)state == (unsigned)GFXTS_WORLDMATRIX(0)) g_state.prevWorldSet = false;
    else if ((unsigned)state > (unsigned)GFXTS_WORLDMATRIX(0)) g_state.prevBlendCount = 0;
    // D3D8: the new matrix is m * current.
    g_state.transforms[state] = Multiply(*m, g_state.transforms[state]);
    return GFX_OK;
}

HRESULT SetRenderState(GFXRENDERSTATETYPE state, DWORD value)
{
    EnsureState();
    if ((unsigned)state >= kRenderStateSlots) return GFXERR_INVALIDCALL;
    g_state.renderStates[state] = value;
    return GFX_OK;
}

HRESULT GetRenderState(GFXRENDERSTATETYPE state, DWORD* value)
{
    EnsureState();
    if (!value || (unsigned)state >= kRenderStateSlots) return GFXERR_INVALIDCALL;
    *value = g_state.renderStates[state];
    return GFX_OK;
}

// --- lighting -----------------------------------------------------------------
HRESULT SetMaterial(const GFXMATERIAL* material)
{
    EnsureState();
    if (!material) return GFXERR_INVALIDCALL;
    g_state.material = *material;
    return GFX_OK;
}

HRESULT GetMaterial(GFXMATERIAL* material)
{
    EnsureState();
    if (!material) return GFXERR_INVALIDCALL;
    *material = g_state.material;
    return GFX_OK;
}

HRESULT SetLight(DWORD index, const GFXLIGHT* light)
{
    EnsureState();
    if (!light || index >= kLights) return GFXERR_INVALIDCALL;
    g_state.lights[index] = *light;
    g_state.lightSet[index] = true;
    return GFX_OK;
}

HRESULT GetLight(DWORD index, GFXLIGHT* light)
{
    EnsureState();
    if (!light || index >= kLights || !g_state.lightSet[index]) return GFXERR_INVALIDCALL;
    *light = g_state.lights[index];
    return GFX_OK;
}

HRESULT LightEnable(DWORD index, BOOL enable)
{
    EnsureState();
    if (index >= kLights) return GFXERR_INVALIDCALL;
    if (enable && !g_state.lightSet[index]) {
        // D3D8: enabling a light that was never set enables a default white directional light.
        GFXLIGHT l = {};
        l.Type = GFXLIGHT_DIRECTIONAL;
        l.Diffuse.r = l.Diffuse.g = l.Diffuse.b = 1.0f;
        l.Direction.z = 1.0f;
        g_state.lights[index] = l;
        g_state.lightSet[index] = true;
    }
    g_state.lightOn[index] = enable != FALSE;
    return GFX_OK;
}

HRESULT GetLightEnable(DWORD index, BOOL* enable)
{
    EnsureState();
    if (!enable || index >= kLights) return GFXERR_INVALIDCALL;
    *enable = g_state.lightOn[index] ? TRUE : FALSE;
    return GFX_OK;
}

HRESULT SetViewport(const GFXVIEWPORT* vp)
{
    EnsureState();
    if (!vp) return GFXERR_INVALIDCALL;
    g_state.viewport = *vp;
    return GFX_OK;
}

// D3D8: setting a render target sets the viewport to the whole of it (0 x 0: the
// back buffer, reported as the window's size).
void ResetViewport(UINT width, UINT height)
{
    EnsureState();
    g_state.viewport = GFXVIEWPORT();
    g_state.viewport.Width  = width;
    g_state.viewport.Height = height;
    g_state.viewport.MaxZ   = 1.0f;
}

HRESULT GetViewport(GFXVIEWPORT* vp)
{
    EnsureState();
    if (!vp) return GFXERR_INVALIDCALL;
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
    return GFX_OK;
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------
HRESULT Clear(DWORD count, const GFXRECT* rects, DWORD flags, GFXCOLOR color, float z, DWORD stencil)
{
    EnsureState();
    if (!DrawingToBackBuffer()) return GFX_OK;
    // D3D8 clears the viewport (or the given rectangles, clipped to it); only a
    // viewport covering the whole target is a whole-target clear.
    VK8_DisplayInfo disp = {};
    VK8_GetDisplayInfo(&disp);
    const GFXVIEWPORT& vp = g_state.viewport;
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
        if (clipped.empty()) return GFX_OK;
    } else if (!fullViewport) {
        clipped.push_back({ (int)vx0, (int)vy0, (unsigned)(vx1 - vx0), (unsigned)(vy1 - vy0) });
    }
    VK8_Clear(flags & 7u, color, z, stencil, clipped.empty() ? nullptr : clipped.data(), (unsigned)clipped.size());
    return GFX_OK;
}

// ---------------------------------------------------------------------------
// texture stages
// ---------------------------------------------------------------------------
HRESULT SetTexture(DWORD stage, GfxBaseTexture* texture)
{
    EnsureState();
    if (stage >= kStages) return GFXERR_INVALIDCALL;
    // D3D8 holds a reference on bound textures.
    if (texture) texture->AddRef();
    if (g_state.textures[stage]) g_state.textures[stage]->Release();
    g_state.textures[stage] = texture;
    return GFX_OK;
}

HRESULT GetTexture(DWORD stage, GfxBaseTexture** texture)
{
    EnsureState();
    if (!texture || stage >= kStages) return GFXERR_INVALIDCALL;
    *texture = g_state.textures[stage];
    if (*texture) (*texture)->AddRef();
    return GFX_OK;
}

HRESULT SetTextureStageState(DWORD stage, GFXTEXTURESTAGESTATETYPE type, DWORD value)
{
    EnsureState();
    if (stage >= kStages || (unsigned)type >= kStageStates) return GFXERR_INVALIDCALL;
    g_state.stageStates[stage][type] = value;
    return GFX_OK;
}

HRESULT GetTextureStageState(DWORD stage, GFXTEXTURESTAGESTATETYPE type, DWORD* value)
{
    EnsureState();
    if (!value || stage >= kStages || (unsigned)type >= kStageStates) return GFXERR_INVALIDCALL;
    *value = g_state.stageStates[stage][type];
    return GFX_OK;
}

HRESULT DrawPrimitive(GFXPRIMITIVETYPE type, UINT startVertex, UINT primitiveCount)
{
    VK8_DrawCall call;
    unsigned count = 0;
    if (!PrepareCall(type, primitiveCount, g_state.stride0, &call, &count)) return GFX_OK;

    BufferData* vb = DataOf(g_state.stream0);
    if (!vb) return GFXERR_INVALIDCALL;

    const size_t first = (size_t)startVertex * call.layout.stride;
    const size_t bytes = (size_t)count * call.layout.stride;
    if (first + bytes > vb->bytes.size()) return GFXERR_INVALIDCALL;

    if (VK8_Buffer gpu = GpuBufferFor(*vb)) {
        call.vertexBuffer       = gpu;
        call.vertexBufferOffset = first;
    }
    call.vertices    = vb->bytes.data() + first;
    call.vertexCount = count;
    return Submit(call);
}

HRESULT DrawIndexedPrimitive(GFXPRIMITIVETYPE type, UINT minIndex, UINT numVertices,
                             UINT startIndex, UINT primitiveCount)
{
    (void)minIndex; (void)numVertices;   // the real range is read from the indices
    VK8_DrawCall call;
    unsigned count = 0;
    if (!PrepareCall(type, primitiveCount, g_state.stride0, &call, &count)) return GFX_OK;

    BufferData* vb = DataOf(g_state.stream0);
    BufferData* ib = DataOf(g_state.indices);
    if (!vb || !ib) return GFXERR_INVALIDCALL;

    const unsigned indexSize = ib->format == GFXFMT_INDEX32 ? 4u : 2u;
    const size_t   ifirst    = (size_t)startIndex * indexSize;
    if (ifirst + (size_t)count * indexSize > ib->bytes.size()) return GFXERR_INVALIDCALL;

    const size_t vfirst = (size_t)g_state.baseVertexIndex * call.layout.stride;
    if (vfirst > vb->bytes.size()) return GFXERR_INVALIDCALL;

    // Vertices on the GPU: draw straight from the buffers, without scanning the
    // indices for their range (an index past the end reads zeros, as the device
    // runs with robustBufferAccess).
    if (VK8_Buffer gvb = GpuBufferFor(*vb)) {
        const unsigned available = (unsigned)((vb->bytes.size() - vfirst) / call.layout.stride);
        if (available) {
            call.vertexBuffer       = gvb;
            call.vertexBufferOffset = vfirst;
            call.vertices           = vb->bytes.data() + vfirst;
            call.vertexCount        = available;
            if (VK8_Buffer gib = GpuBufferFor(*ib)) {
                call.indexBuffer       = gib;
                call.indexBufferOffset = ifirst;
            }
            call.indices    = ib->bytes.data() + ifirst;
            call.indexCount = count;
            call.indexSize  = indexSize;
            call.baseVertex = 0;
            return Submit(call);
        }
    }

    return DrawIndexedFrom(call, count, vb->bytes.data() + vfirst, vb->bytes.size() - vfirst,
                           ib->bytes.data() + ifirst, indexSize);
}

HRESULT DrawPrimitiveUP(GFXPRIMITIVETYPE type, UINT primitiveCount, const void* vertices, UINT stride)
{
    // D3D8 resets stream 0 after a UP draw, so do that whatever happens.
    SetStreamSource(0, nullptr, 0);

    VK8_DrawCall call;
    unsigned count = 0;
    if (!vertices || !stride) return GFXERR_INVALIDCALL;
    if (!PrepareCall(type, primitiveCount, stride, &call, &count)) return GFX_OK;

    call.vertices    = vertices;
    call.vertexCount = count;
    return Submit(call);
}

HRESULT DrawIndexedPrimitiveUP(GFXPRIMITIVETYPE type, UINT minVertexIndex, UINT numVertices,
                               UINT primitiveCount, const void* indices, GFXFORMAT indexFormat,
                               const void* vertices, UINT stride)
{
    // D3D8 resets stream 0 and the indices after a UP draw.
    SetStreamSource(0, nullptr, 0);
    SetIndices(nullptr, 0);

    VK8_DrawCall call;
    unsigned count = 0;
    if (!indices || !vertices || !stride) return GFXERR_INVALIDCALL;
    if (indexFormat != GFXFMT_INDEX16 && indexFormat != GFXFMT_INDEX32) return GFXERR_INVALIDCALL;
    if (!PrepareCall(type, primitiveCount, stride, &call, &count)) return GFX_OK;

    // Only the caller knows how much vertex data there is: trust the declared range.
    const size_t available = ((size_t)minVertexIndex + numVertices) * stride;
    return DrawIndexedFrom(call, count, static_cast<const unsigned char*>(vertices), available,
                           indices, indexFormat == GFXFMT_INDEX32 ? 4u : 2u);
}

} // namespace vk8s
