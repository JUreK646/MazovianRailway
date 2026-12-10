// Glowny przebieg oswietlenia (forward+). SHADING = Shading z renderer.h, TRANSPARENT = przebieg przezroczysty.
#include "common.glsl"
#include "scene.glsl"
#include "lighting.glsl"
#include "procedural.glsl"

#ifndef SHADING
#define SHADING 0
#endif
#define SH_STANDARD 0
#define SH_UNLIT 1
#define SH_GLASS 2
#define SH_LIVERY 3
#define SH_FABRIC 4
#define SH_SPECKLE 5
#define SH_TERRAIN 6
#define SH_BALLAST 7
#define SH_EMISSIVE 8

in VSOut {
    vec3 worldPos;
    vec3 normal;
    vec4 tangent;
    vec2 uv0;
    vec2 uv1;
    vec4 color;
    vec3 localPos;
    flat uint drawId;
} vi;

layout(binding = 0) uniform sampler2D tBase;
layout(binding = 1) uniform sampler2D tNormal;
layout(binding = 2) uniform sampler2D tMR;
layout(binding = 3) uniform sampler2D tEmissive;
layout(binding = 4) uniform sampler2D tOcclusion;

#ifdef TRANSPARENT
layout(location = 0, index = 0) out vec4 oColor;
layout(location = 0, index = 1) out vec4 oTransmit;
#else
layout(location = 0) out vec4 oColor;
#endif

float sampleSSAO(vec2 fragCoord, float viewZ) {
    vec2 hs = vec2(textureSize(tSSAO, 0));
    vec2 p = fragCoord * uScreen.zw * hs - 0.5;
    vec2 i = floor(p);
    vec2 f = p - i;
    float ao = 0.0, ws = 0.0;
    for (int k = 0; k < 4; ++k) {
        ivec2 o = ivec2(k & 1, k >> 1);
        ivec2 c = clamp(ivec2(i) + o, ivec2(0), ivec2(hs) - 1);
        vec2 t = texelFetch(tSSAO, c, 0).rg;
        float bw = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y);
        float dw = exp(-abs(t.y - viewZ) / (0.04 * viewZ + 0.02));
        float w = bw * dw + 1e-4;
        ao += t.x * w;
        ws += w;
    }
    return ao / ws;
}

vec3 perturbNormal(Surface s, Material mt) {
    vec3 N = s.Ng;
    vec3 T = vi.tangent.xyz;
    T = normalize(T - N * dot(N, T) + 1e-6);
    vec3 B = cross(N, T) * vi.tangent.w;
    vec3 tn = texture(tNormal, vi.uv0).xyz * 2.0 - 1.0;
    tn.xy *= mt.emissive.w;
    return normalize(mat3(T, B, N) * tn);
}

