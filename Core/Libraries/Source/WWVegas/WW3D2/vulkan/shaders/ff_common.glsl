// Shared between ff.vert and ff.frag: the per-draw uniform block.
// Must match vk8::DrawUniforms in vk8_draw.cpp (std140).
layout(set = 0, binding = 0, std140) uniform DrawUniforms {
    layout(row_major) mat4 wvp;
    vec4  viewport;        // x, y: viewport origin; z, w: 2 / width, 2 / height
    vec4  depth;           // x: MinZ, y: 1 / (MaxZ - MinZ)
    uvec4 vflags;          // x: XYZRHW; y: has diffuse; z: has specular
    uvec4 texCoordSrc;     // per stage: which texture coordinate set it reads
    uvec4 colorOp[4];      // per stage: D3DTOP, arg1, arg2, arg0 (D3DTA)
    uvec4 alphaOp[4];
    uvec4 stageInfo[4];    // per stage: x = result goes to TEMP, y = texture bound
    vec4  textureFactor;   // D3DRS_TEXTUREFACTOR
    uvec4 pflags;          // x: alpha test D3DCMP (0 = off), y: alpha ref, z: specular enable
} u;
