#version 450
// SMAA, pass 3 of 3: neighbourhood blending (own implementation, Jimenez et al.
// 2012).  Each pixel mixes with the neighbour across its strongest edge by the
// weights of pass 2 -- its own top / left edges and the right / bottom
// neighbours' left / top edges -- using one bilinear fetch per direction.
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D scene;        // linear filtering
layout(set = 0, binding = 1) uniform sampler2D weightsTex;

layout(push_constant) uniform Params {
    vec4 params;     // xy: 1 / size
} pc;

void main()
{
    ivec2 size = textureSize(scene, 0);
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec2 rt = pc.params.xy;
    vec2 uv = (vec2(p) + 0.5) * rt;

    vec4 own = texelFetch(weightsTex, p, 0);
    vec4 a;
    a.x = p.x + 1 < size.x ? texelFetch(weightsTex, p + ivec2(1, 0), 0).w : 0.0;   // towards the right
    a.y = p.y + 1 < size.y ? texelFetch(weightsTex, p + ivec2(0, 1), 0).y : 0.0;   // towards the bottom
    a.z = own.z;                                                                  // towards the left
    a.w = own.x;                                                                  // towards the top

    if (dot(a, vec4(1.0)) < 1e-5) {
        outColor = vec4(texelFetch(scene, p, 0).rgb, 1.0);
        return;
    }
    bool horizontal = max(a.x, a.z) > max(a.y, a.w);
    vec4 offset = horizontal ? vec4(a.x, 0.0, -a.z, 0.0) : vec4(0.0, a.y, 0.0, -a.w);
    vec2 weight = horizontal ? a.xz : a.yw;
    weight /= dot(weight, vec2(1.0));
    vec3 c = weight.x * textureLod(scene, uv + offset.xy * rt, 0.0).rgb +
             weight.y * textureLod(scene, uv + offset.zw * rt, 0.0).rgb;
    outColor = vec4(c, 1.0);
}
