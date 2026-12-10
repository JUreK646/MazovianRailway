// Proceduralne materialy: malowanie KM, tapicerka, wykladzina, teren, tluczen.
#ifndef PROCEDURAL_GLSL
#define PROCEDURAL_GLSL

vec3 hexLin(float r, float g, float b) { return srgbToLinear(vec3(r, g, b) / 255.0); }

// ---- Malowanie KM ER75: uv1 = (X_blender, Z_blender) ----
vec3 liveryColor(vec2 xz) {
    float z = xz.y;
    float ax = abs(xz.x);
    float fz = max(fwidth(z), 1e-4) * 0.75;
    vec3 Y = hexLin(240.0, 190.0, 0.0);     // #F0BE00
    vec3 W = hexLin(242.0, 243.0, 240.0);   // #F2F3F0
    vec3 G = hexLin(70.0, 168.0, 60.0);     // #46A83C
    vec3 R = hexLin(201.0, 206.0, 209.0);   // #C9CED1
    vec3 S = hexLin(94.0, 100.0, 104.0);    // #5E6468
    vec3 c = Y;
    c = mix(c, W, smoothstep(0.92 - fz, 0.92 + fz, z));
    c = mix(c, G, smoothstep(1.95 - fz, 1.95 + fz, z));
    c = mix(c, R, smoothstep(3.21 - fz, 3.21 + fz, z));
    float dist = abs(ax - 16.138);
    float u = saturate((3.21 - z) / 2.64);
    float dz = 0.9 + 2.3 * pow(u, 1.6);
    float below = 1.0 - smoothstep(3.21 - fz, 3.21 + fz, z);
    float e = dist - dz;
    float fd = max(fwidth(e), 1e-4) * 0.75;
    float whiteZone = (1.0 - smoothstep(-0.125 - fd, -0.125 + fd, e)) * below;
    c = mix(c, W, whiteZone);
    float sw = (1.0 - smoothstep(0.125 - fd, 0.125 + fd, abs(e))) * below;
    c = mix(c, S, sw);
    return c;
}

// ---- Voronoi 2D: x = F1, y = F2, zw = id komorki F1, oraz wektory do punktow ----
struct Voro { float f1; float f2; vec2 id; vec2 r1; vec2 r2; };
Voro voronoi(vec2 p, float jitter) {
    vec2 i = floor(p), f = fract(p);
    Voro v;
    v.f1 = 8.0; v.f2 = 8.0; v.id = vec2(0.0); v.r1 = vec2(0.0); v.r2 = vec2(0.0);
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            vec2 g = vec2(x, y);
            vec2 o = 0.5 + (hash22(i + g) - 0.5) * jitter;
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < v.f1) {
                v.f2 = v.f1; v.r2 = v.r1;
                v.f1 = d; v.r1 = r; v.id = i + g;
            } else if (d < v.f2) {
                v.f2 = d; v.r2 = r;
            }
        }
    v.f1 = sqrt(v.f1);
    v.f2 = sqrt(v.f2);
    return v;
}

vec2 dominantPlane(vec3 p, vec3 n) {
    vec3 a = abs(n);
    if (a.x > a.y && a.x > a.z) return p.zy;
    if (a.y > a.z) return p.xz;
    return p.xy;
}

// ---- Tapicerka (moquette KM): ciemny morski z zoltymi i jasnozielonymi kropkami ----
void fabricSurface(inout Surface s, vec3 lp, vec3 ln, vec4 prm0) {
    float cells = prm0.a > 0.0 ? prm0.a : 55.0;
    vec2 p = dominantPlane(lp, ln) * cells;
    float fw = length(fwidth(p));
    vec3 base = hexLin(29.0, 87.0, 71.0);     // #1D5747
    vec3 yel = hexLin(227.0, 200.0, 58.0);    // #E3C83A
    vec3 lgr = hexLin(143.0, 191.0, 74.0);    // #8FBF4A
    Voro v = voronoi(p, 0.8);
    float h = hash12(v.id * 1.37 + 3.1);
    float rad = 0.17 + 0.05 * hash12(v.id + 7.7);
    float dotM = 1.0 - smoothstep(rad - fw * 0.6, rad + fw * 0.6, v.f1);
    vec3 dc = h < 0.45 ? yel : lgr;
    dotM *= step(h, 0.85);
    // wlokna
    float fib = valueNoise(p * 7.0) * 0.6 + valueNoise(p * 15.0 + 3.0) * 0.4;
    float far = smoothstep(0.35, 0.9, fw);
    vec3 col = mix(base, dc, dotM) * mix(0.82 + 0.36 * fib, 1.0, far);
    vec3 avg = mix(base, (yel + lgr) * 0.5, 0.085);
    s.albedo = mix(col, avg, far);
    s.roughness = 0.88;
    s.metallic = 0.0;
    s.sheenColor = mix(vec3(0.16, 0.25, 0.22), s.albedo, 0.35) * 1.2;
    s.sheenRoughness = 0.45;
    s.specularScale = 0.5;
}

