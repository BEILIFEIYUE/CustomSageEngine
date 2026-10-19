#version 450
// Temporal anti-aliasing.
//
// Every frame the scene is drawn with a different sub-pixel offset (jitter);
// this pass blends it into a history that holds the previous frames, moved to
// where they are seen now.  The move is found from the depth buffer and the
// cameras of both frames (world points that stand still), plus the motion that
// moving objects wrote into the motion target, and the history is
// clipped to the colours around the pixel this frame, so what does not fit --
// things that moved, appeared or were uncovered -- is replaced by the current
// frame instead of leaving a trail.
//
// Inputs: this frame's scene colour, depth and motion, the previous history.
// Output: the new history (also what goes on the screen, via post_resolve).
//
// Render scale (TAAU): the scene may be drawn smaller than the window, into the
// top-left part of the scene images (render.zw pixels); the history is at the
// window's size.  Each window pixel then takes the scene samples around the
// point it covers, weighted by their distance to it, and the jitter moves the
// samples over the window pixels from frame to frame, so the history gathers
// the full resolution.
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D sceneColor;
layout(set = 0, binding = 1) uniform sampler2D sceneDepth;
layout(set = 0, binding = 2) uniform sampler2D historyColor;
layout(set = 0, binding = 3) uniform sampler2D sceneMotion;   // pixels to where it was (moving objects)

layout(push_constant) uniform Params {
    // (u, v, depth, 1) of a pixel this frame -> (u, v, depth, 1) * w of the same
    // world point in the previous frame (column vectors; u, v in 0..1)
    mat4 reproject;
    vec4 frame;      // xy: 1 / size, zw: this frame's jitter in pixels
    vec4 control;    // x: history usable, y: weight of the current frame, z: clip box size (sigmas),
                     // w: reconstruction filter falloff (0 = none)
    vec4 debug;      // x: 1 = show the motion target instead (VK8_TAA_DEBUG)
    vec4 render;     // xy: scene pixels per window pixel (1, 1 = no render scale), zw: scene size in pixels
} pc;

vec3 toYCoCg(vec3 c)
{
    return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25)));
}

vec3 fromYCoCg(vec3 c)
{
    return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z);
}

// Catmull-Rom filtered history from five bilinear taps (the corner taps are
// dropped; their weights are tiny).  Keeps the history sharp while it moves.
vec3 sampleHistory(vec2 uv)
{
    vec2 size = vec2(textureSize(historyColor, 0));
    vec2 pos  = uv * size;
    vec2 t1   = floor(pos - 0.5) + 0.5;
    vec2 f    = pos - t1;
    vec2 w0   = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1   = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2   = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3   = f * f * (-0.5 + 0.5 * f);
    vec2 w12  = w1 + w2;
    vec2 t0   = (t1 - 1.0) / size;
    vec2 t3   = (t1 + 2.0) / size;
    vec2 t12  = (t1 + w2 / w12) / size;
    vec3 r = vec3(0.0);
    float wsum = 0.0, w;
    w = w12.x * w0.y;  r += textureLod(historyColor, vec2(t12.x, t0.y), 0.0).rgb * w;  wsum += w;
    w = w0.x * w12.y;  r += textureLod(historyColor, vec2(t0.x, t12.y), 0.0).rgb * w;  wsum += w;
    w = w12.x * w12.y; r += textureLod(historyColor, vec2(t12.x, t12.y), 0.0).rgb * w; wsum += w;
    w = w3.x * w12.y;  r += textureLod(historyColor, vec2(t3.x, t12.y), 0.0).rgb * w;  wsum += w;
    w = w12.x * w3.y;  r += textureLod(historyColor, vec2(t12.x, t3.y), 0.0).rgb * w;  wsum += w;
    return max(r / wsum, vec3(0.0));
}

// Moves 'c' towards the box centre until it lies inside the box.
vec3 clipToBox(vec3 lo, vec3 hi, vec3 c)
{
    vec3 center = 0.5 * (lo + hi);
    vec3 extent = 0.5 * (hi - lo) + 1e-4;
    vec3 v = c - center;
    vec3 a = abs(v / extent);
    float m = max(a.x, max(a.y, a.z));
    return m > 1.0 ? center + v / m : c;
}

