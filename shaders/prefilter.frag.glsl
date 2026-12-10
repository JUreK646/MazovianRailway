// Prefiltrowana kostka odbic (GGX, filtrowane probkowanie waznosciowe).
#include "common.glsl"
#include "cube_common.glsl"
layout(binding = 0) uniform samplerCube tEnv;
in vec2 vUV;
uniform float uSize;
uniform float uRoughness;
uniform float uEnvSize;
out vec4 oColor;
float D_GGXp(float NoH, float a) { float a2 = a * a; float f = (NoH * a2 - NoH) * NoH + 1.0; return a2 / (PI * f * f); }
void main() {
    vec3 N = cubeDir(uFace, gl_FragCoord.xy / uSize);
    if (uRoughness <= 0.001) { oColor = vec4(textureLod(tEnv, N, 0.0).rgb, 1.0); return; }
    vec3 V = N;
    float a = uRoughness * uRoughness;
    vec3 sum = vec3(0.0);
    float wsum = 0.0;
    const uint NS = 64u;
    float saTexel = 4.0 * PI / (6.0 * uEnvSize * uEnvSize);
    for (uint i = 0u; i < NS; ++i) {
        vec2 Xi = hammersley(i, NS);
        vec3 H = importanceSampleGGX(Xi, a, N);
        vec3 L = normalize(2.0 * dot(V, H) * H - V);
        float NoL = dot(N, L);
        if (NoL > 0.0) {
            float NoH = saturate(dot(N, H));
            float pdf = D_GGXp(NoH, a) * 0.25 + 1e-4;
            float saSample = 1.0 / (float(NS) * pdf);
            float lod = max(0.5 * log2(saSample / saTexel) + 1.0, 0.0);
            sum += textureLod(tEnv, L, lod).rgb * NoL;
            wsum += NoL;
        }
    }
    oColor = vec4(sum / max(wsum, 1e-4), 1.0);
}
