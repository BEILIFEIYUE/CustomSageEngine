#version 450
// SMAA, pass 2 of 3: blending weights (own implementation of the orthogonal
// pattern part of Jimenez et al. 2012).
//
// For an edge on the pixel's top (left) side, search along it to both ends,
// look at the crossing edges there, and from that shape (L, Z or U) rebuild the
// silhouette line the staircase stands for.  The pixel's weight is the area
// between that line and the edge inside the pixel, on either side.  SMAA
// precomputes these areas into a lookup texture; here they are computed
// directly (same formulas), so no lookup texture is needed.
//
// Output: x, y = weights of the top edge (this pixel / the pixel above);
//         z, w = weights of the left edge (this pixel / the pixel to the left).
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outWeights;

layout(set = 0, binding = 0) uniform sampler2D edgesTex;   // x: left edge, y: top edge

const int   kMaxSearch = 32;           // pixels to each side
const float kSmoothMaxDistance = 32.0; // U shapes shorter than this are rounded

ivec2 g_size;

vec2 edgesAt(ivec2 q)
{
    if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, g_size))) return vec2(0.0);
    return texelFetch(edgesTex, q, 0).rg;
}

// Area of the pixel span [x, x + 1] between the line p1-p2 and the edge (y = 0):
// .x below the edge (y < 0, this pixel's side), .y above it.
vec2 lineArea(vec2 p1, vec2 p2, float x)
{
    vec2 d = p2 - p1;
    float x1 = x, x2 = x + 1.0;
    bool inside = (x1 >= p1.x && x1 < p2.x) || (x2 > p1.x && x2 <= p2.x);
    if (!inside) return vec2(0.0);
    float y1 = p1.y + d.y * (x1 - p1.x) / d.x;
    float y2 = p1.y + d.y * (x2 - p1.x) / d.x;
    bool trapezoid = (y1 >= 0.0) == (y2 >= 0.0) || abs(y1) < 1e-4 || abs(y2) < 1e-4;
    if (trapezoid) {
        float a = (y1 + y2) * 0.5;
        return a < 0.0 ? vec2(-a, 0.0) : vec2(0.0, a);
    }
    // The line crosses the edge inside the span: two triangles.
    float xc = -p1.y * d.x / d.y + p1.x;
    float f  = fract(xc);
    float a1 = xc > p1.x ? y1 * f * 0.5 : 0.0;
    float a2 = xc < p2.x ? y2 * (1.0 - f) * 0.5 : 0.0;
    float a  = abs(a1) > abs(a2) ? a1 : -a2;
    return a < 0.0 ? vec2(abs(a1), abs(a2)) : vec2(abs(a2), abs(a1));
}

// Short U shapes get a rounder (larger) area.
vec2 smoothU(float d, vec2 a1, vec2 a2)
{
    float t = clamp(d / kSmoothMaxDistance, 0.0, 1.0);
    vec2 b1 = sqrt(a1 * 2.0) * 0.5;
    vec2 b2 = sqrt(a2 * 2.0) * 0.5;
    return mix(b1, a1, t) + mix(b2, a2, t);
}

// pattern bits: 1 = crossing edge at the start, on this pixel's side ("down");
// 2 = at the end, this side; 4 = at the start, the other side ("up"); 8 = end, other side.
// left / right: pixels from this one to the start / end of the edge.
vec2 orthoArea(int pattern, float left, float right)
{
    const float up = 0.5, down = -0.5;
    float d = left + right + 1.0;
    vec2 s = vec2(0.0, 0.0), m = vec2(d * 0.5, 0.0);
    switch (pattern) {
        case 1:  return left <= right ? lineArea(vec2(0.0, down), m, left) : vec2(0.0);
        case 2:  return left >= right ? lineArea(m, vec2(d, down), left) : vec2(0.0);
        case 3:  return smoothU(d, lineArea(vec2(0.0, down), m, left), lineArea(m, vec2(d, down), left));
        case 4:  return left <= right ? lineArea(vec2(0.0, up), m, left) : vec2(0.0);
        case 6:  return lineArea(vec2(0.0, up), vec2(d, down), left);
        case 7:  return lineArea(vec2(0.0, up), vec2(d, down), left);
        case 8:  return left >= right ? lineArea(m, vec2(d, up), left) : vec2(0.0);
        case 9:  return lineArea(vec2(0.0, down), vec2(d, up), left);
        case 11: return lineArea(vec2(0.0, down), vec2(d, up), left);
        case 12: return smoothU(d, lineArea(vec2(0.0, up), m, left), lineArea(m, vec2(d, up), left));
        case 13: return lineArea(vec2(0.0, down), vec2(d, up), left);
        case 14: return lineArea(vec2(0.0, up), vec2(d, down), left);
        default: return s;     // 0, 5, 10, 15: no shape to rebuild
    }
}

