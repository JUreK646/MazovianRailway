// Warstwa chmur proceduralnych (2D fbm na sferze ~1.8 km nad ziemia).
#ifndef CLOUDS_GLSL
#define CLOUDS_GLSL

layout(binding = 14) uniform sampler2D tNoise;

const float kCloudHeight = 1800.0;
const float kEarthR = 6360e3;

float cloudFbm(vec2 p, int oct) {
    float n = 0.0, a = 0.5, tot = 0.0;
    const mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < oct; ++i) {
        n += a * texture(tNoise, p).r;
        tot += a;
        p = rot * p * 2.07 + vec2(0.137, 0.271);
        a *= 0.5;
    }
    return n / tot;
}

// gestosc chmur w punkcie (x,z) [m] na wysokosci warstwy
float cloudDensity(vec2 xz, int oct) {
    float t = uSkyParams.y;
    vec2 p = xz / 14000.0 + vec2(t * 0.00045, t * 0.00012);
    float n = cloudFbm(p, oct);
    float cover = uMisc.y;
    float thr = mix(0.68, 0.30, cover);
    return smoothstep(thr, thr + 0.24, n);
}

float cloudRayDist(vec3 dir, float camY) {
    float r0 = kEarthR + max(camY, 0.0);
    float R = kEarthR + kCloudHeight;
    float b = r0 * dir.y;
    float c = r0 * r0 - R * R;
    return -b + sqrt(max(b * b - c, 0.0));
}

float hgPhase(float mu, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * PI * pow(1.0 + g2 - 2.0 * g * mu, 1.5));
}

// rgb = radiancja chmury (premultiplied), a = krycie
vec4 cloudLayer(vec3 dir, vec3 camPos, vec3 sunDir, vec3 sunIllum, vec3 ambient, vec3 horizon, int oct) {
    if (dir.y <= 0.0) return vec4(0.0);
    float t = cloudRayDist(dir, camPos.y);
    vec2 xz = camPos.xz + dir.xz * t;
    int o = int(mix(float(oct), 2.0, saturate(t / 45000.0)));
    float d = cloudDensity(xz, o);
    if (d <= 0.0) return vec4(0.0);
    vec2 toSun = sunDir.xz / max(abs(sunDir.y), 0.12) * 220.0;
    float ds = cloudDensity(xz + toSun, max(oct - 2, 2));
    float ds2 = cloudDensity(xz + toSun * 2.5, 2);
    float shadow = exp(-(ds * 1.8 + ds2 * 1.2));
    float mu = dot(dir, sunDir);
    float phase = mix(hgPhase(mu, 0.6), hgPhase(mu, -0.15), 0.35) * 4.0 * PI;
    float powder = 1.0 - exp(-d * 4.0);
    vec3 col = sunIllum * INV_PI * (0.10 + 0.75 * shadow) * (0.40 + 0.8 * phase) * mix(0.55, 1.0, powder)
             + ambient * (1.25 - 0.55 * d);
    float alpha = saturate(d * 1.3) * smoothstep(0.0, 0.12, dir.y);
    float fade = exp(-t / 38000.0);
    col = mix(horizon, col, fade);
    alpha *= mix(0.55, 1.0, fade);
    return vec4(col * alpha, alpha);
}

// cien chmur na ziemi (1 = brak cienia)
float cloudShadowAt(vec3 P, vec3 sunDir) {
    if (sunDir.y <= 0.02) return 1.0;
    vec2 xz = P.xz + sunDir.xz / sunDir.y * (kCloudHeight - P.y);
    float d = cloudDensity(xz, 2);
    return 1.0 - 0.72 * smoothstep(0.0, 0.6, d);
}

#endif
