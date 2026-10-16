#version 450
// Fixed-function emulation, M1 subset: position + optional diffuse colour.
//
// D3D8 conventions this shader reproduces:
//   * row-vector maths: v' = v * World * View * Projection, matrices row-major;
//   * D3D clip space has +Y up, Vulkan framebuffers have +Y down, so Y flips;
//   * D3D8 pixel centres sit on integer coordinates, Vulkan's on +0.5, so the
//     whole image is moved by half a pixel to land on the same pixels;
//   * D3DFVF_XYZRHW vertices are already in window pixels, with 1/w in .w.

layout(location = 0) in vec4 inPosition;   // XYZ (w = 1 implicitly) or XYZRHW
layout(location = 1) in vec4 inDiffuse;    // D3DCOLOR via B8G8R8A8_UNORM

layout(push_constant) uniform PushConstants {
    layout(row_major) mat4 wvp;
    vec4  viewport;   // x, y: viewport origin; z, w: 2 / width, 2 / height
    vec4  depth;      // x: MinZ, y: 1 / (MaxZ - MinZ)
    uvec4 flags;      // x: pre-transformed (XYZRHW); y: has diffuse
} pc;

layout(location = 0) out vec4 outColor;

void main()
{
    vec4 clip;
    if (pc.flags.x != 0u) {
        vec2  ndc = (inPosition.xy + 0.5 - pc.viewport.xy) * pc.viewport.zw - 1.0;
        float z   = (inPosition.z - pc.depth.x) * pc.depth.y;
        float w   = inPosition.w != 0.0 ? 1.0 / inPosition.w : 1.0;
        clip = vec4(ndc * w, z * w, w);
    } else {
        clip = inPosition * pc.wvp;
        clip.y = -clip.y;
        clip.xy += pc.viewport.zw * 0.5 * clip.w;
    }
    gl_Position = clip;
    outColor = pc.flags.y != 0u ? inDiffuse : vec4(1.0);
}
