#version 450
// FXAA (fast approximate anti-aliasing, after Timothy Lottes' FXAA 3.11 "quality"
// algorithm): find edges by luma contrast, walk along each edge to its ends and
// blend across it by how far the pixel is from the nearer end, plus a sub-pixel
// blend for isolated pixels.  Works on the non-linear (display) colours the scene
// is stored in, as FXAA expects.
layout(set = 0, binding = 0) uniform sampler2D uScene;
layout(push_constant) uniform Params {
    vec2  rcpFrame;          // 1 / width, 1 / height
    float subpixel;          // sub-pixel blend amount (0 = off, 1 = soft)
    float edgeThreshold;     // minimum local contrast, relative to the brightest neighbour
    float edgeThresholdMin;  // minimum local contrast in dark areas
} pc;
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

float Luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
float LumaAt(vec2 uv) { return Luma(textureLod(uScene, uv, 0.0).rgb); }

const int   kSteps = 12;
const float kStepScale[12] = float[](1.0, 1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0);

void main()
{
    vec2 rcp = pc.rcpFrame;
    vec4 centre = textureLod(uScene, vUv, 0.0);
    float lumaM = Luma(centre.rgb);
    float lumaN = LumaAt(vUv + vec2(0.0, -rcp.y));
    float lumaS = LumaAt(vUv + vec2(0.0,  rcp.y));
    float lumaW = LumaAt(vUv + vec2(-rcp.x, 0.0));
    float lumaE = LumaAt(vUv + vec2( rcp.x, 0.0));

    float lumaMin = min(lumaM, min(min(lumaN, lumaS), min(lumaW, lumaE)));
    float lumaMax = max(lumaM, max(max(lumaN, lumaS), max(lumaW, lumaE)));
    float range = lumaMax - lumaMin;
    if (range < max(pc.edgeThresholdMin, lumaMax * pc.edgeThreshold)) {
        outColor = centre;
        return;
    }

    float lumaNW = LumaAt(vUv + vec2(-rcp.x, -rcp.y));
    float lumaNE = LumaAt(vUv + vec2( rcp.x, -rcp.y));
    float lumaSW = LumaAt(vUv + vec2(-rcp.x,  rcp.y));
    float lumaSE = LumaAt(vUv + vec2( rcp.x,  rcp.y));

    // Edge direction: compare the horizontal and vertical second derivatives.
    float edgeHorz = abs(lumaNW + lumaSW - 2.0 * lumaW) + 2.0 * abs(lumaN + lumaS - 2.0 * lumaM) + abs(lumaNE + lumaSE - 2.0 * lumaE);
    float edgeVert = abs(lumaNW + lumaNE - 2.0 * lumaN) + 2.0 * abs(lumaW + lumaE - 2.0 * lumaM) + abs(lumaSW + lumaSE - 2.0 * lumaS);
    bool horizontal = edgeHorz >= edgeVert;

    // Sub-pixel aliasing: how much the centre differs from its neighbourhood.
    float lumaAvg = (2.0 * (lumaN + lumaS + lumaW + lumaE) + lumaNW + lumaNE + lumaSW + lumaSE) / 12.0;
    float subA = clamp(abs(lumaAvg - lumaM) / range, 0.0, 1.0);
    float subB = (-2.0 * subA + 3.0) * subA * subA;
    float subpixelOffset = subB * subB * pc.subpixel;

    // Which side of the pixel the edge lies on.
    float luma1 = horizontal ? lumaN : lumaW;
    float luma2 = horizontal ? lumaS : lumaE;
    float grad1 = luma1 - lumaM;
    float grad2 = luma2 - lumaM;
    bool side1 = abs(grad1) >= abs(grad2);
    float gradientScaled = 0.25 * max(abs(grad1), abs(grad2));
    float stepLength = horizontal ? rcp.y : rcp.x;
    float lumaLocal;
    if (side1) {
        stepLength = -stepLength;
        lumaLocal = 0.5 * (luma1 + lumaM);
    } else {
        lumaLocal = 0.5 * (luma2 + lumaM);
    }

    // Walk along the edge, half a pixel towards it, in both directions.
    vec2 uv = vUv;
    if (horizontal) uv.y += 0.5 * stepLength; else uv.x += 0.5 * stepLength;
    vec2 dir = horizontal ? vec2(rcp.x, 0.0) : vec2(0.0, rcp.y);
    vec2 uv1 = uv - dir;
    vec2 uv2 = uv + dir;
    float end1 = LumaAt(uv1) - lumaLocal;
    float end2 = LumaAt(uv2) - lumaLocal;
    bool done1 = abs(end1) >= gradientScaled;
    bool done2 = abs(end2) >= gradientScaled;
    for (int i = 1; i < kSteps && !(done1 && done2); ++i) {
        if (!done1) { uv1 -= dir * kStepScale[i]; end1 = LumaAt(uv1) - lumaLocal; done1 = abs(end1) >= gradientScaled; }
        if (!done2) { uv2 += dir * kStepScale[i]; end2 = LumaAt(uv2) - lumaLocal; done2 = abs(end2) >= gradientScaled; }
    }

    float dist1 = horizontal ? (vUv.x - uv1.x) : (vUv.y - uv1.y);
    float dist2 = horizontal ? (uv2.x - vUv.x) : (uv2.y - vUv.y);
    bool nearer1 = dist1 < dist2;
    float dist = min(dist1, dist2);
    float edgeLength = dist1 + dist2;
    float pixelOffset = 0.5 - dist / edgeLength;

    // Only blend when the luma at the nearer end varies the right way.
    bool centreSmaller = lumaM < lumaLocal;
    bool correct = ((nearer1 ? end1 : end2) < 0.0) != centreSmaller;
    float offset = max(correct ? pixelOffset : 0.0, subpixelOffset);

    vec2 finalUv = vUv;
    if (horizontal) finalUv.y += offset * stepLength; else finalUv.x += offset * stepLength;
    outColor = vec4(textureLod(uScene, finalUv, 0.0).rgb, centre.a);
}
