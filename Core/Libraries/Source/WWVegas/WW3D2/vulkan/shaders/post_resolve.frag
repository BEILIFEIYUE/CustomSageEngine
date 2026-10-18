#version 450
// Puts the temporal AA history on the screen with contrast-adaptive sharpening
// (after AMD FidelityFX CAS): the accumulation over jittered frames averages
// each pixel over its whole area, which softens fine texture detail; this gives
// the detail back, sharpening less where the local contrast is already high so
// edges do not ring.
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D source;

layout(push_constant) uniform Params {
    vec4 params;     // x: sharpness 0..1 (0 = plain copy)
} pc;

void main()
{
    ivec2 size = textureSize(source, 0);
    ivec2 pix  = ivec2(gl_FragCoord.xy);
    vec3 c = clamp(texelFetch(source, pix, 0).rgb, 0.0, 1.0);
    if (pc.params.x > 0.0) {
        vec3 n = clamp(texelFetch(source, clamp(pix + ivec2(0, -1), ivec2(0), size - 1), 0).rgb, 0.0, 1.0);
        vec3 s = clamp(texelFetch(source, clamp(pix + ivec2(0, 1), ivec2(0), size - 1), 0).rgb, 0.0, 1.0);
        vec3 e = clamp(texelFetch(source, clamp(pix + ivec2(1, 0), ivec2(0), size - 1), 0).rgb, 0.0, 1.0);
        vec3 w = clamp(texelFetch(source, clamp(pix + ivec2(-1, 0), ivec2(0), size - 1), 0).rgb, 0.0, 1.0);
        vec3 lo = min(c, min(min(n, s), min(e, w)));
        vec3 hi = max(c, max(max(n, s), max(e, w)));
        // Room to the nearest limit, relative to the maximum: small where the
        // neighbourhood already spans a large range.
        vec3 amp  = sqrt(clamp(min(lo, 1.0 - hi) / max(hi, vec3(1e-4)), 0.0, 1.0));
        float peak = -1.0 / mix(8.0, 5.0, clamp(pc.params.x, 0.0, 1.0));
        vec3 wgt  = amp * peak;
        c = clamp((c + (n + s + e + w) * wgt) / (1.0 + 4.0 * wgt), 0.0, 1.0);
    }
    outColor = vec4(c, 1.0);
}