void main()
{
    ivec2 outPix = ivec2(gl_FragCoord.xy);            // window pixel (history)
    ivec2 size   = ivec2(pc.render.zw);               // scene pixels in use
    bool  scaled = pc.render.x < 1.0 || pc.render.y < 1.0;
    // This window pixel's centre in scene pixels (pixel centres on integers in
    // both), and the scene sample nearest to it (a sample was taken at its pixel
    // centre minus the jitter).  Without render scale: the same pixel.
    vec2  center = vec2(outPix) * pc.render.xy;
    ivec2 pix    = scaled ? clamp(ivec2(floor(center + pc.frame.zw + 0.5)), ivec2(0), size - 1) : outPix;

    // 3x3 neighbourhood of this frame: colour statistics for the clip box, the
    // closest depth (so moving edges are reprojected with the object in front)
    // and the current colour at the pixel centre.  The samples were taken at
    // their pixel centre minus the jitter; with a filter (control.w > 0) they
    // are weighted by their distance to this pixel's centre, which steadies the
    // result, otherwise the pixel's own sample is used as it is (sharpest).
    // With render scale the filter is always used, with distances in window
    // pixels, and the current frame counts for less where its nearest sample is
    // far from the pixel (the history holds the detail gathered over the frames).
    vec3 m1 = vec3(0.0), m2 = vec3(0.0);
    vec3 lo = vec3(1e9), hi = vec3(-1e9);
    vec3 filtered = vec3(0.0);
    float wsum = 0.0, wmax = 0.0;
    float closest = 1.0;
    ivec2 closestPix = pix;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            ivec2 q = clamp(pix + ivec2(x, y), ivec2(0), size - 1);
            vec3 c = toYCoCg(texelFetch(sceneColor, q, 0).rgb);
            m1 += c;
            m2 += c * c;
            lo = min(lo, c);
            hi = max(hi, c);
            vec2 d = vec2(pix + ivec2(x, y)) - pc.frame.zw - center;
            if (scaled) d /= pc.render.xy;
            float w = exp(-pc.control.w * dot(d, d));
            filtered += c * w;
            wsum += w;
            wmax = max(wmax, w);
            float z = texelFetch(sceneDepth, q, 0).r;
            if (z < closest) { closest = z; closestPix = q; }
        }
    }
    vec3 current = (pc.control.w > 0.0 || scaled) ? filtered / max(wsum, 1e-6)
                                                  : toYCoCg(texelFetch(sceneColor, pix, 0).rgb);

    vec3 result = current;
    if (pc.control.x > 0.5) {
        vec2 uv = (vec2(outPix) + 0.5) * pc.frame.xy;
        vec4 prev = pc.reproject * vec4(uv, closest, 1.0);
        vec2 prevUv = prev.w > 0.0 ? prev.xy / prev.w : vec2(-1.0);
        prevUv += texelFetch(sceneMotion, closestPix, 0).xy / pc.render.zw;   // motion in scene pixels
        if (all(greaterThanEqual(prevUv, vec2(0.0))) && all(lessThanEqual(prevUv, vec2(1.0)))) {
            vec3 history = toYCoCg(sampleHistory(prevUv));

            // Clip box: mean +- k standard deviations, inside the min/max box.
            vec3 mean  = m1 / 9.0;
            vec3 sigma = sqrt(max(m2 / 9.0 - mean * mean, vec3(0.0)));
            vec3 boxLo = max(lo, mean - pc.control.z * sigma);
            vec3 boxHi = min(hi, mean + pc.control.z * sigma);
            history = clipToBox(boxLo, boxHi, history);

            // Lean more on the current frame while the image moves (the history
            // softens a little every time it is resampled), and weigh both by
            // inverse brightness so single bright samples do not flicker.
            float motion = length((prevUv - uv) / pc.frame.xy);
            float alpha  = clamp(pc.control.y + 0.15 * clamp(motion / 16.0, 0.0, 1.0), 0.0, 1.0);
            if (scaled) alpha *= max(wmax, 0.25);
            float wc = alpha / (1.0 + current.x);
            float wh = (1.0 - alpha) / (1.0 + history.x);
            result = (current * wc + history * wh) / (wc + wh);
        }
    }
    outColor = vec4(max(fromYCoCg(result), vec3(0.0)), 1.0);
    if (pc.debug.x > 0.5) {
        // Moving objects: red/green by the size of their motion; the rest dimmed.
        vec2 m = texelFetch(sceneMotion, pix, 0).xy;
        float grey = dot(texelFetch(sceneColor, pix, 0).rgb, vec3(0.3, 0.59, 0.11)) * 0.4;
        outColor = vec4(grey + clamp(abs(m.x) / 4.0, 0.0, 1.0), grey + clamp(abs(m.y) / 4.0, 0.0, 1.0), grey, 1.0);
    }
}
