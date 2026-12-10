// Oswietlenie: slonce + CSM, swiatla punktowe/stozkowe (klastry), IBL, objetosci wnetrz, mgla.
#ifndef LIGHTING_GLSL
#define LIGHTING_GLSL

#include "brdf.glsl"
#include "clouds.glsl"

layout(binding = 5) uniform sampler2DArrayShadow tShadow;
layout(binding = 6) uniform samplerCube tIrradiance;
layout(binding = 7) uniform samplerCube tPrefiltered;
layout(binding = 8) uniform sampler2D tBrdfLut;
layout(binding = 9) uniform sampler2D tSSAO;
layout(binding = 10) uniform samplerCube tSkyCube;
layout(binding = 11) uniform sampler2DArrayShadow tSpotShadow;

struct Light {
    vec4 posRange;    // xyz pozycja, w zasieg
    vec4 colorType;   // rgb kolor*natezenie, w typ (0 punkt, 1 stozek)
    vec4 dirShadow;   // xyz kierunek stozka, w indeks mapy cienia (-1 brak)
    vec4 spot;        // x cos(zewn.), y 1/(cos(wewn.)-cos(zewn.))
};
layout(std430, binding = 1) readonly buffer LightsSSBO { Light lights[]; };
layout(std430, binding = 2) readonly buffer ClustersSSBO { uvec2 clusterMasks[]; };

struct Surface {
    vec3 albedo;
    float alpha;
    float metallic;
    float roughness;     // perceptual
    vec3 N;
    vec3 Ng;
    float occlusion;
    vec3 emissive;
    float f0;
    float clearcoat;
    float ccRoughness;
    vec3 sheenColor;
    float sheenRoughness;
    float specularScale;
};

Surface defaultSurface(vec3 Ng) {
    Surface s;
    s.albedo = vec3(0.8);
    s.alpha = 1.0;
    s.metallic = 0.0;
    s.roughness = 0.5;
    s.N = Ng;
    s.Ng = Ng;
    s.occlusion = 1.0;
    s.emissive = vec3(0.0);
    s.f0 = 0.04;
    s.clearcoat = 0.0;
    s.ccRoughness = 0.05;
    s.sheenColor = vec3(0.0);
    s.sheenRoughness = 0.5;
    s.specularScale = 1.0;
    return s;
}

vec2 vogelDisk(int i, int n, float phi) {
    float r = sqrt((float(i) + 0.5) / float(n));
    float th = float(i) * 2.39996323 + phi;
    return r * vec2(cos(th), sin(th));
}

float sampleCascade(int c, vec3 P, vec3 Ng, float NoL, float noise) {
    float texel = uCascadeTexel[c];
    vec3 off = Ng * texel * (1.2 + 2.2 * (1.0 - NoL)) + uSunDir.xyz * texel * 0.6;
    vec4 sc = uShadowMat[c] * vec4(P + off, 1.0);
    vec3 uvz = sc.xyz / sc.w;
    int taps = int(uShadowParams.x);
    float rad = uShadowParams.y * (c == 0 ? 1.0 : 0.85);
    float phi = noise * 6.2831853;
    float sum = 0.0;
    for (int i = 0; i < taps; ++i) {
        vec2 o = vogelDisk(i, taps, phi) * rad;
        sum += texture(tShadow, vec4(uvz.xy + o, float(c), uvz.z));
    }
    return sum / float(taps);
}

int gDebugCascade = -1;

float sunShadow(vec3 P, vec3 Ng, float NoL, float viewZ, float noise) {
    if (uFlags.y < 0.5) return 1.0;
    int nc = int(uShadowParams.z);
    float maxD = uShadowParams.w;
    if (viewZ >= maxD) return 1.0;
    int c = 0;
    for (; c < nc - 1; ++c)
        if (viewZ < uCascadeSplits[c]) break;
    // przejscie miedzy kaskadami (dither, wygladzane przez TAA)
    float prevSplit = c == 0 ? 0.0 : uCascadeSplits[c - 1];
    float len = uCascadeSplits[c] - prevSplit;
    float blendStart = uCascadeSplits[c] - len * 0.15;
    if (c < nc - 1 && viewZ > blendStart) {
        float t = (viewZ - blendStart) / (uCascadeSplits[c] - blendStart);
        if (fract(noise * 7.31 + 0.5) < t) c += 1;
    }
    gDebugCascade = c;
    float s = sampleCascade(c, P, Ng, NoL, noise);
    float fade = saturate((maxD - viewZ) / (maxD * 0.1));
    return mix(1.0, s, fade);
}

