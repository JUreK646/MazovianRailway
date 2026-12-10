// Bloom: powiekszanie filtrem namiotowym 3x3 (dodawane do wyzszego poziomu).
layout(binding = 0) uniform sampler2D tSrc;
uniform vec2 uSrcTexel;
uniform float uRadius;
uniform float uWeight;
in vec2 vUV;
out vec3 oColor;
void main() {
    vec2 t = uSrcTexel * uRadius;
    vec3 s = textureLod(tSrc, vUV, 0.0).rgb * 4.0;
    s += (textureLod(tSrc, vUV + vec2(-t.x, 0), 0.0).rgb + textureLod(tSrc, vUV + vec2(t.x, 0), 0.0).rgb +
          textureLod(tSrc, vUV + vec2(0, -t.y), 0.0).rgb + textureLod(tSrc, vUV + vec2(0, t.y), 0.0).rgb) * 2.0;
    s += textureLod(tSrc, vUV + vec2(-t.x, -t.y), 0.0).rgb + textureLod(tSrc, vUV + vec2(t.x, -t.y), 0.0).rgb +
         textureLod(tSrc, vUV + vec2(-t.x, t.y), 0.0).rgb + textureLod(tSrc, vUV + vec2(t.x, t.y), 0.0).rgb;
    oColor = s / 16.0 * uWeight;
}
