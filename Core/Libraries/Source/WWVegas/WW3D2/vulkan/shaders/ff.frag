#version 450
// D3D8 fixed-function pixel stage: the texture stage cascade
// (D3DTSS_COLOROP/ALPHAOP with their arguments), texture factor, specular add
// and alpha test.  Op and argument codes are D3D8's.
#extension GL_GOOGLE_include_directive : require
#include "ff_common.glsl"

layout(set = 0, binding = 1) uniform sampler2D tex0;
layout(set = 0, binding = 2) uniform sampler2D tex1;
layout(set = 0, binding = 3) uniform sampler2D tex2;
layout(set = 0, binding = 4) uniform sampler2D tex3;

layout(location = 0) in vec4 vDiffuse;
layout(location = 1) in vec4 vSpecular;
layout(location = 2) in vec4 vTex[4];

layout(location = 6) in vec4 vClip;
layout(location = 7) in vec4 vPrevClip;

layout(location = 0) out vec4 outColor;
#ifdef MOTION_OUTPUT
// Temporal AA (the scene pass has a motion target): where this surface point
// was in the previous frame, relative to now, in pixels.  Only kept (pipeline
// write mask) for opaque draws that write depth; zero for things that did not move.
layout(location = 1) out vec2 outMotion;
#endif

// D3DTA_*
const uint TA_DIFFUSE = 0u, TA_CURRENT = 1u, TA_TEXTURE = 2u, TA_TFACTOR = 3u,
           TA_SPECULAR = 4u, TA_TEMP = 5u, TA_COMPLEMENT = 0x10u, TA_ALPHAREPLICATE = 0x20u;

// The 2D lookup coordinate of a stage; D3DTTFF_PROJECTED divides by the last
// component the texture matrix produced.
vec2 stageCoord(int s)
{
    vec4 tc = vTex[s];
    uvec4 g = u.texGen[s];
    if (g.z != 0u) {
        float q = g.y == 2u ? tc.y : (g.y == 3u ? tc.z : tc.w);
        if (q != 0.0) return tc.xy / q;
    }
    return tc.xy;
}

vec4 sampleStage(int s)
{
    if (u.stageInfo[s].y == 0u) return vec4(1.0);      // nothing bound
    if (s == 0) return texture(tex0, stageCoord(0));
    if (s == 1) return texture(tex1, stageCoord(1));
    if (s == 2) return texture(tex2, stageCoord(2));
    return texture(tex3, stageCoord(3));
}

vec4 arg(uint a, vec4 current, vec4 texel, vec4 temp)
{
    vec4 v;
    switch (a & 15u) {
        case TA_DIFFUSE:  v = vDiffuse; break;
        case TA_TEXTURE:  v = texel; break;
        case TA_TFACTOR:  v = u.textureFactor; break;
        case TA_SPECULAR: v = vSpecular; break;
        case TA_TEMP:     v = temp; break;
        default:          v = current; break;
    }
    if ((a & TA_COMPLEMENT) != 0u)     v = 1.0 - v;
    if ((a & TA_ALPHAREPLICATE) != 0u) v = v.aaaa;
    return v;
}