float spotShadow(int idx, vec3 P, vec3 Ng, float noise) {
    vec4 sc = uSpotShadowMat[idx] * vec4(P + Ng * 0.02, 1.0);
    if (sc.w <= 0.0) return 1.0;
    vec3 uvz = sc.xyz / sc.w;
    if (any(lessThan(uvz.xy, vec2(0.0))) || any(greaterThan(uvz.xy, vec2(1.0)))) return 1.0;
    float sum = 0.0;
    float rad = 1.5 / 1024.0;
    for (int i = 0; i < 6; ++i) {
        vec2 o = vogelDisk(i, 6, noise * 6.2831853) * rad;
        sum += texture(tSpotShadow, vec4(uvz.xy + o, float(idx), uvz.z - 0.0004));
    }
    return sum / 6.0;
}

// Widocznosc nieba (objetosci wnetrz)
float skyVisibility(vec3 P) {
    float v = 1.0;
    int n = int(uCounts.x);
    for (int i = 0; i < n; ++i) {
        vec3 q = (uVolumes[i] * vec4(P, 1.0)).xyz;
        float inside = 1.0 - maxc(abs(q));
        float w = saturate(inside / max(uVolParams[i].y, 1e-3));
        v = min(v, mix(1.0, uVolParams[i].x, w));
    }
    return v;
}

struct BrdfCtx {
    vec3 V;
    float NoV;
    vec3 diffuseColor;
    vec3 f0;
    float a;
    float ac;
    vec3 energyComp;
    float sheenScale;
};

BrdfCtx makeCtx(Surface s, vec3 V) {
    BrdfCtx c;
    c.V = V;
    c.NoV = max(dot(s.N, V), 1e-4);
    c.diffuseColor = s.albedo * (1.0 - s.metallic);
    c.f0 = mix(vec3(s.f0), s.albedo, s.metallic) * s.specularScale;
    float r = clamp(s.roughness, 0.045, 1.0);
    c.a = r * r;
    float rc = clamp(s.ccRoughness, 0.045, 1.0);
    c.ac = rc * rc;
    vec2 dfg = textureLod(tBrdfLut, vec2(c.NoV, r), 0.0).rg;
    c.energyComp = 1.0 + c.f0 * (1.0 / max(dfg.x + dfg.y, 1e-3) - 1.0);
    c.sheenScale = 1.0 - 0.157 * maxc(s.sheenColor);
    return c;
}

vec3 evalLight(Surface s, BrdfCtx c, vec3 L, vec3 Li) {
    float NoL = dot(s.N, L);
    if (NoL <= 0.0) return vec3(0.0);
    vec3 H = normalize(c.V + L);
    float NoH = saturate(dot(s.N, H));
    float LoH = saturate(dot(L, H));
    vec3 F = F_Schlick(c.f0, LoH);
    vec3 spec = D_GGX(NoH, c.a) * V_SmithGGXCorrelated(c.NoV, NoL, c.a) * F * c.energyComp;
    vec3 diff = c.diffuseColor * INV_PI;
    if (maxc(s.sheenColor) > 0.0) {
        spec += s.sheenColor * D_Charlie(NoH, s.sheenRoughness) * V_Neubelt(c.NoV, NoL);
        diff *= c.sheenScale;
    }
    vec3 col = (diff + spec) * NoL;
    if (s.clearcoat > 0.0) {
        float Fc = F_Schlick1(0.04, LoH) * s.clearcoat;
        float Dc = D_GGX(NoH, c.ac);
        float Vc = V_Kelemen(LoH);
        col = col * (1.0 - Fc) + Dc * Vc * Fc * NoL;
    }
    return col * Li;
}

vec3 evalIBL(Surface s, BrdfCtx c, float ao, float skyVis) {
    vec3 N = s.N;
    vec3 R = reflect(-c.V, N);
    float r = clamp(s.roughness, 0.0, 1.0);
    // zgiecie odbicia ku normalnej dla szorstkich
    R = normalize(mix(R, N, r * r * 0.5));
    vec2 dfg = textureLod(tBrdfLut, vec2(c.NoV, r), 0.0).rg;
    vec3 specE = (c.f0 * dfg.x + dfg.y) * c.energyComp;
    vec3 irr = texture(tIrradiance, N).rgb;
    float lod = r * uSkyParams.w;
    vec3 pref = textureLod(tPrefiltered, R, lod).rgb;
    // okluzja odbic: horyzont geometryczny + AO
    float horizon = saturate(1.0 + 1.2 * dot(R, s.Ng));
    horizon *= horizon;
    float specOcc = saturate(pow(c.NoV + ao, exp2(-16.0 * c.a - 1.0)) - 1.0 + ao);
    // AO wielokrotnych odbic (Jimenez)
    vec3 a = 2.0404 * s.albedo - 0.3324, b = -4.7951 * s.albedo + 0.6417, cc = 2.7552 * s.albedo + 0.6903;
    vec3 aoMB = max(vec3(ao), ((ao * a + b) * ao + cc) * ao);
    vec3 diff = irr * c.diffuseColor * aoMB;
    if (maxc(s.sheenColor) > 0.0) diff *= c.sheenScale;
    vec3 spec = pref * specE * specOcc * horizon;
    if (maxc(s.sheenColor) > 0.0) spec += irr * s.sheenColor * 0.18 * ao;
    vec3 col = diff + spec;
    if (s.clearcoat > 0.0) {
        float Fc = F_Schlick1(0.04, c.NoV) * s.clearcoat;
        vec3 Rc = reflect(-c.V, s.N);
        vec3 prefC = textureLod(tPrefiltered, Rc, s.ccRoughness * uSkyParams.w).rgb;
        float hc = saturate(1.0 + 1.2 * dot(Rc, s.Ng));
        col = col * (1.0 - Fc) + prefC * Fc * specOcc * hc * hc;
    }
    return col * skyVis;
}