void main()
{
    g_size = textureSize(edgesTex, 0);
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec2 e = edgesAt(p);
    vec4 weights = vec4(0.0);

    if (e.y > 0.5) {
        // Edge on the top: runs horizontally between this row and the one above.
        int dl = 0, dr = 0;
        bool endL = false, endR = false;
        for (int i = 1; i <= kMaxSearch; ++i) {
            ivec2 q = p - ivec2(i, 0);
            ivec2 b = q + ivec2(1, 0);                        // the boundary crossed is b's left side
            if (edgesAt(b).x > 0.5 || edgesAt(b + ivec2(0, -1)).x > 0.5 || edgesAt(q).y < 0.5) { endL = true; break; }
            dl = i;
        }
        for (int i = 1; i <= kMaxSearch; ++i) {
            ivec2 q = p + ivec2(i, 0);
            if (edgesAt(q).x > 0.5 || edgesAt(q + ivec2(0, -1)).x > 0.5 || edgesAt(q).y < 0.5) { endR = true; break; }
            dr = i;
        }
        ivec2 start = p - ivec2(dl, 0);             // first pixel of the edge
        ivec2 after = p + ivec2(dr + 1, 0);         // first pixel past it
        int pattern = 0;          // an end past the search limit has no known crossing
        if (endL) {
            if (edgesAt(start).x > 0.5)                pattern |= 1;
            if (edgesAt(start + ivec2(0, -1)).x > 0.5) pattern |= 4;
        }
        if (endR) {
            if (edgesAt(after).x > 0.5)                pattern |= 2;
            if (edgesAt(after + ivec2(0, -1)).x > 0.5) pattern |= 8;
        }
        weights.xy = orthoArea(pattern, float(dl), float(dr));
    }

    if (e.x > 0.5) {
        // Edge on the left: runs vertically between this column and the one to the left.
        int du = 0, dd = 0;
        bool endU = false, endD = false;
        for (int i = 1; i <= kMaxSearch; ++i) {
            ivec2 q = p - ivec2(0, i);
            ivec2 b = q + ivec2(0, 1);                        // the boundary crossed is b's top side
            if (edgesAt(b).y > 0.5 || edgesAt(b + ivec2(-1, 0)).y > 0.5 || edgesAt(q).x < 0.5) { endU = true; break; }
            du = i;
        }
        for (int i = 1; i <= kMaxSearch; ++i) {
            ivec2 q = p + ivec2(0, i);
            if (edgesAt(q).y > 0.5 || edgesAt(q + ivec2(-1, 0)).y > 0.5 || edgesAt(q).x < 0.5) { endD = true; break; }
            dd = i;
        }
        ivec2 start = p - ivec2(0, du);
        ivec2 after = p + ivec2(0, dd + 1);
        int pattern = 0;
        if (endU) {
            if (edgesAt(start).y > 0.5)                pattern |= 1;
            if (edgesAt(start + ivec2(-1, 0)).y > 0.5) pattern |= 4;
        }
        if (endD) {
            if (edgesAt(after).y > 0.5)                pattern |= 2;
            if (edgesAt(after + ivec2(-1, 0)).y > 0.5) pattern |= 8;
        }
        weights.zw = orthoArea(pattern, float(du), float(dd));
    }

    outWeights = weights;
}
