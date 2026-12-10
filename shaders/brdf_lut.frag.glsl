// LUT split-sum: (A, B) takie, ze E_spec = F0*A + B.
#include "common.glsl"
#include "cube_common.glsl"
in vec2 vUV;
out vec2 oLut;
float V_SmithCorr(float NoV, float NoL, float a) {
    float a2 = a * a;
    float v = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float l = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / (v + l);
}
void main() {
    float NoV = max(vUV.x, 1e-3);
    float rough = vUV.y;
    float a = rough * rough;
    vec3 V = vec3(sqrt(1.0 - NoV * NoV), 0.0, NoV);
    vec3 N = vec3(0, 0, 1);
    float A = 0.0, B = 0.0;
    const uint NS = 512u;
    for (uint i = 0u; i < NS; ++i) {
        vec2 Xi = hammersley(i, NS);
        vec3 H = importanceSampleGGX(Xi, a, N);
        vec3 L = normalize(2.0 * dot(V, H) * H - V);
        float NoL = saturate(L.z), NoH = saturate(H.z), VoH = saturate(dot(V, H));
        if (NoL > 0.0) {
            float Vis = V_SmithCorr(NoV, NoL, a) * 4.0 * NoL * VoH / max(NoH, 1e-4);
            float Fc = pow(1.0 - VoH, 5.0);
            A += (1.0 - Fc) * Vis;
            B += Fc * Vis;
        }
    }
    oLut = vec2(A, B) / float(NS);
}
