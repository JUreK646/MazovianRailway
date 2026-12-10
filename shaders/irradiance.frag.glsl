// Mapa irradiancji (radiancja rozproszona = E/pi) z kostki otoczenia.
#include "common.glsl"
#include "cube_common.glsl"
layout(binding = 0) uniform samplerCube tEnv;
in vec2 vUV;
uniform float uSize;
out vec4 oColor;
void main() {
    vec3 N = cubeDir(uFace, gl_FragCoord.xy / uSize);
    vec3 up = abs(N.y) < 0.999 ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    vec3 sum = vec3(0.0);
    const uint NS = 192u;
    for (uint i = 0u; i < NS; ++i) {
        vec2 Xi = hammersley(i, NS);
        float phi = 2.0 * PI * Xi.x;
        float ct = sqrt(1.0 - Xi.y), st = sqrt(Xi.y);
        vec3 L = T * (st * cos(phi)) + B * (st * sin(phi)) + N * ct;
        sum += textureLod(tEnv, L, 4.0).rgb;
    }
    oColor = vec4(sum / float(NS), 1.0);
}