// ---- Wykladzina z nakrapianiem ----
void speckleSurface(inout Surface s, vec3 lp, vec3 ln, vec4 prm0) {
    vec3 base = prm0.a > 0.0 ? srgbToLinear(prm0.rgb) : hexLin(140.0, 157.0, 163.0);  // #8C9DA3
    vec2 p0 = dominantPlane(lp, ln);
    float fw0 = length(fwidth(p0));
    vec3 col = base;
    // trzy warstwy plamek o roznych skalach
    for (int k = 0; k < 3; ++k) {
        float sc = k == 0 ? 160.0 : (k == 1 ? 95.0 : 240.0);
        vec2 p = p0 * sc + float(k) * 17.3;
        float fw = fw0 * sc;
        vec2 i = floor(p), f = fract(p);
        float h = hash12(i + float(k) * 3.7);
        vec2 c = hash22(i * 1.7 + 0.3) * 0.5 + 0.25;
        float r = length(f - c);
        float rad = 0.18 + 0.12 * h;
        float m = (1.0 - smoothstep(rad - fw, rad + fw, r)) * step(0.62, h);
        vec3 sp = h > 0.9 ? vec3(0.85, 0.87, 0.88) : (h > 0.78 ? base * 0.45 : mix(base, vec3(0.30, 0.38, 0.45), 0.6));
        float vis = 1.0 - smoothstep(0.3, 0.9, fw);
        col = mix(col, sp, m * vis);
    }
    col *= 0.94 + 0.12 * valueNoise(p0 * 9.0);
    s.albedo = col;
    s.roughness = 0.52;
    s.metallic = 0.0;
}

// ---- Teren ----
// params[0].rgb trawa (sRGB), .a skala szumu makro [1/m] (0.015)
// params[1].rgb ziemia (sRGB), .a nachylenie poczatku ziemi (0.22)
// params[2].rgb zwir (sRGB), .a gestosc detalu [1/m] (1.0)
// params[3].x sila normalnych detalu (0.6), .y zmiennosc trawy (0.5), .z suche laty (0.35), .w wilgoc (0)
// uv1.x = waga zwiru (np. pobocze toru), uv1.y = waga ziemi/blota (malowane przez G2)
layout(binding = 13) uniform sampler2D tDetail;   // RG gradient, B szum, A wysokosc

