#version 450
// Full motion vectors of the scene, for upscalers that need one per pixel (FSR,
// DLSS): for every scene pixel, where its surface was in the previous frame.
//
// The scene's motion target holds only the motion of moving objects; the motion
// of the camera is found here as in post_taa.frag, from the depth buffer and the
// cameras of both frames.  Both are added.
//
// Drawn over the scene's part of the images (render scale), one output pixel
// per scene pixel.  Output: the previous position minus the current one, in UV
// units of the window (0..1 over the window), without the jitter.
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outVelocity;

layout(set = 0, binding = 0) uniform sampler2D sceneColor;   // (unused; the TAA set layout)
layout(set = 0, binding = 1) uniform sampler2D sceneDepth;
layout(set = 0, binding = 2) uniform sampler2D historyColor; // (unused)
layout(set = 0, binding = 3) uniform sampler2D sceneMotion;  // scene pixels to where it was (moving objects)

// Same layout as post_taa.frag.
layout(push_constant) uniform Params {
    mat4 reproject;  // (u, v, depth, 1) this frame -> (u, v, depth, 1) * w in the previous frame
    vec4 frame;      // xy: 1 / window size, zw: this frame's jitter in scene pixels
    vec4 control;    // x: the previous camera is known
    vec4 debug;
    vec4 render;     // xy: scene pixels per window pixel, zw: scene size in pixels
} pc;

void main()
{
    ivec2 q = ivec2(gl_FragCoord.xy);                       // scene pixel
    float z = texelFetch(sceneDepth, q, 0).r;
    // The surface seen at this scene pixel: its sample was taken at the pixel
    // centre minus the jitter; in window pixels (centres on integers in both).
    vec2 window = (vec2(q) - pc.frame.zw) / pc.render.xy;
    vec2 uv = (window + 0.5) * pc.frame.xy;
    vec2 velocity = vec2(0.0);
    if (pc.control.x > 0.5) {
        vec4 prev = pc.reproject * vec4(uv, z, 1.0);
        vec2 prevUv = prev.w > 0.0 ? prev.xy / prev.w : uv;
        prevUv += texelFetch(sceneMotion, q, 0).xy / pc.render.zw;
        velocity = prevUv - uv;
    }
    outVelocity = vec4(velocity, 0.0, 0.0);
}
