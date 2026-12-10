// TAA: reprojekcja (wektory ruchu + kamera dla nieba), Catmull-Rom, przycinanie wariancji w YCoCg.
#include "common.glsl"
layout(binding = 0) uniform sampler2D tCurrent;
layout(binding = 1) uniform sampler2D tHistory;
layout(binding = 2) uniform sampler2D tVelocity;
layout(binding = 3) uniform sampler2D tDepth;
uniform float uReset;
uniform float uFeedback;
in vec2 vUV;
out vec4 oColor;

vec3 toYCoCg(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 fromYCoCg(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
vec3 tmap(vec3 c) { return c / (1.0 + luminance(c)); }
vec3 itmap(vec3 c) { return c / max(1.0 - luminance(c), 1e-4); }

vec3 sampleHistory(vec2 uv) {
    vec2 sz = uScreen.xy;
    vec2 pos = uv * sz;
    vec2 tc = floor(pos - 0.5) + 0.5;
    vec2 f = pos - tc;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 tc0 = (tc - 1.0) / sz, tc3 = (tc + 2.0) / sz, tc12 = (tc + w2 / w12) / sz;
    vec3 r = vec3(0.0);
    r += textureLod(tHistory, vec2(tc12.x, tc0.y), 0.0).rgb * (w12.x * w0.y);
    r += textureLod(tHistory, vec2(tc0.x, tc12.y), 0.0).rgb * (w0.x * w12.y);
    r += textureLod(tHistory, vec2(tc12.x, tc12.y), 0.0).rgb * (w12.x * w12.y);
    r += textureLod(tHistory, vec2(tc3.x, tc12.y), 0.0).rgb * (w3.x * w12.y);
    r += textureLod(tHistory, vec2(tc12.x, tc3.y), 0.0).rgb * (w12.x * w3.y);
    float ws = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(r / ws, 0.0);
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 mx = ivec2(uScreen.xy) - 1;
    vec3 cur = texelFetch(tCurrent, p, 0).rgb;
    if (uReset > 0.5) { oColor = vec4(cur, 1.0); return; }
    // najblizsza glebokosc w 3x3 (odwrocone Z: max)
    float bestD = -1.0;
    ivec2 bestP = p;
    vec3 m1 = vec3(0.0), m2 = vec3(0.0);
    vec3 mn = vec3(1e9), mxv = vec3(-1e9);
    const ivec2 offs[5] = ivec2[5](ivec2(0, 0), ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));
    for (int k = 0; k < 5; ++k)
        {
            ivec2 q = clamp(p + offs[k], ivec2(0), mx);
            float d = texelFetch(tDepth, q, 0).r;
            if (d > bestD) { bestD = d; bestP = q; }
            vec3 c = toYCoCg(tmap(texelFetch(tCurrent, q, 0).rgb));
            m1 += c;
            m2 += c * c;
            mn = min(mn, c);
            mxv = max(mxv, c);
        }
    vec2 uv = (vec2(p) + 0.5) * uScreen.zw;
    vec2 vel;
    if (bestD <= 0.0) {
        // niebo: tylko obrot kamery
        vec4 w = uInvViewProj * vec4(uv * 2.0 - 1.0, 0.5, 1.0);
        vec3 dir = w.xyz / w.w - uCamPos.xyz;
        vec4 pc = uPrevViewProjNJ * vec4(dir, 0.0);
        vec4 cc = uViewProjNJ * vec4(dir, 0.0);
        vel = (cc.xy / cc.w - pc.xy / pc.w) * 0.5;
    } else {
        vel = texelFetch(tVelocity, bestP, 0).rg;
    }
    vec2 puv = uv - vel;
    vec3 mean = m1 / 5.0;
    vec3 sigma = sqrt(max(m2 / 5.0 - mean * mean, 0.0));
    float velPx = length(vel * uScreen.xy);
    float gamma = mix(1.25, 0.85, saturate(velPx / 12.0));
    vec3 lo = max(mn, mean - gamma * sigma), hi = min(mxv, mean + gamma * sigma);
    vec3 curY = toYCoCg(tmap(cur));
    if (any(lessThan(puv, vec2(0.0))) || any(greaterThan(puv, vec2(1.0)))) { oColor = vec4(cur, 1.0); return; }
    vec3 hist = toYCoCg(tmap(sampleHistory(puv)));
    // przyciecie do AABB (w strone sredniej)
    vec3 c = 0.5 * (hi + lo), e = 0.5 * (hi - lo) + 1e-5;
    vec3 v = hist - c;
    vec3 a = abs(v / e);
    float ma = max(a.x, max(a.y, a.z));
    if (ma > 1.0) hist = c + v / ma;
    float fb = uFeedback;
    fb = mix(fb, 0.8, saturate(velPx / 30.0));
    vec3 res = mix(curY, hist, fb);
    oColor = vec4(max(itmap(fromYCoCg(res)), 0.0), 1.0);
}
