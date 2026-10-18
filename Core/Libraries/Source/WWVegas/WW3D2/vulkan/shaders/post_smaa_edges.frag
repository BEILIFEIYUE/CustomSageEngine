#version 450
// SMAA, pass 1 of 3: edge detection (own implementation of the algorithm in
// Jimenez et al., "SMAA: Enhanced Subpixel Morphological Antialiasing", 2012).
//
// An edge is a luma step to the left or top neighbour above the threshold.
// Local contrast adaptation drops weak edges next to much stronger ones (they
// are usually texture detail beside a real silhouette).
// Output: x = edge on the left side of the pixel, y = edge on its top side.
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outEdges;

layout(set = 0, binding = 0) uniform sampler2D scene;

layout(push_constant) uniform Params {
    vec4 params;     // x: threshold, y: local contrast adaptation factor
} pc;

float luma(ivec2 p, ivec2 size)
{
    return dot(texelFetch(scene, clamp(p, ivec2(0), size - 1), 0).rgb, vec3(0.2126, 0.7152, 0.0722));
}

void main()
{
    ivec2 size = textureSize(scene, 0);
    ivec2 p = ivec2(gl_FragCoord.xy);

    float L     = luma(p, size);
    float Lleft = luma(p + ivec2(-1, 0), size);
    float Ltop  = luma(p + ivec2(0, -1), size);
    vec2 delta = abs(L - vec2(Lleft, Ltop));
    vec2 edges = step(vec2(pc.params.x), delta);
    if (edges.x + edges.y == 0.0) {
        outEdges = vec4(0.0);
        return;
    }

    // Local contrast adaptation: the largest step around the pixel.
    float Lright  = luma(p + ivec2(1, 0), size);
    float Lbottom = luma(p + ivec2(0, 1), size);
    vec2 maxDelta = max(delta, abs(L - vec2(Lright, Lbottom)));
    float Lleftleft = luma(p + ivec2(-2, 0), size);
    float Ltoptop   = luma(p + ivec2(0, -2), size);
    maxDelta = max(maxDelta, abs(vec2(Lleft, Ltop) - vec2(Lleftleft, Ltoptop)));
    float finalDelta = max(maxDelta.x, maxDelta.y);
    edges *= step(vec2(finalDelta), pc.params.y * delta);

    outEdges = vec4(edges, 0.0, 0.0);
}