void terrainSurface(inout Surface s, vec3 P, vec2 splat, vec4 p0, vec4 p1, vec4 p2, vec4 p3) {
    vec3 grass = p0.a > 0.0 || maxc(p0.rgb) > 0.0 ? srgbToLinear(p0.rgb) : hexLin(88.0, 104.0, 56.0);
    vec3 dirt = maxc(p1.rgb) > 0.0 ? srgbToLinear(p1.rgb) : hexLin(112.0, 94.0, 70.0);
    vec3 gravel = maxc(p2.rgb) > 0.0 ? srgbToLinear(p2.rgb) : hexLin(128.0, 125.0, 118.0);
    float macroS = p0.a > 0.0 ? p0.a : 0.015;
    float slope0 = p1.a > 0.0 ? p1.a : 0.22;
    float detS = p2.a > 0.0 ? p2.a : 1.0;
    float nStr = p3.x > 0.0 ? p3.x : 0.6;
    float gVar = p3.y > 0.0 ? p3.y : 0.5;
    float dry = p3.z > 0.0 ? p3.z : 0.35;
    float wet = p3.w;

    vec2 xz = P.xz;
    float m1 = texture(tNoise, xz * macroS * 0.25).r;
    float m2 = texture(tNoise, xz * macroS + 0.37).r;
    float m3 = texture(tNoise, xz * macroS * 4.0 + 0.71).g;
    float slope = 1.0 - saturate(s.Ng.y);
    float dirtW = smoothstep(slope0, slope0 + 0.18, slope + (m2 - 0.5) * 0.3);
    dirtW = saturate(dirtW + splat.y + smoothstep(0.78, 0.9, m3) * 0.5);
    float gravW = saturate(splat.x);

    // trawa: zmiennosc i suche laty
    vec3 g = grass * mix(1.0, 0.7 + 0.6 * m1, gVar);
    g = mix(g, g * vec3(0.8, 0.92, 0.75), gVar * smoothstep(0.35, 0.65, texture(tNoise, xz * macroS * 2.3 + 0.13).g));
    vec3 dryC = grass * vec3(1.35, 1.18, 0.72);
    g = mix(g, dryC, dry * smoothstep(0.45, 0.75, m2 * 0.6 + m1 * 0.4));

    // detal: wysokosc + gradient z tekstury detalu (2 skale)
    vec2 dp = xz * detS * 0.11;
    vec4 d0 = texture(tDetail, dp);
    vec4 d1 = texture(tDetail, dp * 4.37 + 0.31);
    float h0 = d0.a * 0.6 + d1.a * 0.4;
    vec2 grad = (d0.rg - 0.5) * 2.0 * 0.6 + (d1.rg - 0.5) * 2.0 * 4.37 * 0.4;
    float fw = length(fwidth(dp * 4.37 * 64.0));
    float detFade = 1.0 - smoothstep(0.6, 3.0, fw);
    float fine = d1.b;

    vec3 col = mix(g, dirt * (0.85 + 0.3 * m3), dirtW);
    vec3 gr = gravel * (0.7 + 0.6 * texture(tNoise, xz * detS * 11.0).a);
    col = mix(col, mix(gravel, gr, detFade), gravW);
    col *= mix(1.0, 0.82 + 0.36 * fine * (0.6 + 0.4 * h0), detFade);
    // bliski detal (zdzbla/grudki): wysoka czestotliwosc, wygaszana z odlegloscia
    vec2 cp = xz * detS * 3.3;
    float cfw = length(fwidth(cp)) * 64.0;
    float close = 1.0 - smoothstep(0.5, 2.5, cfw);
    if (close > 0.0) {
        vec4 dc = texture(tDetail, cp);
        float blades = texture(tNoise, cp * 2.7).a;
        col *= mix(1.0, 0.78 + 0.32 * dc.a + 0.18 * (blades - 0.5), close * (1.0 - gravW));
        grad += (dc.rg - 0.5) * 2.0 * 3.3 * 0.6 * close;
    }
    float rough = mix(mix(0.92, 0.97, dirtW), 0.86, gravW);
    rough = mix(rough, 0.35, wet * (1.0 - gravW * 0.5));
    col *= mix(1.0, 0.6, wet * dirtW);

    vec3 bump = vec3(grad.x, 0.0, grad.y) * nStr * 0.5 * detFade * (1.0 + gravW);
    s.N = normalize(s.Ng - bump + s.Ng * dot(bump, s.Ng));
    s.albedo = col;
    s.roughness = rough;
    s.metallic = 0.0;
    s.occlusion = mix(1.0, 0.75 + 0.25 * h0 * 0.67, detFade);
    s.specularScale = 0.7;
}

// ---- Tluczen ----
// params[0].rgb kolor (sRGB, domyslnie szary granit), .a rozmiar kamienia [m] (0.05)
// params[1].x udzial rdzawych kamieni (0.12), .y sila wypuklosci (1.0), .z jasnosc spoin (0.35), .w zabrudzenie (0)
struct Stone { float h; float edge; vec2 id; vec2 g; };
Stone stoneLayer(vec2 p, float seed) {
    Voro v = voronoi(p, 0.95);
    Stone st;
    st.edge = v.f2 - v.f1;
    float prof = pow(smoothstep(0.0, 0.5, st.edge), 0.6);
    st.id = v.id + seed;
    st.h = prof * (0.75 + 0.35 * hash12(st.id * 1.7));
    // gradient profilu (analitycznie z wektorow do punktow komorek)
    vec2 ge = v.r1 / max(v.f1, 1e-4) - v.r2 / max(v.f2, 1e-4);
    float dprof = st.edge < 0.5 ? 0.6 * pow(max(smoothstep(0.0, 0.5, st.edge), 1e-3), -0.4) * 2.0 : 0.0;
    st.g = -ge * dprof;
    return st;
}

