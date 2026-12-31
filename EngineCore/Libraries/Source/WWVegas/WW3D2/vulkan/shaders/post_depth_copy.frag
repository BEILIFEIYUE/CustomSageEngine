#version 450
// (CustomSageEngine) A rectangle of the scene's depth buffer (z / w as it holds it, 0 near .. 1 far)
// copied into a texture of 32-bit floats, its top left at the texture's (VK8_CopySceneDepth):
// Red Alert 3's deferred passes rebuild each pixel's world position from it (the depth tint
// and the caustics below the water, UnderwaterDeferred.fx).
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D depthBuffer;

layout(push_constant) uniform Params {
    ivec4 params;    // xy: the rectangle's top left in the depth buffer (pixels); zw: its size
} pc;

void main()
{
    ivec2 at = clamp(ivec2(gl_FragCoord.xy) + pc.params.xy, ivec2(0), textureSize(depthBuffer, 0) - 1);
    outColor = vec4(texelFetch(depthBuffer, at, 0).r, 0.0, 0.0, 1.0);
}
