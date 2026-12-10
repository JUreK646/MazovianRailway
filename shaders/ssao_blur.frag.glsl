// Bilateralne rozmycie AO (separowalne), waga wg glebokosci.
in vec2 vUV;
layout(binding = 0) uniform sampler2D tAO;
uniform vec2 uDir;
uniform float uPower;
out vec2 oAO;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 sz = textureSize(tAO, 0);
    vec2 c = texelFetch(tAO, p, 0).rg;
    float sum = c.r, ws = 1.0;
    const float wk[4] = float[4](1.0, 0.8, 0.5, 0.25);
    for (int i = 1; i <= 3; ++i) {
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            ivec2 q = clamp(p + ivec2(uDir) * i * sgn, ivec2(0), sz - 1);
            vec2 t = texelFetch(tAO, q, 0).rg;
            float w = wk[i] * exp(-abs(t.g - c.g) / (0.03 * c.g + 0.01));
            sum += t.r * w;
            ws += w;
        }
    }
    float ao = sum / ws;
    if (uPower != 1.0) ao = pow(ao, uPower);
    oAO = vec2(ao, c.g);
}
