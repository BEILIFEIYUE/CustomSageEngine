#version 450
// Debug view of the full motion vectors (VK8_MV_DEBUG=1): the scene greyed out,
// red / green by the horizontal / vertical motion in window pixels (full at 8).
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D velocity;
layout(set = 0, binding = 1) uniform sampler2D scene;

layout(push_constant) uniform Params {
    vec4 render;     // xy: scene pixels per window pixel, zw: window size in pixels
} pc;

void main()
{
    ivec2 pix = ivec2(gl_FragCoord.xy);
    ivec2 q   = ivec2(vec2(pix) * pc.render.xy);            // the scene pixel under this window pixel
    vec2 mv   = texelFetch(velocity, q, 0).xy * pc.render.zw;
    float grey = dot(texelFetch(scene, q, 0).rgb, vec3(0.3, 0.59, 0.11)) * 0.4;
    outColor = vec4(grey + clamp(abs(mv.x) / 8.0, 0.0, 1.0), grey + clamp(abs(mv.y) / 8.0, 0.0, 1.0), grey, 1.0);
}
