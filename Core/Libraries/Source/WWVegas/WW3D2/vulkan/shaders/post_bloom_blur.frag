#version 450
// The scene's grade (CustomSageEngine, R10.5): bloom, one direction of Red Alert 3's 11-tap
// Gaussian blur (binomial weights 1 9 36 84 126 | 126 84 36 9 1, five bilinear samples).
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D source;

layout(push_constant) uniform Params {
    vec4 map;       // xy: unused; zw: 1 / the image's size
    vec4 opt;       // xy: the direction (1, 0) or (0, 1); zw: the image's size
} pc;

vec4 at(vec2 p)
{
    p = clamp(p, vec2(0.5), pc.opt.zw - 0.5);
    return texture(source, p * pc.map.zw);
}

void main()
{
    const vec2 c = gl_FragCoord.xy;
    const vec2 d = pc.opt.xy;
    const float far = 4.0 - 9.0 / 10.0 * 0.5;      // between the taps of weights 1 and 9
    const float near = 2.0 - 84.0 / 120.0 * 0.5;   // between 36 and 84
    vec4 color = (at(c - far * d) + at(c + far * d)) * 10.0 +
                 (at(c - near * d) + at(c + near * d)) * 120.0 +
                 at(c) * 252.0;
    outColor = color / 512.0;
}