uint clusterIndex(vec2 fragCoord, float viewZ) {
    vec2 tile = floor(fragCoord / uScreen.xy * uCluster.xy);
    float slice = clamp(floor(log(max(viewZ, 1e-3)) * uClusterZ.x + uClusterZ.y), 0.0, uCluster.z - 1.0);
    return uint(tile.x + tile.y * uCluster.x + slice * uCluster.x * uCluster.y);
}

vec3 evalLocalLights(Surface s, BrdfCtx c, vec3 P, vec2 fragCoord, float viewZ, float noise) {
    if (uCluster.w < 0.5) return vec3(0.0);
    uvec2 mask = clusterMasks[clusterIndex(fragCoord, viewZ)];
    vec3 sum = vec3(0.0);
    for (int w = 0; w < 2; ++w) {
        uint m = w == 0 ? mask.x : mask.y;
        while (m != 0u) {
            int bit = findLSB(m);
            m &= m - 1u;
            Light l = lights[w * 32 + bit];
            vec3 Lv = l.posRange.xyz - P;
            float d2 = dot(Lv, Lv);
            float range = l.posRange.w;
            if (d2 > range * range) continue;
            vec3 L = Lv * inversesqrt(max(d2, 1e-8));
            float f = d2 / (range * range);
            float win = saturate(1.0 - f * f);
            float att = win * win / max(d2, 0.01);
            if (l.colorType.w > 0.5) {
                float cd = dot(-L, l.dirShadow.xyz);
                float sp = saturate((cd - l.spot.x) * l.spot.y);
                att *= sp * sp;
                if (att <= 0.0) continue;
                if (l.dirShadow.w >= 0.0) att *= spotShadow(int(l.dirShadow.w), P, s.Ng, noise);
            }
            sum += evalLight(s, c, L, l.colorType.rgb * att);
        }
    }
    return sum;
}

vec3 fogColorFor(vec3 dir) {
    vec3 d = normalize(vec3(dir.x, max(dir.y, 0.0) * 0.6 + 0.035, dir.z));
    return textureLod(tSkyCube, d, 3.0).rgb;
}

float fogAmount(vec3 P) {
    if (uFogParams.w < 0.5) return 0.0;
    vec3 ray = P - uCamPos.xyz;
    float dist = length(ray);
    float k = uFogParams.y;
    float h0 = uCamPos.y - uFogParams.z;
    float kdh = k * ray.y;
    float fh = abs(kdh) > 1e-3 ? (1.0 - exp(-kdh)) / kdh : 1.0;
    float od = uFogParams.x * exp(-k * h0) * dist * fh;
    return 1.0 - exp(-od);
}

vec3 applyFog(vec3 col, vec3 P) {
    float f = fogAmount(P);
    if (f <= 0.0) return col;
    vec3 dir = normalize(P - uCamPos.xyz);
    return mix(col, fogColorFor(dir), f);
}

// Pelne oswietlenie powierzchni
vec3 shadeSurface(Surface s, vec3 P, vec3 V, vec2 fragCoord, float viewZ, float ao, bool recvShadow, out float shadowOut) {
    BrdfCtx c = makeCtx(s, V);
    float noise = ign(fragCoord + vec2(uMisc.x * 5.588238, uMisc.x * 2.31));
    vec3 col = vec3(0.0);
    shadowOut = 1.0;
    if (uSunDir.w > 0.0) {
        vec3 L = uSunDir.xyz;
        float NoLg = dot(s.Ng, L);
        float sh = 1.0;
        if (recvShadow) sh = sunShadow(P, s.Ng, saturate(NoLg), viewZ, noise);
        if (uFlags.w > 0.5) sh *= cloudShadowAt(P, L);
        sh *= saturate(NoLg * 8.0 + 0.6);   // terminator geometryczny (unika swiecenia normalnych map w cieniu)
        shadowOut = sh;
        if (sh > 0.0) col += evalLight(s, c, L, uSunColor.rgb * sh);
    }
    col += evalLocalLights(s, c, P, fragCoord, viewZ, noise);
    float skyVis = skyVisibility(P);
    col += evalIBL(s, c, ao * s.occlusion, skyVis);
    return col;
}

#endif
