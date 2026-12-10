// Kostka otoczenia do IBL: niebo + chmury + ziemia ponizej horyzontu.
#include "common.glsl"
#include "clouds.glsl"
#include "cube_common.glsl"
layout(binding = 10) uniform samplerCube tSkyCube;
in vec2 vUV;
uniform float uSize;
uniform float uClouds;
out vec4 oColor;
void main() {
    vec3 d = cubeDir(uFace, gl_FragCoord.xy / uSize);
    vec3 dc = normalize(vec3(d.x, max(d.y, 0.0), d.z));
    vec3 sky = textureLod(tSkyCube, dc, 0.0).rgb;
    vec3 ambient = textureLod(tSkyCube, vec3(0.0, 1.0, 0.0), 4.0).rgb;
    vec3 horizon = textureLod(tSkyCube, normalize(vec3(d.x, 0.02, d.z)), 2.0).rgb;
    vec3 col = sky;
    if (uClouds > 0.5) {
        vec4 cl = cloudLayer(dc, vec3(0.0, 2.0, 0.0), uSunDir.xyz, uCloudSun.rgb, ambient, horizon, 4);
        col = col * (1.0 - cl.a) + cl.rgb;
    }
    if (d.y < 0.0) {
        vec3 groundAlb = vec3(0.10, 0.11, 0.08);
        vec3 E = uSunColor.rgb * max(uSunDir.y, 0.0) * uSunDir.w * 0.8 + ambient * PI * 0.9;
        vec3 ground = groundAlb * E * INV_PI;
        col = mix(ground, horizon, exp(-(-d.y) * 14.0));
    }
    oColor = vec4(col, 1.0);
}
