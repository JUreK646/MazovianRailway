// Adaptacja ekspozycji (1x1): lagodna automatyka wokol ekspozycji bazowej.
layout(binding = 0) uniform sampler2D tLum;
layout(binding = 1) uniform sampler2D tPrev;
uniform float uBase;      // ekspozycja bazowa (z EV)
uniform float uAuto;      // 0..1 sila automatyki
uniform float uDt;
uniform float uReset;
uniform float uMaxLod;
out float oExp;
void main() {
    float avgLog = textureLod(tLum, vec2(0.5), uMaxLod).r;
    float avg = exp2(avgLog);
    // klucz: srednia luminancja sceny w dzien ~0.25 przy ekspozycji bazowej
    float target = 0.30 / max(avg * uBase, 1e-4);
    float ev = clamp(log2(target) * 0.65, -2.0, 3.0) * uAuto;
    float e = uBase * exp2(ev);
    float prev = texelFetch(tPrev, ivec2(0), 0).r;
    if (uReset > 0.5 || prev <= 0.0 || isnan(prev)) { oExp = e; return; }
    float speed = e > prev ? 1.6 : 2.4;
    oExp = mix(prev, e, 1.0 - exp(-uDt * speed));
}
