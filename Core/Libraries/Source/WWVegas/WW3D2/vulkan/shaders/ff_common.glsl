// Shared between ff.vert and ff.frag: the per-draw uniform block.
// Must match vk8::DrawUniforms in vk8_draw.cpp (std140).
struct Light {
    vec4 diffuse, specular, ambient;
    vec4 posRange;         // camera-space position, range
    vec4 dirFalloff;       // camera-space direction (normalised), spot falloff
    vec4 atten;            // constant, linear, quadratic, D3DLIGHTTYPE
    vec4 spot;             // cos(theta / 2), cos(phi / 2)
};

layout(set = 0, binding = 0, std140) uniform DrawUniforms {
    layout(row_major) mat4 wvp;
    layout(row_major) mat4 wv;         // world*view: camera space for texture coordinate generation
    layout(row_major) mat4 texMat[4];  // D3DTS_TEXTUREn
    uvec4 texGen[4];       // per stage: x = D3DTSS_TCI_* mode, y = D3DTTFF_COUNTn (0 = off),
                           //            z = projected, w = floats in the source coordinate set
    vec4  viewport;        // x, y: viewport origin; z, w: 2 / width, 2 / height
    vec4  depth;           // x: MinZ, y: 1 / (MaxZ - MinZ)
    uvec4 vflags;          // x: XYZRHW; y: has diffuse; z: has specular; w: has normal
    uvec4 texCoordSrc;     // per stage: which texture coordinate set it reads
    uvec4 colorOp[4];      // per stage: D3DTOP, arg1, arg2, arg0 (D3DTA)
    uvec4 alphaOp[4];
    uvec4 stageInfo[4];    // per stage: x = result goes to TEMP, y = texture bound
    vec4  textureFactor;   // D3DRS_TEXTUREFACTOR
    uvec4 pflags;          // x: alpha test D3DCMP (0 = off), y: alpha ref, z: specular enable
    // Fixed-function lighting (D3DRS_LIGHTING), camera space
    uvec4 lflags;          // x: on, y: light count, z: D3DMCS sources (diffuse | ambient << 2 | specular << 4 | emissive << 6),
                           // w: colorVertex | localViewer << 1
    vec4  globalAmbient;
    vec4  matDiffuse, matAmbient, matSpecular, matEmissive;
    vec4  matPower;
    Light lights[8];
    uvec4 skin;            // indexed vertex blending: x, y = matrix address (low, high), z = matrix count (0 = off)
    // Temporal AA motion of a moving object: where its vertices were in the previous frame.
    layout(row_major) mat4 motionWvp;  // previous world * view * projection (rigid objects)
    uvec4 motion;          // x: 0 = did not move, 1 = motionWvp, 2 = previous blend matrices at y, z (low, high)
} u;
