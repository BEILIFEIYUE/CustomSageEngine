#version 450
// Selection outlines (CustomSageEngine, R10.4), the first of two passes: Red Alert 3's way of
// outlining what is selected or under the mouse, written for this backend.  The scene's
// draws marked those pixels in the stencil buffer (VK8_OUTLINE_* in the bits 0xC0);
// here every marked pixel stands for its colour (selected: 1, 0.713, 0; under the
// mouse: white; under the mouse to be attacked: red; nothing: transparent black) and
// this pass blurs that picture into a smaller image: each of its pixels is four
// bilinear samples of it, diagonally a pixel and a half of the scene away, summed and
// made five times stronger (clamped), so a pixel near anything marked is fully that
// colour and the colour fades out over a few pixels further away.
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform usampler2D marks;   // the stencil aspect of the depth buffer

layout(push_constant) uniform Params {
    vec4 size;      // xy: scene pixels per pixel of this image; zw: the scene's size in pixels
    vec4 shape;     // x: the samples' distance in scene pixels; y: the strength
} pc;

vec4 fill(ivec2 p)
{
    if (p.x < 0 || p.y < 0 || p.x >= int(pc.size.z) || p.y >= int(pc.size.w)) return vec4(0.0);
    const uint m = texelFetch(marks, p, 0).r & 0xC0u;
    if (m == 0xC0u) return vec4(1.0, 0.0, 0.0, 1.0);
    if (m == 0x80u) return vec4(1.0, 1.0, 1.0, 1.0);
    if (m == 0x40u) return vec4(1.0, 0.713, 0.0, 1.0);
    return vec4(0.0);
}

// the marked colours at a point of the scene (pixel centres at i + 0.5), filtered bilinearly
vec4 fillAt(vec2 q)
{
    const vec2 f = q - 0.5;
    const ivec2 i = ivec2(floor(f));
    const vec2 t = f - vec2(i);
    return mix(mix(fill(i), fill(i + ivec2(1, 0)), t.x),
               mix(fill(i + ivec2(0, 1)), fill(i + ivec2(1, 1)), t.x), t.y);
}

void main()
{
    const vec2 c = gl_FragCoord.xy * pc.size.xy;   // this pixel's centre in the scene
    const float d = pc.shape.x;
    const vec4 sum = fillAt(c + vec2(-d, -d)) + fillAt(c + vec2(-d, d)) +
                     fillAt(c + vec2(d, -d)) + fillAt(c + vec2(d, d));
    outColor = clamp(pc.shape.y * 0.25 * sum, 0.0, 1.0);
}
