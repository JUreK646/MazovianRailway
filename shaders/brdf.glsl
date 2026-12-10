// BRDF: GGX / Smith (skorelowany) / Schlick, clear coat (Kelemen), sheen (Charlie + Neubelt).
#ifndef BRDF_GLSL
#define BRDF_GLSL

float D_GGX(float NoH, float a) {
    float a2 = a * a;
    float f = (NoH * a2 - NoH) * NoH + 1.0;
    return a2 / (PI * f * f + 1e-7);
}
float V_SmithGGXCorrelated(float NoV, float NoL, float a) {
    float a2 = a * a;
    float v = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float l = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / (v + l + 1e-5);
}
vec3 F_Schlick(vec3 f0, float VoH) {
    float f = pow(1.0 - VoH, 5.0);
    return f + f0 * (1.0 - f);
}
float F_Schlick1(float f0, float VoH) {
    float f = pow(1.0 - VoH, 5.0);
    return f + f0 * (1.0 - f);
}
vec3 F_SchlickRoughness(vec3 f0, float NoV, float rough) {
    return f0 + (max(vec3(1.0 - rough), f0) - f0) * pow(1.0 - NoV, 5.0);
}
float V_Kelemen(float LoH) { return 0.25 / (LoH * LoH + 1e-4); }
float D_Charlie(float NoH, float rough) {
    float inv = 1.0 / max(rough, 0.07);
    float sin2h = max(1.0 - NoH * NoH, 0.0078125);
    return (2.0 + inv) * pow(sin2h, inv * 0.5) / (2.0 * PI);
}
float V_Neubelt(float NoV, float NoL) { return saturate(1.0 / (4.0 * (NoL + NoV - NoL * NoV) + 1e-4)); }

#endif
