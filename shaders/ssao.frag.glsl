// GTAO (polowa rozdzielczosci). Wyjscie: r = AO, g = liniowa glebokosc (do rozmycia i upsamplingu).
#include "common.glsl"
layout(binding = 0) uniform sampler2D tDepth;
layout(binding = 1) uniform sampler2D tNormal;
uniform vec4 uAO;   // x promien [m], y kierunki, z kroki, w maks. promien [px]
in vec2 vUV;
out vec2 oAO;

vec3 viewPosAt(vec2 uv) {
    float d = textureLod(tDepth, uv, 0.0).r;
    return viewFromDepth(uv, max(d, 1e-7));
}

void main() {
    ivec2 hp = ivec2(gl_FragCoord.xy);
    ivec2 fp = hp * 2 + ivec2(int(uMisc.x) & 1, (int(uMisc.x) >> 1) & 1);
    fp = min(fp, ivec2(uScreen.xy) - 1);
    float d = texelFetch(tDepth, fp, 0).r;
    if (d <= 0.0) { oAO = vec2(1.0, 1e6); return; }
    vec2 uv = (vec2(fp) + 0.5) * uScreen.zw;
    vec3 P = viewFromDepth(uv, d);
    vec3 N = octDecode(texelFetch(tNormal, fp, 0).rg);
    vec3 V = normalize(-P);
    float radius = uAO.x;
    float radiusPx = radius * uProj[1][1] * 0.5 * uScreen.y / max(-P.z, 1e-3);
    if (radiusPx < 1.5) { oAO = vec2(1.0, -P.z); return; }
    radiusPx = min(radiusPx, uAO.w);
    int slices = int(uAO.y), steps = int(uAO.z);
    float n1 = ign(vec2(hp) + uMisc.x * 7.13);
    float n2 = fract(n1 * 1.618 + ign(vec2(hp.yx) + uMisc.x * 3.7) );
    float falloffRange = 0.615 * radius;
    float falloffMul = -1.0 / falloffRange;
    float falloffAdd = (radius * (1.0 - 0.615)) / falloffRange + 1.0;
    float vis = 0.0;
    for (int sl = 0; sl < slices; ++sl) {
        float phi = (float(sl) + n1) / float(slices) * PI;
        vec2 omega = vec2(cos(phi), sin(phi));
        vec3 dirV = vec3(omega, 0.0);
        vec3 orthoDir = dirV - dot(dirV, V) * V;
        vec3 axis = normalize(cross(orthoDir, V));
        vec3 projN = N - axis * dot(N, axis);
        float projNLen = length(projN);
        float signN = sign(dot(orthoDir, projN));
        float cosN = saturate(dot(projN, V) / max(projNLen, 1e-4));
        float n = signN * acos(cosN);
        float hc0 = cos(n + PI * 0.5), hc1 = cos(n - PI * 0.5);
        float low0 = hc0, low1 = hc1;
        for (int st = 0; st < steps; ++st) {
            float s = (float(st) + n2) / float(steps);
            s = s * s;
            vec2 off = omega * s * radiusPx * uScreen.zw + omega * uScreen.zw * 1.5;
            vec3 S0 = viewPosAt(uv + off) - P;
            vec3 S1 = viewPosAt(uv - off) - P;
            float l0 = length(S0), l1 = length(S1);
            float c0 = dot(S0 / max(l0, 1e-5), V), c1 = dot(S1 / max(l1, 1e-5), V);
            float w0 = saturate(l0 * falloffMul + falloffAdd), w1 = saturate(l1 * falloffMul + falloffAdd);
            hc0 = max(hc0, mix(low0, c0, w0));
            hc1 = max(hc1, mix(low1, c1, w1));
        }
        float h0 = -acos(clamp(hc1, -1.0, 1.0));
        float h1 = acos(clamp(hc0, -1.0, 1.0));
        h0 = n + clamp(h0 - n, -PI * 0.5, PI * 0.5);
        h1 = n + clamp(h1 - n, -PI * 0.5, PI * 0.5);
        float sinN = sin(n);
        float a0 = (cosN + 2.0 * h0 * sinN - cos(2.0 * h0 - n)) * 0.25;
        float a1 = (cosN + 2.0 * h1 * sinN - cos(2.0 * h1 - n)) * 0.25;
        vis += projNLen * (a0 + a1);
    }
    vis = saturate(vis / float(slices));
    oAO = vec2(vis, -P.z);
}