// One D3DTOP evaluated on all four channels; the caller keeps .rgb or .a.
vec4 combine(uint op, vec4 a1, vec4 a2, vec4 a0, vec4 current, vec4 texel)
{
    switch (op) {
        case 2u:  return a1;                                       // SELECTARG1
        case 3u:  return a2;                                       // SELECTARG2
        case 4u:  return a1 * a2;                                  // MODULATE
        case 5u:  return a1 * a2 * 2.0;                            // MODULATE2X
        case 6u:  return a1 * a2 * 4.0;                            // MODULATE4X
        case 7u:  return a1 + a2;                                  // ADD
        case 8u:  return a1 + a2 - 0.5;                            // ADDSIGNED
        case 9u:  return (a1 + a2 - 0.5) * 2.0;                    // ADDSIGNED2X
        case 10u: return a1 - a2;                                  // SUBTRACT
        case 11u: return a1 + a2 - a1 * a2;                        // ADDSMOOTH
        case 12u: return mix(a2, a1, vDiffuse.a);                  // BLENDDIFFUSEALPHA
        case 13u: return mix(a2, a1, texel.a);                     // BLENDTEXTUREALPHA
        case 14u: return mix(a2, a1, u.textureFactor.a);           // BLENDFACTORALPHA
        case 15u: return a1 + a2 * (1.0 - texel.a);                // BLENDTEXTUREALPHAPM
        case 16u: return mix(a2, a1, current.a);                   // BLENDCURRENTALPHA
        case 17u: return a1;                                       // PREMODULATE (approximation)
        case 18u: return vec4(a1.rgb + a1.a * a2.rgb, a1.a);       // MODULATEALPHA_ADDCOLOR
        case 19u: return vec4(a1.rgb * a2.rgb + a1.a, a1.a);       // MODULATECOLOR_ADDALPHA
        case 20u: return vec4((1.0 - a1.a) * a2.rgb + a1.rgb, a1.a); // MODULATEINVALPHA_ADDCOLOR
        case 21u: return vec4((1.0 - a1.rgb) * a2.rgb + a1.a, a1.a); // MODULATEINVCOLOR_ADDALPHA
        case 24u: return vec4(clamp(4.0 * dot(a1.rgb - 0.5, a2.rgb - 0.5), 0.0, 1.0)); // DOTPRODUCT3
        case 25u: return a0 + a1 * a2;                             // MULTIPLYADD
        case 26u: return mix(a2, a1, a0);                          // LERP
        default:  return current;                                  // BUMPENVMAP* and unknown
    }
}

bool alphaTest(float alpha)
{
    uint func = u.pflags.x;
    if (func == 0u) return true;
    uint a = uint(clamp(alpha, 0.0, 1.0) * 255.0 + 0.5);
    uint ref = u.pflags.y;
    switch (func) {
        case 1u: return false;          // NEVER
        case 2u: return a <  ref;       // LESS
        case 3u: return a == ref;       // EQUAL
        case 4u: return a <= ref;       // LESSEQUAL
        case 5u: return a >  ref;       // GREATER
        case 6u: return a != ref;       // NOTEQUAL
        case 7u: return a >= ref;       // GREATEREQUAL
        default: return true;           // ALWAYS
    }
}

void main()
{
    vec4 current = vDiffuse;
    vec4 temp    = vec4(0.0);

    for (int s = 0; s < 4; ++s) {
        uint cop = u.colorOp[s].x;
        if (cop <= 1u) break;                       // D3DTOP_DISABLE ends the cascade
        vec4 texel = sampleStage(s);

        vec4 c = combine(cop,
                         arg(u.colorOp[s].y, current, texel, temp),
                         arg(u.colorOp[s].z, current, texel, temp),
                         arg(u.colorOp[s].w, current, texel, temp), current, texel);
        // DOTPRODUCT3 in the colour op also writes alpha.
        float a = c.a;
        uint aop = u.alphaOp[s].x;
        if (cop != 24u) {
            a = aop <= 1u ? current.a
              : combine(aop,
                        arg(u.alphaOp[s].y, current, texel, temp),
                        arg(u.alphaOp[s].z, current, texel, temp),
                        arg(u.alphaOp[s].w, current, texel, temp), current, texel).a;
        }
        vec4 result = clamp(vec4(c.rgb, a), 0.0, 1.0);
        if (u.stageInfo[s].x != 0u) temp = result; else current = result;
    }

    if (u.pflags.z != 0u) current.rgb = clamp(current.rgb + vSpecular.rgb, 0.0, 1.0);
    if (!alphaTest(current.a)) discard;
    outColor = current;
#ifdef MOTION_OUTPUT
    outMotion = u.motion.x != 0u ? vPrevClip.xy / vPrevClip.w - vClip.xy / vClip.w : vec2(0.0);
#endif
}
