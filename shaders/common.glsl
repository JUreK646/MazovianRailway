// ER75 renderer - wspolne definicje (UBO klatki, narzedzia). Dolaczane przez #include.
#ifndef COMMON_GLSL
#define COMMON_GLSL

#define PI 3.14159265359
#define INV_PI 0.31830988618

layout(std140, binding = 0) uniform FrameUBO {
    mat4 uView;
    mat4 uProj;            // z jitterem, odwrocone Z (nieskonczone)
    mat4 uViewProj;        // z jitterem
    mat4 uInvView;
    mat4 uInvProj;
    mat4 uInvViewProj;     // z jitterem
    mat4 uViewProjNJ;      // bez jittera
    mat4 uPrevViewProjNJ;  // poprzednia klatka, bez jittera
    mat4 uShadowMat[4];    // swiat -> (uv, glebokosc) kaskady
    mat4 uSpotShadowMat[4];
    mat4 uVolumes[8];      // swiat -> szescian jednostkowy [-1,1]
    vec4 uVolParams[8];    // x widocznosc nieba, y zanik [m]
    vec4 uCascadeSplits;   // dalekie granice kaskad (glebokosc widoku)
    vec4 uCascadeTexel;    // rozmiar teksla kaskady w swiecie [m]
    vec4 uShadowParams;    // x probki PCF, y promien PCF [teksle], z liczba kaskad, w zasieg cieni
    vec4 uCamPos;          // xyz, w czas [s]
    vec4 uSunDir;          // xyz kierunek do slonca, w widocznosc slonca
    vec4 uSunColor;        // rgb natezenie oswietlenia od slonca (z ekstynkcja), w natezenie nieba
    vec4 uFogParams;       // x gestosc, y spadek wysokosciowy, z wysokosc bazowa, w wlaczona
    vec4 uScreen;          // xy rozdzielczosc wewnetrzna, zw 1/rozdz.
    vec4 uJitter;          // xy jitter (NDC), zw rozdzielczosc wyjsciowa
    vec4 uMisc;            // x nr klatki, y zachmurzenie, z ekspozycja bazowa, w sila AO
    vec4 uCluster;         // x kafle X, y kafle Y, z plastry Z, w liczba swiatel
    vec4 uClusterZ;        // x skala log, y bias log, z near, w (wolne)
    vec4 uFlags;           // x SSAO, y cienie, z debug kaskad, w cienie chmur
    vec4 uSkyParams;       // x turbidity, y czas chmur, z kompensacja emisji 2^(-0.6 EV), w max mip IBL
    vec4 uCounts;          // x objetosci, y liczba cieni spot, z debugView, w wolne
    vec4 uCloudSun;        // rgb oswietlenie slonca na wysokosci chmur
};

float saturate(float x) { return clamp(x, 0.0, 1.0); }
vec2 saturate(vec2 x) { return clamp(x, 0.0, 1.0); }
vec3 saturate(vec3 x) { return clamp(x, 0.0, 1.0); }
float sq(float x) { return x * x; }
float maxc(vec3 v) { return max(v.x, max(v.y, v.z)); }
float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

vec3 srgbToLinear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
}
vec3 linearToSrgb(vec3 c) {
    c = max(c, 0.0);
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

// Odwrocone, nieskonczone Z: depth = near / z_widoku
float linearDepth(float d) { return uClusterZ.z / max(d, 1e-7); }

vec3 worldFromDepth(vec2 uv, float d) {
    vec4 p = uInvViewProj * vec4(uv * 2.0 - 1.0, d, 1.0);
    return p.xyz / p.w;
}
vec3 viewFromDepth(vec2 uv, float d) {
    vec4 p = uInvProj * vec4(uv * 2.0 - 1.0, d, 1.0);
    return p.xyz / p.w;
}

// Oktaedryczne kodowanie normalnych
vec2 octWrap(vec2 v) { return (1.0 - abs(v.yx)) * vec2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0); }
vec2 octEncode(vec3 n) {
    n /= (abs(n.x) + abs(n.y) + abs(n.z));
    n.xy = n.z >= 0.0 ? n.xy : octWrap(n.xy);
    return n.xy;
}
vec3 octDecode(vec2 f) {
    vec3 n = vec3(f.x, f.y, 1.0 - abs(f.x) - abs(f.y));
    float t = saturate(-n.z);
    n.xy += vec2(n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t);
    return normalize(n);
}

// Szumy / hashe
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec2 hash22(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.xx + p3.yz) * p3.zy); }
float hash13(vec3 p3) { p3 = fract(p3 * 0.1031); p3 += dot(p3, p3.zyx + 31.32); return fract((p3.x + p3.y) * p3.z); }
vec3 hash33(vec3 p3) { p3 = fract(p3 * vec3(0.1031, 0.1030, 0.0973)); p3 += dot(p3, p3.yxz + 33.33); return fract((p3.xxy + p3.yxx) * p3.zyx); }

float valueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = hash12(i), b = hash12(i + vec2(1, 0)), c = hash12(i + vec2(0, 1)), d = hash12(i + vec2(1, 1));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

#endif
