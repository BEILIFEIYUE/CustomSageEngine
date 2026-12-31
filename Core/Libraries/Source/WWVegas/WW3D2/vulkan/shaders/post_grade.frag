#version 450
// The scene's grade (CustomSageEngine, R10.5): Red Alert 3's picture as its PostFX_Bloom and
// PostFX_LookupTable leave it, written for this backend.  The scene's colours back to
// linear, the bloom added (times its intensity), times the exposure, then Red Alert 3's
// resolve curve to the screen's colours -- c' = 6c, c' (1 + c' / 36) / (1 + c') -- in place
// of the gamma curve the scene's draws put them through, and a colour lookup table
// (a 3D table, here its slices one under the other) blended in.
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D scene;    // a copy of the scene
layout(set = 0, binding = 1) uniform sampler2D bloom;    // the summed glows (bilinear)
layout(set = 0, binding = 2) uniform sampler2D lut;      // size x size*size (bilinear)

layout(push_constant) uniform Params {
    vec4 glow;      // xy: pixels of the glow image per scene pixel; zw: 1 / its size
    vec4 glow2;     // xy: its size; z: the bloom's intensity (0: none); w: the exposure
    vec4 table;     // x: the table's size (0: none); y: how much of it (0..1); z: the curve (0 resolve, 1 none, 2 gamma)
    vec4 space;     // x: 1 = the scene keeps gamma-space colours (0: linear: an sRGB image, or a frame drawn in linear
                    // colours into a scene of floats); y: 1 = the scene's image is sRGB-encoded
} pc;

vec3 tableAt(vec3 c)
{
    const float n = pc.table.x;
    const vec3 p = clamp(c * n - 0.5, vec3(0.0), vec3(n - 1.0));
    const float z0 = floor(p.z), z1 = min(z0 + 1.0, n - 1.0), f = p.z - z0;
    const vec2 inSlice = p.xy + 0.5;
    const vec3 a = texture(lut, vec2(inSlice.x / n, (z0 * n + inSlice.y) / (n * n))).rgb;
    const vec3 b = texture(lut, vec2(inSlice.x / n, (z1 * n + inSlice.y) / (n * n))).rgb;
    return mix(a, b, f);
}

void main()
{
    vec3 c = texelFetch(scene, ivec2(gl_FragCoord.xy), 0).rgb;
    // (R11) a scene of floats: nothing below 0, no NaN or infinity
    c = any(isnan(c)) || any(isinf(c)) ? vec3(0.0) : max(c, vec3(0.0));
    if (pc.space.x > 0.5) c = pow(max(c, vec3(0.0)), vec3(2.2));
    if (pc.glow2.z > 0.0) {
        const vec2 t = clamp(gl_FragCoord.xy * pc.glow.xy, vec2(0.5), pc.glow2.xy - 0.5);
        c += texture(bloom, t * pc.glow.zw).rgb * pc.glow2.z;
    }
    c *= pc.glow2.w;
    if (pc.table.z < 0.5) {
        const vec3 w = 6.0 * c;
        c = w * (1.0 + w / 36.0) / (1.0 + w);
    } else if (pc.table.z > 1.5) {
        c = pow(max(c, vec3(0.0)), vec3(1.0 / 2.2));
    }
    c = clamp(c, 0.0, 1.0);
    if (pc.table.x > 0.5) c = mix(c, tableAt(c), pc.table.y);
    if (pc.space.y > 0.5) c = pow(c, vec3(2.2));
    outColor = vec4(c, 1.0);
}
