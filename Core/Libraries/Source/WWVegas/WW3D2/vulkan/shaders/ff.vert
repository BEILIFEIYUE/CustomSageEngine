#version 450
// D3D8 fixed-function vertex stage (no lighting yet).
//
// Conventions reproduced from D3D8:
//   * row-vector maths: v' = v * World * View * Projection, matrices row-major;
//   * D3D clip space has +Y up, Vulkan framebuffers have +Y down, so Y flips;
//   * D3D8 pixel centres sit on integer coordinates, Vulkan's on +0.5, so the
//     whole image is moved by half a pixel to land on the same pixels;
//   * D3DFVF_XYZRHW vertices are already in window pixels, with 1/w in .w;
//   * a missing diffuse colour is opaque white, a missing specular is black.
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#include "ff_common.glsl"

// D3D8 indexed vertex blending with one matrix per vertex (D3DVBF_0WEIGHTS):
// the world matrices, row-major, in the frame's upload ring.
layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer BlendMatrices {
    layout(row_major) mat4 m[];
};

layout(location = 0) in vec4 inPosition;
layout(location = 1) in vec4 inDiffuse;    // D3DCOLOR via B8G8R8A8_UNORM
layout(location = 2) in vec4 inSpecular;
layout(location = 3) in vec4 inTex0;
layout(location = 4) in vec4 inTex1;
layout(location = 5) in vec4 inTex2;
layout(location = 6) in vec4 inTex3;
layout(location = 7) in vec3 inNormal;
layout(location = 8) in uvec4 inBlendIndex;   // D3DFVF_LASTBETA_UBYTE4: byte 0

layout(location = 0) out vec4 vDiffuse;
layout(location = 1) out vec4 vSpecular;
layout(location = 2) out vec4 vTex[4];
// Temporal AA: this and the previous frame's clip position, x and y in pixels
// of the viewport (their difference after the division is the motion).
layout(location = 6) out vec4 vClip;
layout(location = 7) out vec4 vPrevClip;

vec4 texCoordSet(uint i)
{
    if (i == 0u) return inTex0;
    if (i == 1u) return inTex1;
    if (i == 2u) return inTex2;
    return inTex3;
}

// D3DMCS_*: material colour, or a vertex colour when D3DRS_COLORVERTEX allows it.
vec4 materialColor(uint source, vec4 material)
{
    if ((u.lflags.w & 1u) != 0u) {
        if (source == 1u && u.vflags.y != 0u) return inDiffuse;
        if (source == 2u && u.vflags.z != 0u) return inSpecular;
    }
    return material;
}

// D3D8 fixed-function vertex lighting, in camera space.
void lightVertex(vec3 eyePos, vec3 N, out vec4 diffuse, out vec4 specular)
{
    uint srcs = u.lflags.z;
    vec4 mDiff = materialColor(srcs & 3u, u.matDiffuse);
    vec4 mAmb  = materialColor((srcs >> 2) & 3u, u.matAmbient);
    vec4 mSpec = materialColor((srcs >> 4) & 3u, u.matSpecular);
    vec4 mEmis = materialColor((srcs >> 6) & 3u, u.matEmissive);
    vec3 V = (u.lflags.w & 2u) != 0u ? normalize(-eyePos) : vec3(0.0, 0.0, -1.0);

    vec3 amb = u.globalAmbient.rgb, dif = vec3(0.0), spe = vec3(0.0);
    for (uint i = 0u; i < u.lflags.y && i < 8u; ++i) {
        Light L = u.lights[i];
        uint type = uint(L.atten.w + 0.5);
        vec3 ldir;
        float att = 1.0;
        if (type == 3u) {                       // directional
            ldir = -L.dirFalloff.xyz;
        } else {                                // point, spot
            vec3 d = L.posRange.xyz - eyePos;
            float dist = length(d);
            if (dist > L.posRange.w) continue;
            ldir = d / max(dist, 1e-6);
            att = 1.0 / max(L.atten.x + L.atten.y * dist + L.atten.z * dist * dist, 1e-6);
            if (type == 2u) {
                float rho = dot(-ldir, L.dirFalloff.xyz);
                if (rho <= L.spot.y) {
                    att = 0.0;
                } else if (rho < L.spot.x) {
                    att *= pow(clamp((rho - L.spot.y) / max(L.spot.x - L.spot.y, 1e-6), 0.0, 1.0), L.dirFalloff.w);
                }
            }
        }
        amb += att * L.ambient.rgb;
        float ndl = max(dot(N, ldir), 0.0);
        dif += att * ndl * L.diffuse.rgb;
        if (ndl > 0.0 && u.pflags.z != 0u) {
            float nh = max(dot(N, normalize(ldir + V)), 0.0);
            spe += att * pow(nh, max(u.matPower.x, 1e-4)) * L.specular.rgb;
        }
    }
    diffuse  = vec4(clamp(mAmb.rgb * amb + mDiff.rgb * dif + mEmis.rgb, 0.0, 1.0), clamp(mDiff.a, 0.0, 1.0));
    specular = vec4(clamp(mSpec.rgb * spe, 0.0, 1.0), 0.0);
}

