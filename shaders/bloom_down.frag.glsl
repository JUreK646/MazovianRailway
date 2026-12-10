// Bloom: 13-probkowe zmniejszanie (Jimenez), srednia Karisa na pierwszym poziomie.
layout(binding = 0) uniform sampler2D tSrc;
uniform vec2 uSrcTexel;
uniform float uKaris;
in vec2 vUV;
out vec3 oColor;
float lumW(vec3 c) { return 1.0 / (1.0 + dot(c, vec3(0.2126, 0.7152, 0.0722))); }
void main() {
    vec2 uv = vUV, t = uSrcTexel;
    vec3 a = textureLod(tSrc, uv + t * vec2(-2, 2), 0.0).rgb;
    vec3 b = textureLod(tSrc, uv + t * vec2(0, 2), 0.0).rgb;
    vec3 c = textureLod(tSrc, uv + t * vec2(2, 2), 0.0).rgb;
    vec3 d = textureLod(tSrc, uv + t * vec2(-2, 0), 0.0).rgb;
    vec3 e = textureLod(tSrc, uv, 0.0).rgb;
    vec3 f = textureLod(tSrc, uv + t * vec2(2, 0), 0.0).rgb;
    vec3 g = textureLod(tSrc, uv + t * vec2(-2, -2), 0.0).rgb;
    vec3 h = textureLod(tSrc, uv + t * vec2(0, -2), 0.0).rgb;
    vec3 i = textureLod(tSrc, uv + t * vec2(2, -2), 0.0).rgb;
    vec3 j = textureLod(tSrc, uv + t * vec2(-1, 1), 0.0).rgb;
    vec3 k = textureLod(tSrc, uv + t * vec2(1, 1), 0.0).rgb;
    vec3 l = textureLod(tSrc, uv + t * vec2(-1, -1), 0.0).rgb;
    vec3 m = textureLod(tSrc, uv + t * vec2(1, -1), 0.0).rgb;
    vec3 res;
    if (uKaris > 0.5) {
        vec3 g0 = (a + b + d + e) * 0.25, g1 = (b + c + e + f) * 0.25, g2 = (d + e + g + h) * 0.25, g3 = (e + f + h + i) * 0.25, g4 = (j + k + l + m) * 0.25;
        float w0 = lumW(g0), w1 = lumW(g1), w2 = lumW(g2), w3 = lumW(g3), w4 = lumW(g4);
        res = (g0 * w0 * 0.125 + g1 * w1 * 0.125 + g2 * w2 * 0.125 + g3 * w3 * 0.125 + g4 * w4 * 0.5) /
              (w0 * 0.125 + w1 * 0.125 + w2 * 0.125 + w3 * 0.125 + w4 * 0.5);
    } else {
        res = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
    }
    oColor = min(res, vec3(30000.0));
}
