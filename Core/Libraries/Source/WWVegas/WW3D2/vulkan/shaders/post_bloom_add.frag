#version 450
// The scene's grade (CustomSageEngine, R10.5): bloom, a level added to the next smaller one's
// result (bilinear) -- the glows of three sizes summed.
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D level;    // this image's size
layout(set = 0, binding = 1) uniform sampler2D smaller;

layout(push_constant) uniform Params {
    vec4 map;       // xy: pixels of the smaller image per pixel here; zw: 1 / its size
    vec4 opt;       // xy: its size
} pc;

void main()
{
    const vec2 p = clamp(gl_FragCoord.xy * pc.map.xy, vec2(0.5), pc.opt.xy - 0.5);
    outColor = texelFetch(level, ivec2(gl_FragCoord.xy), 0) + texture(smaller, p * pc.map.zw);
}