void main()
{
    // With blending, the vertex is moved into world space here and wvp / wv
    // hold view*projection / view.
    vec4 position = vec4(inPosition.xyz, 1.0);
    vec3 normal   = inNormal;
    vec4 prevPosition = position;
    if (u.skin.z != 0u) {
        uint i = min(inBlendIndex.x, u.skin.z - 1u);
        mat4 world = BlendMatrices(u.skin.xy).m[i];
        position = prevPosition * world;
        normal   = (vec4(inNormal, 0.0) * world).xyz;
        prevPosition = u.motion.x == 2u ? prevPosition * BlendMatrices(u.motion.yz).m[i] : position;
    }

    vec4 clip;
    if (u.vflags.x != 0u) {
        vec2  ndc = (inPosition.xy + 0.5 - u.viewport.xy) * u.viewport.zw - 1.0;
        float z   = (inPosition.z - u.depth.x) * u.depth.y;
        float w   = inPosition.w != 0.0 ? 1.0 / inPosition.w : 1.0;
        clip = vec4(ndc * w, z * w, w);
    } else {
        clip = position * u.wvp;
        clip.y = -clip.y;
        vec2 toPixels = 1.0 / u.viewport.zw;            // half the viewport size
        vClip = vec4(clip.xy * toPixels, clip.zw);
        vec4 prev = clip;
        if (u.motion.x == 1u) {
            prev = vec4(inPosition.xyz, 1.0) * u.motionWvp;
            prev.y = -prev.y;
        } else if (u.motion.x == 2u) {
            prev = prevPosition * u.wvp;
            prev.y = -prev.y;
        }
        vPrevClip = vec4(prev.xy * toPixels, prev.zw);
        clip.xy += u.viewport.zw * 0.5 * clip.w;
    }
    if (u.vflags.x != 0u) {
        vClip = vec4(0.0, 0.0, 0.0, 1.0);
        vPrevClip = vClip;
    }
    gl_Position = clip;
    gl_PointSize = 1.0;     // D3DRS_POINTSIZE default; point lists must write it

    vDiffuse  = u.vflags.y != 0u ? inDiffuse : vec4(1.0);
    vSpecular = u.vflags.z != 0u ? inSpecular : vec4(0.0);
    // Texture coordinates: a vertex set or a camera-space vector (D3DTSS_TCI_*),
    // then optionally the stage's texture matrix (D3DTSS_TEXTURETRANSFORMFLAGS).
    vec3 eyePos    = (position * u.wv).xyz;
    vec3 eyeNormal = u.vflags.w != 0u ? normalize((vec4(normal, 0.0) * u.wv).xyz) : vec3(0.0, 0.0, -1.0);
    if (u.lflags.x != 0u && u.vflags.x == 0u) {
        lightVertex(eyePos, u.vflags.w != 0u ? eyeNormal : vec3(0.0), vDiffuse, vSpecular);
    }
    for (int s = 0; s < 4; ++s) {
        uvec4 g = u.texGen[s];
        vec4 tc;
        if (u.vflags.x != 0u) {
            tc = texCoordSet(u.texCoordSrc[s] & 3u);           // pre-transformed: no generation
        } else if (g.x == 1u) {
            tc = vec4(eyeNormal, 1.0);
        } else if (g.x == 2u) {
            tc = vec4(eyePos, 1.0);
        } else if (g.x == 3u) {
            tc = vec4(reflect(normalize(eyePos), eyeNormal), 1.0);
        } else {
            tc = texCoordSet(u.texCoordSrc[s] & 3u);
            // D3D feeds the texture matrix (u) as (u,1,0,0), (u,v) as (u,v,1,0)
            // and (u,v,w) as (u,v,w,1).
            if (g.w == 1u)      tc = vec4(tc.x, 1.0, 0.0, 0.0);
            else if (g.w == 2u) tc = vec4(tc.xy, 1.0, 0.0);
            else if (g.w == 3u) tc = vec4(tc.xyz, 1.0);
        }
        if (g.y != 0u && u.vflags.x == 0u) tc = tc * u.texMat[s];
        vTex[s] = tc;
    }
}
