#version 450
// The scene's grade (CustomSageEngine, R10.5): bloom, downsampling -- Red Alert 3's PostFX_Bloom
// behaviour, written for this backend.  A box filter of bilinear samples two source
// pixels apart (halfKernel x halfKernel of them, covering 2 halfKernel source pixels
// each way).  The first step (from the scene) also keeps only the bright parts: with
// i = 0.3 (r + g + b) of the linear colour, the colour times (i - 0.11)^2 / i above
// 0.11, nothing below.
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D source;

layout(push_constant) uniform Params {
    vec4 map;       // xy: source pixels per pixel of this image; zw: 1 / the source image's size
    vec4 opt;       // x: halfKernel; y: 0 = plain, 1 = from the scene (gamma-space colours), 2 = from the scene (linear);
                    // zw: the part of the source used, in its pixels
} pc;

vec4 at(vec2 p)    // p: source pixels
{
    p = clamp(p, vec2(0.5), pc.opt.zw - 0.5);
    const vec4 v = texture(source, p * pc.map.zw);
    // (R11) a scene of floats may hold what no 8-bit one could: nothing below 0, no NaN or infinity spread by the blur
    return any(isnan(v)) || any(isinf(v)) ? vec4(0.0) : max(v, vec4(0.0));
}

void main()
{
    const vec2 c = gl_FragCoord.xy * pc.map.xy;
    const int h = int(pc.opt.x);
    vec4 sum = vec4(0.0);
    for (int j = -(h - 1); j <= h - 1; j += 2)
        for (int i = -(h - 1); i <= h - 1; i += 2)
            sum += at(c + vec2(i, j));
    vec4 color = sum / float(h * h);
    if (pc.opt.y > 0.5) {
        if (pc.opt.y < 1.5) color.rgb = pow(max(color.rgb, vec3(0.0)), vec3(2.2));
        const float intensity = dot(color.rgb, vec3(0.3));
        const float bloomed = intensity > 0.11 ? (intensity - 0.11) * (intensity - 0.11) : 0.0;
        color.rgb *= bloomed / (intensity + 0.0001);
        color.a = 1.0;
    }
    outColor = color;
}
