// Kompozycja koncowa: skalowanie + wyostrzanie, bloom, ekspozycja, gradacja, tonemapping (ACES/AgX),
// winieta, ziarno, obrys podswietlenia poradnika, sRGB + dithering. Rozdzielczosc wyjsciowa.
#include "common.glsl"
layout(binding = 0) uniform sampler2D tColor;
layout(binding = 1) uniform sampler2D tBloom;
layout(binding = 2) uniform sampler2D tExposure;
layout(binding = 3) uniform sampler2D tMask;
layout(binding = 4) uniform sampler2D tMaskBlur;
layout(binding = 5) uniform sampler2D tDebug;
uniform vec4 uPost;    // x bloom, y wyostrzanie, z winieta, w ziarno
uniform vec4 uGrade;   // x kontrast, y nasycenie, z tonemapper, w podswietlenie aktywne
uniform vec4 uOut;     // xy rozmiar wyjscia, zw 1/rozmiar
uniform int uDebugView;
uniform float uLumaAlpha;
uniform float uBloomNorm;
in vec2 vUV;
out vec4 oColor;

vec3 acesFitted(vec3 c) {
    const mat3 inM = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777);
    const mat3 outM = mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602);
    c = inM * c;
    vec3 a = c * (c + 0.0245786) - 0.000090537;
    vec3 b = c * (0.983729 * c + 0.4329510) + 0.238081;
    return saturate(outM * (a / b));
}
vec3 agxContrast(vec3 x) {
    vec3 x2 = x * x, x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}
vec3 agx(vec3 v) {
    const mat3 m = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051, 0.0784335999999992, 0.878468636469772,
                        0.0784336, 0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const mat3 mi = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438, -0.0980208811401368, 1.15190312990417,
                         -0.0980434501171241, -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    const float mn = -12.47393, mx = 4.026069;
    v = m * max(v, 1e-10);
    v = clamp(log2(v), mn, mx);
    v = (v - mn) / (mx - mn);
    v = agxContrast(v);
    v = mi * v;
    return pow(max(v, 0.0), vec3(2.2));
}

vec3 sampleScene(vec2 uv) {
    vec2 sz = uScreen.xy;
    vec3 c;
    vec2 pos = uv * sz;
    if (abs(sz.x - uOut.x) < 0.5) {
        c = texelFetch(tColor, ivec2(pos), 0).rgb;
    } else {
        // Catmull-Rom (5 probek)
        vec2 tc = floor(pos - 0.5) + 0.5;
        vec2 f = pos - tc;
        vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
        vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
        vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
        vec2 w3 = f * f * (-0.5 + 0.5 * f);
        vec2 w12 = w1 + w2;
        vec2 tc0 = (tc - 1.0) / sz, tc3 = (tc + 2.0) / sz, tc12 = (tc + w2 / w12) / sz;
        c = textureLod(tColor, vec2(tc12.x, tc0.y), 0.0).rgb * (w12.x * w0.y) +
            textureLod(tColor, vec2(tc0.x, tc12.y), 0.0).rgb * (w0.x * w12.y) +
            textureLod(tColor, vec2(tc12.x, tc12.y), 0.0).rgb * (w12.x * w12.y) +
            textureLod(tColor, vec2(tc3.x, tc12.y), 0.0).rgb * (w3.x * w12.y) +
            textureLod(tColor, vec2(tc12.x, tc3.y), 0.0).rgb * (w12.x * w3.y);
        float ws = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
        c = max(c / ws, 0.0);
    }
    if (uPost.y > 0.0) {
        // wyostrzanie adaptacyjne (w stylu RCAS) w przestrzeni z kompresja
        vec2 t = 1.0 / sz;
        vec3 n = textureLod(tColor, uv + vec2(0, t.y), 0.0).rgb;
        vec3 s = textureLod(tColor, uv - vec2(0, t.y), 0.0).rgb;
        vec3 e = textureLod(tColor, uv + vec2(t.x, 0), 0.0).rgb;
        vec3 w = textureLod(tColor, uv - vec2(t.x, 0), 0.0).rgb;
        vec3 tc = c / (1.0 + c), tn = n / (1.0 + n), ts = s / (1.0 + s), te = e / (1.0 + e), tw = w / (1.0 + w);
        vec3 mn = min(tc, min(min(tn, ts), min(te, tw)));
        vec3 mx = max(tc, max(max(tn, ts), max(te, tw)));
        vec3 amp = saturate(min(mn, 1.0 - mx) / max(mx, 1e-4));
        float k = uPost.y * (abs(sz.x - uOut.x) < 0.5 ? 1.0 : 1.4);
        vec3 wgt = -sqrt(amp) * 0.2 * k;
        vec3 r = (tc + wgt * (tn + ts + te + tw)) / (1.0 + 4.0 * wgt);
        r = clamp(r, mn, mx);
        c = r / max(1.0 - r, 1e-4);
    }
    return c;
}

