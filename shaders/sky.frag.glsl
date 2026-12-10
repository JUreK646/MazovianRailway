// Tlo nieba: atmosfera z kostki + tarcza slonca + chmury per piksel.
#include "common.glsl"
#include "clouds.glsl"
layout(binding = 10) uniform samplerCube tSkyCube;
in vec2 vUV;
uniform float uClouds;
out vec4 oColor;
void main() {
    vec4 p = uInvViewProj * vec4(vUV * 2.0 - 1.0, 0.5, 1.0);
    vec3 dir = normalize(p.xyz / p.w - uCamPos.xyz);
    vec3 dc = normalize(vec3(dir.x, max(dir.y, 0.0), dir.z));
    vec3 col = textureLod(tSkyCube, dc, 0.0).rgb;
    // tarcza slonca z pociemnieniem brzegowym
    float mu = dot(dir, uSunDir.xyz);
    float cosR = 0.99997;   // ~0.45 stopnia
    if (mu > cosR - 0.00002 && uSunDir.w > 0.0) {
        float r = saturate((1.0 - mu) / (1.0 - cosR));
        float limb = 1.0 - 0.55 * (1.0 - sqrt(1.0 - r * r));
        float edge = 1.0 - smoothstep(0.85, 1.05, r);
        col += uSunColor.rgb * 1200.0 * limb * edge * smoothstep(-0.01, 0.0, dir.y);
    }
    // gwiazdy (zanikaja o zmierzchu)
    float night = smoothstep(0.02, -0.12, uSunDir.y);
    if (night > 0.0 && dir.y > 0.0) {
        vec3 sd = dir * 420.0;
        vec3 cell = floor(sd);
        float h = hash13(cell);
        if (h > 0.985) {
            vec3 sp = cell + hash33(cell + 7.1) * 0.8 + 0.1;
            float d = length(sd - sp);
            float tw = 0.75 + 0.25 * sin(uCamPos.w * (2.0 + 3.0 * h) + h * 50.0);
            float b = exp(-d * d * 9.0) * (h - 0.985) / 0.015;
            col += vec3(0.8, 0.85, 1.0) * b * b * 0.6 * tw * night * smoothstep(0.0, 0.15, dir.y);
        }
    }
    vec3 ambient = textureLod(tSkyCube, vec3(0.0, 1.0, 0.0), 4.0).rgb;
    vec3 horizon = textureLod(tSkyCube, normalize(vec3(dir.x, 0.02, dir.z)), 2.0).rgb;
    if (uClouds > 0.5 && dir.y > 0.0) {
        vec4 cl = cloudLayer(dir, uCamPos.xyz, uSunDir.xyz, uCloudSun.rgb, ambient, horizon, 6);
        col = col * (1.0 - cl.a) + cl.rgb;
    }
    if (dir.y < 0.0) col = mix(horizon * 0.6, horizon, exp(dir.y * 30.0));
    oColor = vec4(min(col, vec3(60000.0)), 1.0);
}