void main() {
    DrawData dd = draws[vi.drawId];
    Material mt = materials[dd.material];
    int texFlags = mt.info.z;
    vec3 P = vi.worldPos;
    vec3 V = normalize(uCamPos.xyz - P);
    vec3 Ng = normalize(vi.normal);
    if (!gl_FrontFacing) Ng = -Ng;
    Surface s = defaultSurface(Ng);

    vec4 base = mt.baseColor * vi.color;
    if ((texFlags & MT_BASE) != 0) base *= texture(tBase, vi.uv0);
    s.albedo = base.rgb;
    s.alpha = base.a;
    s.metallic = mt.pbr.x;
    s.roughness = mt.pbr.y;
    if ((texFlags & MT_MR) != 0) {
        vec4 mr = texture(tMR, vi.uv0);
        s.roughness *= mr.g;
        s.metallic *= mr.b;
    }
    if ((texFlags & MT_NORM) != 0) s.N = perturbNormal(s, mt);
    if ((texFlags & MT_OCC) != 0) s.occlusion = mix(1.0, texture(tOcclusion, vi.uv0).r, mt.pbr.z);
    s.emissive = mt.emissive.rgb * uSkyParams.z;   // czesciowa kompensacja ekspozycji (noc: wyswietlacze nie przepalone)
    if ((texFlags & MT_EMIS) != 0) s.emissive *= texture(tEmissive, vi.uv0).rgb;

#if SHADING == SH_STANDARD
    if (mt.params[3].x > 0.0) {
        s.clearcoat = saturate(mt.params[3].x);
        s.ccRoughness = mt.params[3].y > 0.0 ? mt.params[3].y : 0.06;
    }
#endif
#if SHADING == SH_LIVERY
    s.albedo = liveryColor(vi.uv1) * mix(vec3(1.0), vi.color.rgb, 0.0);
    s.metallic = 0.0;
    s.roughness = 0.34;
    s.clearcoat = 1.0;
    s.ccRoughness = 0.07;
#elif SHADING == SH_FABRIC
    fabricSurface(s, vi.localPos, normalize(vi.normal), mt.params[0]);
#elif SHADING == SH_SPECKLE
    speckleSurface(s, vi.localPos, normalize(vi.normal), mt.params[0]);
#elif SHADING == SH_TERRAIN
    terrainSurface(s, P, vi.uv1, mt.params[0], mt.params[1], mt.params[2], mt.params[3]);
#elif SHADING == SH_BALLAST
    ballastSurface(s, P, mt.params[0], mt.params[1]);
#endif

    vec4 hl = dd.highlight;
    float pulse = 0.5 + 0.5 * sin(uCamPos.w * 5.0);
    vec3 hlEmis = vec3(0.0);
    if (hl.a > 0.0) {
        float rim = pow(1.0 - saturate(dot(Ng, V)), 2.0);
        hlEmis = srgbToLinear(hl.rgb) * hl.a * (0.015 + 0.035 * pulse + rim * (0.25 + 0.3 * pulse)) / max(uMisc.z, 1e-3);
    }

    float viewZ = -(uView * vec4(P, 1.0)).z;
    vec3 col;
    float shadowOut = 1.0;

#if SHADING == SH_UNLIT
    col = s.albedo + s.emissive;
#elif SHADING == SH_EMISSIVE
    col = (maxc(s.emissive) > 0.0 ? s.emissive : s.albedo * 3.0 * uSkyParams.z);
#elif SHADING == SH_GLASS
    // cienkie szklo: odbicia Fresnela + przepuszczanie z lekkim zabarwieniem
    s.roughness = clamp(mt.pbr.y, 0.02, 0.6);
    s.metallic = 0.0;
    BrdfCtx c = makeCtx(s, V);
    float NoV = c.NoV;
    float F = F_Schlick1(0.04, NoV);
    float R = F + (1.0 - F) * (1.0 - F) * F / max(1.0 - F * F, 1e-3);
    vec3 Rv = reflect(-V, s.N);
    float skyVis = skyVisibility(P);
    vec3 env = textureLod(tPrefiltered, Rv, s.roughness * uSkyParams.w).rgb * skyVis;
    vec3 refl = env * R;
    float noise = ign(gl_FragCoord.xy + uMisc.x * 5.588);
    float sh = 1.0;
    if (uSunDir.w > 0.0) {
        sh = sunShadow(P, s.Ng, saturate(abs(dot(s.Ng, uSunDir.xyz))), viewZ, noise);
        vec3 H = normalize(V + uSunDir.xyz);
        float NoL = saturate(dot(s.N, uSunDir.xyz));
        float a = max(s.roughness * s.roughness, 0.002);
        refl += uSunColor.rgb * sh * NoL * D_GGX(saturate(dot(s.N, H)), a) * V_SmithGGXCorrelated(NoV, NoL, a) * F_Schlick1(0.04, saturate(dot(V, H)));
    }
    {
        Surface sg = s;
        sg.albedo = vec3(0.0);
        BrdfCtx cg = makeCtx(sg, V);
        refl += evalLocalLights(sg, cg, P, gl_FragCoord.xy, viewZ, noise);
    }
    float opacity = (mt.info.y == 2) ? s.alpha : 0.0;   // Blend: alfa = zabrudzenie/mlecznosc
    vec3 tint = mix(vec3(1.0), s.albedo, 0.45);
    vec3 diffuse = vec3(0.0);
    if (opacity > 0.0) {
        vec3 irr = texture(tIrradiance, s.N).rgb * skyVis;
        diffuse = s.albedo * (irr + uSunColor.rgb * sh * saturate(dot(s.N, uSunDir.xyz)) * INV_PI * uSunDir.w) * opacity;
    }
    vec3 T = tint * (1.0 - R) * (1.0 - opacity);
    col = refl + diffuse + s.emissive + hlEmis;
    float f = fogAmount(P);
    col = mix(col, fogColorFor(-V) * (1.0 - luminance(T)), f);
#ifdef TRANSPARENT
    oColor = vec4(col, 1.0);
    oTransmit = vec4(T, 1.0);
    return;
#endif
#else
    float ao = 1.0;
#ifndef TRANSPARENT
    if (uFlags.x > 0.5) ao = mix(1.0, sampleSSAO(gl_FragCoord.xy, viewZ), uMisc.w);
#endif
    bool recv = (dd.flags & DF_NO_SHADOW_RECV) == 0u;
    col = shadeSurface(s, P, V, gl_FragCoord.xy, viewZ, ao, recv, shadowOut);
    col += s.emissive;
#endif

    col += hlEmis;
#if SHADING != SH_GLASS
    col = applyFog(col, P);
#endif

    if (uFlags.z > 0.5 && gDebugCascade >= 0) {
        vec3 cc[4] = vec3[4](vec3(1, 0.3, 0.3), vec3(0.3, 1, 0.3), vec3(0.3, 0.5, 1), vec3(1, 1, 0.3));
        col *= cc[gDebugCascade];
    }
    if (uCounts.z == 5.0 && uCluster.w > 0.5) {
        uvec2 m = clusterMasks[clusterIndex(gl_FragCoord.xy, viewZ)];
        float n = float(bitCount(m.x) + bitCount(m.y));
        col = mix(col, vec3(n / 8.0, 1.0 - n / 8.0, 0.0), 0.5);
    }

#ifdef TRANSPARENT
    float a = (mt.info.y == 2) ? s.alpha : 1.0;
    oColor = vec4(col * a, a);
    oTransmit = vec4(vec3(1.0 - a), 1.0);
#else
    oColor = vec4(col, 1.0);
#endif
}
