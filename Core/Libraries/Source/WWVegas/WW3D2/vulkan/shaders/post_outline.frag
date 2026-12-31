#version 450
// Selection outlines (CustomSageEngine, R10.4), the second of two passes: the blurred image of
// the marked colours (post_outline_blur.frag) blended over the scene by its alpha, only
// where nothing is marked -- the glow lies around what is selected, not over it.
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D glow;     // the blurred image (bilinear)
layout(set = 0, binding = 1) uniform usampler2D marks;   // the stencil aspect of the depth buffer

layout(push_constant) uniform Params {
    vec4 map;       // xy: pixels of the blurred image per scene pixel; zw: 1 / the blurred image's size
    vec4 area;      // xy: the part of the blurred image written, in its pixels; z: 1 = the scene keeps gamma-space colours
} pc;

void main()
{
    const ivec2 pix = ivec2(gl_FragCoord.xy);
    if ((texelFetch(marks, pix, 0).r & 0xC0u) != 0u) discard;
    // (inside the written part: the rest of the image is undefined)
    const vec2 t = clamp(gl_FragCoord.xy * pc.map.xy, vec2(0.5), pc.area.xy - 0.5);
    const vec4 g = texture(glow, t * pc.map.zw);
    if (g.a <= 0.0) discard;
    // Red Alert 3 blends linear colours, colour * a + scene * (1 - a), and turns the sum
    // into the screen's.  A scene of gamma-space colours: each of the two parts turned
    // (exact where the other is black), added as premultiplied (ONE, ONE_MINUS_SRC_ALPHA).
    vec3 c = g.rgb * g.a;
    float keep = 1.0 - g.a;
    if (pc.area.z > 0.5) {
        c = pow(c, vec3(1.0 / 2.2));
        keep = pow(keep, 1.0 / 2.2);
    }
    outColor = vec4(c, 1.0 - keep);
}
