// Atmosfera do kostki (bez chmur) - tlo nieba i kolor mgly.
#include "common.glsl"
#include "atmosphere.glsl"
#include "cube_common.glsl"
in vec2 vUV;
uniform float uSize;
uniform float uSunE;
out vec4 oColor;
void main() {
    vec3 d = cubeDir(uFace, gl_FragCoord.xy / uSize);
    vec3 dc = normalize(vec3(d.x, max(d.y, 0.0), d.z));
    vec3 col = atmosphere(dc, uSunDir.xyz, uSunE, uSkyParams.x);
    // poswiata nocnego nieba (jasniejsza przy horyzoncie - swiatla miast)
    col += vec3(0.0030, 0.0042, 0.0080) * (1.0 + 1.5 * pow(1.0 - dc.y, 6.0));
    oColor = vec4(col, 1.0);
}
