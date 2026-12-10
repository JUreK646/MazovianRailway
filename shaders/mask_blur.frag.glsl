// Rozmycie maski podswietlenia (poswiata). Wejscie: rgba maski.
layout(binding = 0) uniform sampler2D tSrc;
uniform vec2 uTexelDir;
in vec2 vUV;
out vec4 oColor;
void main() {
    const float w[5] = float[5](0.227, 0.194, 0.122, 0.054, 0.016);
    vec4 s = textureLod(tSrc, vUV, 0.0) * w[0];
    for (int i = 1; i < 5; ++i) {
        s += textureLod(tSrc, vUV + uTexelDir * float(i) * 1.5, 0.0) * w[i];
        s += textureLod(tSrc, vUV - uTexelDir * float(i) * 1.5, 0.0) * w[i];
    }
    oColor = s;
}