void main() {
    vec2 uv = vUV;
    vec3 hdr = sampleScene(uv);
    if (uPost.x > 0.0) hdr = mix(hdr, textureLod(tBloom, uv, 0.0).rgb * uBloomNorm, uPost.x);
    float expo = texelFetch(tExposure, ivec2(0), 0).r;
    vec3 c = hdr * expo;
    // gradacja (przed tonemappingiem, w przestrzeni log - jak URP)
    float lum = luminance(c);
    c = mix(vec3(lum), c, uGrade.y);
    c = max(c, 0.0);
    c = 0.18 * pow(c / 0.18 + 1e-6, vec3(uGrade.x));
    vec3 ldr = uGrade.z < 0.5 ? acesFitted(c * 1.05) : agx(c * 1.6);
    if (uPost.z > 0.0) {
        vec2 d = (uv - 0.5) * vec2(uOut.x * uOut.w, 1.0);
        float v = 1.0 - uPost.z * smoothstep(0.35, 1.05, length(d) * 1.15);
        ldr *= v;
    }

    // ---- podswietlenie poradnika: obrys + poswiata ----
    vec4 gBlur = uGrade.w > 0.5 ? textureLod(tMaskBlur, uv, 0.0) : vec4(0.0);
    if (uGrade.w > 0.5 && (gBlur.a > 0.0 || texelFetch(tMask, ivec2(gl_FragCoord.xy), 0).a > 0.0)) {
        float pulse = 0.5 + 0.5 * sin(uCamPos.w * 5.0);
        vec4 m0 = texelFetch(tMask, ivec2(gl_FragCoord.xy), 0);
        float rs = max(1.0, uOut.y / 1080.0);
        float a1 = 0.0, a2 = 0.0, a3 = 0.0;
        vec3 hc = m0.rgb;
        for (int i = 0; i < 8; ++i) {
            float ang = float(i) * (2.0 * PI / 8.0) + 0.3927;
            vec2 o = vec2(cos(ang), sin(ang)) * rs;
            vec4 s1 = textureLod(tMask, (gl_FragCoord.xy + o * 1.3) * uOut.zw, 0.0);
            vec4 s2 = textureLod(tMask, (gl_FragCoord.xy + o * 2.6) * uOut.zw, 0.0);
            vec4 s3 = textureLod(tMask, (gl_FragCoord.xy + o * 4.0) * uOut.zw, 0.0);
            if (m0.a <= 0.0 && max(s1.a, s2.a) > max(a1, a2)) hc = s1.a > s2.a ? s1.rgb : s2.rgb;
            a1 = max(a1, s1.a);
            a2 = max(a2, s2.a);
            a3 = max(a3, s3.a);
        }
        if (m0.a <= 0.0 && max(a1, a2) <= 0.0) hc = vec3(1.0, 0.82, 0.1);
        vec3 hl = srgbToLinear(hc);
        vec4 g = gBlur;
        float outside = 1.0 - smoothstep(0.0, 0.05, m0.a);
        float line = max(a1, a2) * outside;
        float occl = line > 0.0 && line < 0.9 ? 1.0 : 0.0;   // obrys czesci zaslonietej: przerywany
        if (occl > 0.5) {
            float dash = step(0.5, fract((gl_FragCoord.x + gl_FragCoord.y) / (10.0 * rs)));
            line *= mix(0.35, 1.0, dash);
        }
        float darkRing = a3 * (1.0 - smoothstep(0.0, 0.3, max(a1, a2))) * outside;
        // poswiata na zewnatrz (pulsujaca)
        float glow = smoothstep(0.0, 0.22, g.a) * 0.55 + g.a * 0.45;
        ldr += hl * glow * outside * (0.16 + 0.42 * pulse) * (1.0 - saturate(line));
        // ciemna obwodka zewnetrzna dla kontrastu na jasnym tle
        ldr *= 1.0 - 0.45 * darkRing;
        // lekkie wypelnienie (zachowuje cieniowanie obiektu); zasloniete czesci - mocniejsza poswiata
        float vis = step(0.9, m0.a);
        ldr = mix(ldr, hl, m0.a > 0.0 ? (vis > 0.5 ? 0.05 + 0.07 * pulse : 0.22 + 0.10 * pulse) : 0.0);
        // ostry obrys
        ldr = mix(ldr, mix(hl, vec3(1.0, 0.98, 0.85), 0.2 + 0.2 * pulse), saturate(line * 1.25));
    }

    vec3 outc = linearToSrgb(saturate(ldr));
    if (uPost.w > 0.0) {
        float gr = hash12(gl_FragCoord.xy + fract(uCamPos.w * 13.7) * 1000.0) - 0.5;
        outc += gr * uPost.w * (1.0 - luminance(outc) * 0.6);
    }
    outc += (ign(gl_FragCoord.xy + fract(uCamPos.w) * 61.0) - 0.5) / 255.0;

    if (uDebugView > 0) {
        vec2 iuv = uv;
        vec4 dv = textureLod(tDebug, iuv, 0.0);
        if (uDebugView == 1) outc = octDecode(dv.rg) * 0.5 + 0.5;
        else if (uDebugView == 2) outc = vec3(dv.r);
        else if (uDebugView == 3) outc = vec3(0.5 + dv.rg * 40.0, 0.5);
        else if (uDebugView == 4) outc = vec3(fract(log2(linearDepth(dv.r) + 1.0)));
    }
    oColor = vec4(outc, uLumaAlpha > 0.5 ? dot(outc, vec3(0.299, 0.587, 0.114)) : 1.0);
}
