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
#include "ff_common.glsl"

layout(location = 0) in vec4 inPosition;
layout(location = 1) in vec4 inDiffuse;    // D3DCOLOR via B8G8R8A8_UNORM
layout(location = 2) in vec4 inSpecular;
layout(location = 3) in vec4 inTex0;
layout(location = 4) in vec4 inTex1;
layout(location = 5) in vec4 inTex2;
layout(location = 6) in vec4 inTex3;
layout(location = 7) in vec3 inNormal;

layout(location = 0) out vec4 vDiffuse;
layout(location = 1) out vec4 vSpecular;
layout(location = 2) out vec4 vTex[4];

vec4 texCoordSet(uint i)
{
    if (i == 0u) return inTex0;
    if (i == 1u) return inTex1;
    if (i == 2u) return inTex2;
    return inTex3;
}

void main()
{
    vec4 clip;
    if (u.vflags.x != 0u) {
        vec2  ndc = (inPosition.xy + 0.5 - u.viewport.xy) * u.viewport.zw - 1.0;
        float z   = (inPosition.z - u.depth.x) * u.depth.y;
        float w   = inPosition.w != 0.0 ? 1.0 / inPosition.w : 1.0;
        clip = vec4(ndc * w, z * w, w);
    } else {
        clip = inPosition * u.wvp;
        clip.y = -clip.y;
        clip.xy += u.viewport.zw * 0.5 * clip.w;
    }
    gl_Position = clip;

    vDiffuse  = u.vflags.y != 0u ? inDiffuse : vec4(1.0);
    vSpecular = u.vflags.z != 0u ? inSpecular : vec4(0.0);
    // Texture coordinates: a vertex set or a camera-space vector (D3DTSS_TCI_*),
    // then optionally the stage's texture matrix (D3DTSS_TEXTURETRANSFORMFLAGS).
    vec3 eyePos    = (vec4(inPosition.xyz, 1.0) * u.wv).xyz;
    vec3 eyeNormal = u.vflags.w != 0u ? normalize((vec4(inNormal, 0.0) * u.wv).xyz) : vec3(0.0, 0.0, -1.0);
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
