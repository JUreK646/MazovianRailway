// Atmosfera z pojedynczym rozpraszaniem (Rayleigh + Mie), parametryzowana zmetnieniem (turbidity).
#ifndef ATMOSPHERE_GLSL
#define ATMOSPHERE_GLSL

const float kRg = 6360e3;
const float kRt = 6420e3;
const vec3 kBetaR = vec3(5.802e-6, 13.558e-6, 33.1e-6);
const float kHR = 8000.0;
const float kHM = 1200.0;
const vec3 kBetaOzone = vec3(0.650e-6, 1.881e-6, 0.085e-6);

float mieBeta(float turbidity) { return 21e-6 * (0.35 + 0.65 * max(turbidity - 1.0, 0.2)); }

vec2 raySphere(vec3 ro, vec3 rd, float R) {
    float b = dot(ro, rd);
    float c = dot(ro, ro) - R * R;
    float h = b * b - c;
    if (h < 0.0) return vec2(-1.0);
    h = sqrt(h);
    return vec2(-b - h, -b + h);
}

// radiancja nieba w kierunku dir; sunE = natezenie slonca nad atmosfera
vec3 atmosphere(vec3 dir, vec3 sunDir, float sunE, float turbidity) {
    vec3 ro = vec3(0.0, kRg + 10.0, 0.0);
    float tTop = raySphere(ro, dir, kRt).y;
    vec2 tg = raySphere(ro, dir, kRg);
    float tMax = (tg.x > 0.0) ? tg.x : tTop;
    const int N = 20;
    const int NL = 6;
    float betaM = mieBeta(turbidity);
    float mu = dot(dir, sunDir);
    float g = 0.76;
    float phaseR = 3.0 / (16.0 * PI) * (1.0 + mu * mu);
    float phaseM = 3.0 / (8.0 * PI) * ((1.0 - g * g) * (1.0 + mu * mu)) / ((2.0 + g * g) * pow(1.0 + g * g - 2.0 * g * mu, 1.5));
    vec3 sumR = vec3(0.0), sumM = vec3(0.0);
    float odR = 0.0, odM = 0.0;
    float tPrev = 0.0;
    for (int i = 0; i < N; ++i) {
        float x = (float(i) + 0.5) / float(N);
        float t = tMax * x * x;           // gestsze probkowanie blisko obserwatora
        float tn = tMax * sq((float(i) + 1.0) / float(N));
        float ds = tn - tPrev;
        tPrev = tn;
        vec3 p = ro + dir * t;
        float h = length(p) - kRg;
        float hr = exp(-h / kHR) * ds, hm = exp(-h / kHM) * ds;
        odR += hr;
        odM += hm;
        // promien do slonca
        vec2 tsg = raySphere(p, sunDir, kRg);
        if (tsg.x > 0.0) continue;   // cien planety
        float tl = raySphere(p, sunDir, kRt).y;
        float dl = tl / float(NL);
        float odLR = 0.0, odLM = 0.0;
        for (int j = 0; j < NL; ++j) {
            vec3 q = p + sunDir * (dl * (float(j) + 0.5));
            float hq = length(q) - kRg;
            odLR += exp(-hq / kHR) * dl;
            odLM += exp(-hq / kHM) * dl;
        }
        vec3 tau = kBetaR * (odR + odLR) + betaM * 1.11 * (odM + odLM) + kBetaOzone * (odR + odLR) * 0.6;
        vec3 att = exp(-tau);
        sumR += att * hr;
        sumM += att * hm;
    }
    vec3 L = sunE * (sumR * kBetaR * phaseR + sumM * betaM * phaseM);
    // przyblizenie rozpraszania wielokrotnego: izotropowa poswiata proporcjonalna do pojedynczego rozpraszania
    // oraz bielejaca mgielka przy horyzoncie (zalezna od zmetnienia)
    float sunUp = smoothstep(-0.1, 0.3, sunDir.y);
    float hz = pow(1.0 - saturate(dir.y), 4.0);
    vec3 ss = sumR * kBetaR + sumM * betaM;
    L += sunE * ss * (0.07 + 0.05 * sunUp) * (1.0 + hz);
    L += sunE * sunUp * vec3(0.0050, 0.0062, 0.0080) * hz * (0.6 + 0.25 * turbidity) * saturate(sunDir.y * 3.0 + 0.2);
    return L * 1.9;
}

#endif