void ballastSurface(inout Surface s, vec3 P, vec4 p0, vec4 p1) {
    vec3 base = maxc(p0.rgb) > 0.0 ? srgbToLinear(p0.rgb) : hexLin(122.0, 120.0, 116.0);
    float size = p0.a > 0.0 ? p0.a : 0.05;
    float rust = p1.x > 0.0 ? p1.x : 0.12;
    float bumpS = p1.y > 0.0 ? p1.y : 1.0;
    float gapL = p1.z > 0.0 ? p1.z : 0.35;
    float dirt = p1.w;
    vec2 p = dominantPlane(P, s.Ng) / size;
    float fw = length(fwidth(p));
    float detail = 1.0 - smoothstep(0.3, 1.2, fw);
    vec3 avg = base * 0.86;
    if (detail <= 0.0) {
        s.albedo = avg * mix(1.0, 0.75, dirt);
        s.roughness = 0.82;
        s.metallic = 0.0;
        s.occlusion = 0.8;
        return;
    }
    // dwie nakladajace sie warstwy kamieni - wyzszy wygrywa (lamie mozaike)
    Stone a = stoneLayer(p, 0.0);
    Stone b = stoneLayer(p * 1.31 + vec2(17.3, 5.1), 91.7);
    b.h *= 0.92;
    Stone st = a.h >= b.h ? a : b;
    float h1 = hash12(st.id), h2 = hash12(st.id + 13.1), h3 = hash12(st.id * 0.7 + 5.3);
    // granit: jasnosc i lekki odcien na kamien
    vec3 stone = base * (0.55 + 0.8 * h1);
    vec3 tint = mix(vec3(0.93, 0.97, 1.05), vec3(1.06, 1.0, 0.92), h3);
    stone *= tint;
    stone = mix(stone, stone * vec3(1.18, 0.98, 0.82), step(1.0 - rust, h2) * 0.7);
    // ziarno granitu
    float grain = texture(tNoise, p * 0.37 + st.id * 0.013).a;
    float grain2 = texture(tDetail, p * 0.11).b;
    stone *= 0.82 + 0.3 * grain * mix(1.0, 0.5, smoothstep(0.2, 0.8, fw)) + 0.1 * (grain2 - 0.5);
    stone = mix(stone, stone * vec3(0.75, 0.68, 0.6), dirt);
    vec3 gap = base * gapL * 0.35;
    float hgt = max(a.h, b.h);
    vec3 col = mix(gap, stone, smoothstep(0.02, 0.22, hgt));
    s.albedo = mix(avg, col, detail);
    // normalna: losowe nachylenie scianki kamienia + zaokraglenie krawedzi
    vec2 tilt = (hash22(st.id * 3.1) - 0.5) * 1.1;
    vec2 grad2 = (tilt * smoothstep(0.05, 0.3, hgt) + st.g * 0.3) * bumpS * detail;
    vec3 t1, t2;
    vec3 an = abs(s.Ng);
    if (an.x > an.y && an.x > an.z) { t1 = vec3(0, 0, 1); t2 = vec3(0, 1, 0); }
    else if (an.y > an.z) { t1 = vec3(1, 0, 0); t2 = vec3(0, 0, 1); }
    else { t1 = vec3(1, 0, 0); t2 = vec3(0, 1, 0); }
    vec3 bump = t1 * grad2.x + t2 * grad2.y;
    s.N = normalize(s.Ng - (bump - s.Ng * dot(bump, s.Ng)));
    s.roughness = mix(0.82, 0.62 + 0.25 * h3, detail);
    s.metallic = 0.0;
    s.occlusion = mix(0.8, mix(0.25, 1.0, smoothstep(0.0, 0.35, hgt)), detail);
}

#endif
