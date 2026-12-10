// ============================================================================
//  SWIAT - teren: wysokosci (szum + splaszczenie przy torze + nasypy + dolina rzeki + drogi + zaklad),
//  pola uprawne (pasy - "szachownica" Mazowsza), lasy, kafle terenu z LOD i spodnicami, woda.
// ============================================================================
#include "world/world_internal.h"
#include "core/log.h"

#include <algorithm>
#include <thread>

namespace world::detail {

// ---------------------------------------------------------------- DistField
void DistField::build(float half, float cs, float radius) {
    cell = cs;
    x0 = -half;
    z0 = -half;
    nx = nz = int(std::ceil(2.f * half / cs)) + 1;
    idx.assign(size_t(nx) * nz, -1);
    std::vector<float> best(size_t(nx) * nz, 1e9f);
    int R = int(std::ceil(radius / cs));
    for (size_t i = 0; i < pts.size(); ++i) {
        const glm::vec2 p = pts[i];
        int cx = int(std::floor((p.x - x0) / cs)), cz = int(std::floor((p.y - z0) / cs));
        for (int z = std::max(0, cz - R); z <= std::min(nz - 1, cz + R + 1); ++z)
            for (int x = std::max(0, cx - R); x <= std::min(nx - 1, cx + R + 1); ++x) {
                float wx = x0 + (x + 0.5f) * cs - p.x, wz = z0 + (z + 0.5f) * cs - p.y;
                float d2 = wx * wx + wz * wz;
                size_t k = size_t(z) * nx + x;
                if (d2 < best[k] && d2 < (radius + cs) * (radius + cs)) {
                    best[k] = d2;
                    idx[k] = int32_t(i);
                }
            }
    }
}

float DistField::query(float x, float z, int* iOut, float* tOut) const {
    if (idx.empty()) return 1e9f;
    int cx = int(std::floor((x - x0) / cell)), cz = int(std::floor((z - z0) / cell));
    if (cx < 0 || cz < 0 || cx >= nx || cz >= nz) return 1e9f;
    int h = idx[size_t(cz) * nx + cx];
    if (h < 0) return 1e9f;
    glm::vec2 q(x, z);
    float best = 1e9f;
    int bi = h;
    float bt = 0.f;
    int ln = line[size_t(h)];
    int n = int(pts.size());
    for (int i = std::max(0, h - 6); i <= std::min(n - 2, h + 6); ++i) {
        if (line[size_t(i)] != ln || line[size_t(i + 1)] != ln) continue;
        glm::vec2 a = pts[size_t(i)], b = pts[size_t(i + 1)];
        glm::vec2 ab = b - a;
        float l2 = glm::dot(ab, ab);
        float t = l2 > 1e-9f ? std::clamp(glm::dot(q - a, ab) / l2, 0.f, 1.f) : 0.f;
        float d = glm::length(q - (a + ab * t));
        if (d < best) {
            best = d;
            bi = i;
            bt = t;
        }
    }
    if (best > 1e8f) best = glm::length(q - pts[size_t(h)]);
    if (iOut) *iOut = bi;
    if (tOut) *tOut = bt;
    return best;
}

// ---------------------------------------------------------------- teren naturalny
float naturalHeight(float x, float z) {
    return 3.4f * fbm(x / 2600.f, z / 2600.f, 3, 101) + 1.1f * fbm(x / 750.f, z / 750.f, 3, 202) +
           0.22f * valueNoise(x / 130.f, z / 130.f, 303);
}

NearTrack nearestTrack(const WorldData& W, float x, float z, float maxD) {
    NearTrack r{1e9f, 0.f, 0.f, -1, {1, 0}};
    int i;
    float t;
    float d = W.trackField.query(x, z, &i, &t);
    if (d > maxD || d > 1e8f) return r;
    const auto& P = W.trackField.pts;
    size_t j = std::min(size_t(i) + 1, P.size() - 1);
    r.d = d;
    r.y = lerpf(W.trackPts[size_t(i)].y, W.trackPts[j].y, t);
    r.s = lerpf(W.trackPts[size_t(i)].s, W.trackPts[j].s, t);
    r.path = W.trackPts[size_t(i)].path;
    glm::vec2 dd = P[j] - P[size_t(i)];
    r.dirXZ = glm::length(dd) > 1e-6f ? glm::normalize(dd) : glm::vec2(1, 0);
    glm::vec2 q = glm::vec2(x, z) - (P[size_t(i)] + dd * t);
    r.side = glm::dot(q, glm::vec2(-r.dirXZ.y, r.dirXZ.x));
    return r;
}

float distToRiver(const WorldData& W, float x, float z, float* level) {
    int i;
    float t;
    float d = W.riverField.query(x, z, &i, &t);
    if (level) {
        if (d < 1e8f) {
            size_t j = std::min(size_t(i) + 1, W.riverLevel.size() - 1);
            *level = lerpf(W.riverLevel[size_t(i)], W.riverLevel[j], t);
        } else *level = 0.f;
    }
    return d;
}

float distToRoad(const WorldData& W, float x, float z, float* roadY, int* road) {
    int i;
    float t;
    float d = W.roadField.query(x, z, &i, &t);
    if (d < 1e8f) {
        size_t j = std::min(size_t(i) + 1, W.roadPtY.size() - 1);
        if (roadY) *roadY = lerpf(W.roadPtY[size_t(i)], W.roadPtY[j], t);
        if (road) *road = W.roadPtRoad[size_t(i)];
    }
    return d;
}

glm::vec2 plantPt(const WorldData& W, float u, float v) {
    glm::vec3 p = W.plantToWorld * glm::vec3(u, v, 1.f);
    return {p.x, p.y};
}
bool inPlant(const WorldData& W, float x, float z, float margin) {
    glm::vec3 q = W.worldToPlant * glm::vec3(x, z, 1.f);
    return q.x >= W.plantMin.x - margin && q.x <= W.plantMax.x + margin && q.y >= W.plantMin.y - margin &&
           q.y <= W.plantMax.y + margin;
}
static float plantMask(const WorldData& W, float x, float z) {
    glm::vec3 q = W.worldToPlant * glm::vec3(x, z, 1.f);
    float dx = std::max(W.plantMin.x - q.x, q.x - W.plantMax.x);
    float dz = std::max(W.plantMin.y - q.y, q.y - W.plantMax.y);
    float d = std::max(dx, dz);
    return 1.f - sstep(0.f, 40.f, d);
}
bool inBridge(const WorldData& W, float s) {
    const TestTrack& T = W.track;
    return (s > T.sBridge0 - 0.5f && s < T.sBridge1 + 0.5f) || (s > T.sBridgeB0 - 0.5f && s < T.sBridgeB1 + 0.5f);
}

float flattenedGround(const WorldData& W, float x, float z, const NearTrack& nt) {
    float h = naturalHeight(x, z);
    float level = 0.f;
    float dr = distToRiver(W, x, z, &level);
    float hw = W.riverHalfWidth;
    float rmask = dr < 1e8f ? 1.f - sstep(hw + 20.f, hw + 90.f, dr) : 0.f;
    if (nt.d < 220.f) {
        float w = sstep(220.f, 30.f, nt.d) * (1.f - rmask);
        h = lerpf(h, nt.y - 1.3f, w);
    }
    if (dr < 200.f) {
        float bank;
        if (dr < hw) bank = level - 1.4f * (1.f - (dr / hw) * (dr / hw)) - 0.1f;
        else if (dr < hw + 2.5f) bank = lerpf(level - 0.1f, level + 0.6f, (dr - hw) / 2.5f);
        else bank = level + 0.6f + (dr - hw - 2.5f) / 6.f;
        h = std::min(h, bank);
    }
    // nasyp za peronami (peron nie stoi na "murze" 2 m)
    if (nt.path == -1 && nt.d < 80.f) {
        for (const auto& st : W.track.st) {
            if (nt.s < st.sStart - 45.f || nt.s > st.sEnd + 45.f || nt.side * float(st.side) <= 0.f) continue;
            float w = sstep(st.sStart - 45.f, st.sStart - 8.f, nt.s) * (1.f - sstep(st.sEnd + 8.f, st.sEnd + 45.f, nt.s)) *
                      (1.f - sstep(14.f, 60.f, nt.d));
            h = lerpf(h, nt.y + 0.3f, w);
        }
    }
    float pm = plantMask(W, x, z);
    if (pm > 0.f) h = lerpf(h, W.plantLevel, pm);
    float ry = 0.f;
    int ri = -1;
    float dd = distToRoad(W, x, z, &ry, &ri);
    if (dd < 30.f && ri >= 0) {
        float hw2 = W.roads[size_t(ri)].width * 0.5f;
        float m = 1.f - sstep(hw2 + 0.6f, hw2 + 9.f, dd);
        h = lerpf(h, ry - 0.12f, m);
    }
    return h;
}

float groundHeightAt(const WorldData& W, float x, float z) {
    NearTrack nt = nearestTrack(W, x, z, 230.f);
    float h = flattenedGround(W, x, z, nt);
    if (nt.d < 90.f && !inBridge(W, nt.s)) {
        float yf = nt.y - 0.71f;
        float lo = yf - std::max(0.f, nt.d - 3.6f) / 1.5f;
        float hi = yf + std::max(0.f, nt.d - 4.6f) / 1.5f;
        h = std::clamp(h, lo, hi);
    }
    return h;
}

// ---------------------------------------------------------------- pola / las / kolory
float forestMask(const WorldData& W, float x, float z) {
    float f = fbm(x / 1100.f, z / 1100.f, 4, 909) + 0.35f * fbm(x / 260.f, z / 260.f, 2, 910);
    // wiekszy bor na wschodzie i polnocnym zachodzie (horyzont), mniej w srodku petli
    f += 0.30f * sstep(1700.f, 2500.f, x) + 0.25f * sstep(-1900.f, -2700.f, x) + 0.22f * sstep(-2000.f, -2800.f, z);
    float r = std::sqrt(x * x + z * z);
    f -= 0.12f * (1.f - sstep(600.f, 1300.f, r));
    float m = sstep(0.20f, 0.28f, f);
    if (m <= 0.f) return 0.f;
    NearTrack nt = nearestTrack(W, x, z, 120.f);
    m *= sstep(38.f, 70.f, nt.d);
    if (inPlant(W, x, z, 60.f)) return 0.f;
    float dr = distToRiver(W, x, z);
    m *= sstep(14.f, 30.f, dr);
    float dd = distToRoad(W, x, z);
    m *= sstep(9.f, 16.f, dd);
    float dv = glm::length(glm::vec2(x, z) - W.villageCenter);
    m *= sstep(380.f, 480.f, dv);
    return m;
}

// Pola: bloki 480 m (wyrownane do siatki 8 m terenu), kazdy podzielony na 2 czesci, w czesci pasy
// o szerokosci 16..56 m (wielokrotnosc 8 m) wzdluz X albo Z - granice pol leza na krawedziach trojkatow.
int fieldCrop(float x, float z) {
    const float B = 480.f;
    int bx = int(std::floor(x / B)), bz = int(std::floor(z / B));
    float fx = x - bx * B, fz = z - bz * B;
    bool splitX = hashF(bx, bz, 61) < 0.5f;
    float sp = 8.f * std::floor((0.3f + 0.4f * hashF(bx, bz, 62)) * B / 8.f);
    int sub = ((splitX ? fx : fz) < sp) ? 0 : 1;
    int key = bx * 2 + sub;
    if (hashF(key, bz, 63) < 0.17f) return kSurfMeadow;  // caly blok: laka/pastwisko
    bool alongX = hashF(key, bz, 64) < 0.5f;
    float w = 8.f * float(2 + int(hashF(key, bz, 65) * 6.f));
    float c = alongX ? fz : fx;
    int strip = int(std::floor(c / w));
    float h = hashF(key * 131 + strip, bz, 66);
    static const int crops[] = {kSurfWheat, kSurfWheat, kSurfWheat, kSurfBarley, kSurfPlowed, kSurfPlowed, kSurfMaize, kSurfMaize,
                                kSurfPotato, kSurfFallow, kSurfBeet, kSurfDisked, kSurfMeadow, kSurfMeadow, kSurfWheat, kSurfDisked};
    return crops[int(h * 16.f) & 15];
}

glm::vec3 surfaceColor(int cls) {
    static const glm::vec3 c[kSurfCount] = {
        {0.43f, 0.50f, 0.26f},  // pobocze toru
        {0.40f, 0.52f, 0.22f},  // laka
        {0.33f, 0.47f, 0.22f},  // laka wilgotna
        {0.80f, 0.71f, 0.45f},  // scierniско pszenicy
        {0.85f, 0.79f, 0.56f},  // jeczmien
        {0.44f, 0.35f, 0.26f},  // podorywka
        {0.26f, 0.38f, 0.13f},  // kukurydza
        {0.33f, 0.43f, 0.19f},  // ziemniaki
        {0.55f, 0.56f, 0.32f},  // odlog
        {0.24f, 0.43f, 0.16f},  // buraki
        {0.62f, 0.55f, 0.38f},  // talerzowane scierniско
        {0.26f, 0.30f, 0.15f},  // sciolka lesna
        {0.52f, 0.52f, 0.50f},  // plac zakladu
    };
    return c[std::clamp(cls, 0, kSurfCount - 1)];
}

int surfaceClass(const WorldData& W, float x, float z, const NearTrack& nt) {
    if (inPlant(W, x, z, 0.f)) {
        glm::vec3 q = W.worldToPlant * glm::vec3(x, z, 1.f);
        return (q.y > 300.f || q.x < -248.f) ? kSurfMeadow : kSurfYard;
    }
    if (nt.d < 14.f) return kSurfVerge;
    if (forestMask(W, x, z) > 0.5f) return kSurfForest;
    float dr = distToRiver(W, x, z);
    if (dr < W.riverHalfWidth + 30.f) return kSurfWetMeadow;
    if (distToRoad(W, x, z) < 7.f) return kSurfVerge;
    if (glm::length(glm::vec2(x, z) - W.villageCenter) < 330.f && distToRoad(W, x, z) < 55.f) return kSurfMeadow;
    if (dr < 220.f && hashF(int(x / 480.f), int(z / 480.f), 67) < 0.6f) return kSurfWetMeadow;
    return fieldCrop(x, z);
}

glm::vec3 groundColorS(const WorldData& W, float x, float z, float h, const NearTrack& nt) {
    (void)h;
    glm::vec3 col = surfaceColor(surfaceClass(W, x, z, nt));
    float rd = distToRoad(W, x, z);
    if (rd < 6.f) col = glm::mix(glm::vec3(0.52f, 0.49f, 0.42f), col, sstep(2.f, 6.f, rd));
    if (nt.d < 4.f) col = glm::vec3(0.52f, 0.49f, 0.44f);
    return col;
}

glm::vec3 groundColor(const WorldData& W, float x, float z, float h, const NearTrack& nt) {
    return groundColorS(W, x, z, h, nt);
}

// ---------------------------------------------------------------- geografia: zaklad, rzeka, drogi
static std::vector<glm::vec2> catmull(const std::vector<glm::vec2>& c, float step) {
    std::vector<glm::vec2> dense;
    if (c.size() < 2) {
        dense.assign(c.begin(), c.end());
        return dense;
    }
    for (size_t i = 0; i + 1 < c.size(); ++i) {
        glm::vec2 p0 = c[i > 0 ? i - 1 : 0], p1 = c[i], p2 = c[i + 1], p3 = c[std::min(i + 2, c.size() - 1)];
        int n = std::max(2, int(glm::length(p2 - p1) / 1.f));
        for (int k = 0; k < n; ++k) {
            float t = float(k) / n, t2 = t * t, t3 = t2 * t;
            dense.push_back(0.5f * ((2.f * p1) + (-p0 + p2) * t + (2.f * p0 - 5.f * p1 + 4.f * p2 - p3) * t2 +
                                    (-p0 + 3.f * p1 - 3.f * p2 + p3) * t3));
        }
    }
    dense.push_back(c.back());
    // rowne odstepy
    std::vector<glm::vec2> out{dense[0]};
    float acc = 0.f;
    for (size_t i = 1; i < dense.size(); ++i) {
        float l = glm::length(dense[i] - dense[i - 1]);
        acc += l;
        while (acc >= step) {
            acc -= step;
            float t = l > 1e-6f ? 1.f - acc / l : 1.f;
            out.push_back(glm::mix(dense[i - 1], dense[i], t));
        }
    }
    if (glm::length(out.back() - dense.back()) > 0.3f * step) out.push_back(dense.back());
    return out;
}

void buildTrackField(WorldData& W) {
    DistField& F = W.trackField;
    F.pts.clear();
    F.line.clear();
    W.trackPts.clear();
    auto addPath = [&](const SampledPath& p, int id) {
        for (float s = 0.f; s <= p.len; s += 2.f) {
            PathSample q = p.at(s);
            F.pts.push_back({q.pos.x, q.pos.z});
            F.line.push_back(id);
            W.trackPts.push_back({q.pos.y, s, id});
        }
    };
    // glowny: odstawczy + petla jako jedna lamana; dla ciaglosci zamkniecia dodaj punkt koncowy
    addPath(W.track.path, -1);
    for (size_t i = 0; i < W.extra.size(); ++i) addPath(W.extra[i], int(i));
    F.build(W.terrainHalf + 200.f, 8.f, 240.f);
}

void buildGeography(WorldData& W) {
    const TestTrack& T = W.track;
    const SampledPath& P = T.path;
    // ---- zaklad (uklad: u wzdluz toru odstawczego od kozla oporowego, v w prawo)
    {
        PathSample s0 = P.at(0.f);
        glm::vec3 d = P.dirH(0.f), rt = P.rightH(0.f);
        W.plantToWorld = glm::mat3(glm::vec3(d.x, d.z, 0.f), glm::vec3(rt.x, rt.z, 0.f), glm::vec3(s0.pos.x, s0.pos.z, 1.f));
        W.worldToPlant = glm::inverse(W.plantToWorld);
        W.plantMin = {-270.f, -32.f};
        W.plantMax = {238.f, 385.f};
        W.plantLevel = s0.pos.y - 0.9f;
        W.hallCenter = plantPt(W, 61.f, -3.25f);
        W.hallDir = {d.x, d.z};
    }
    // ---- rzeka Muchawka: z polnocy, most 1 (prosta polnocna), wnetrze petli, most 2 (luk NW), na zachod
    {
        float sb1 = 0.5f * (T.sBridge0 + T.sBridge1), sb2 = 0.5f * (T.sBridgeB0 + T.sBridgeB1);
        PathSample b1 = P.at(sb1), b2 = P.at(sb2);
        glm::vec3 n1v = P.rightH(sb1), n2v = P.rightH(sb2);
        glm::vec2 B1(b1.pos.x, b1.pos.z), B2(b2.pos.x, b2.pos.z), n1(n1v.x, n1v.z), n2(n2v.x, n2v.z);
        float H = W.terrainHalf - 5.f;
        glm::vec2 north = B1 + n1 * ((B1.y + H) / std::max(0.3f, -n1.y));
        north.y = -H;
        glm::vec2 mid = 0.5f * (B1 - n1 * 260.f + B2 - n2 * 260.f);
        glm::vec2 toC = glm::normalize(-mid);
        std::vector<glm::vec2> cps = {north + glm::vec2(150.f, 0.f), B1 + n1 * 700.f + glm::vec2(-120.f, 0.f), B1 + n1 * 260.f,
                                      B1 + n1 * 70.f, B1 + n1 * 25.f, B1, B1 - n1 * 25.f, B1 - n1 * 70.f,
                                      B1 - n1 * 240.f + glm::vec2(-60.f, 0.f), mid + toC * 160.f,
                                      B2 - n2 * 240.f, B2 - n2 * 70.f, B2 - n2 * 25.f, B2, B2 + n2 * 25.f, B2 + n2 * 70.f,
                                      B2 + n2 * 400.f, B2 + n2 * 900.f + glm::vec2(0.f, 160.f)};
        // koniec na krawedzi zachodniej
        glm::vec2 last = cps.back();
        cps.push_back({-H, last.y + 80.f});
        std::vector<glm::vec2> r = catmull(cps, 4.f);
        // meandry (zerowane przy mostach)
        std::vector<glm::vec2> rr = r;
        for (size_t i = 1; i + 1 < r.size(); ++i) {
            float dB = std::min(glm::length(r[i] - B1), glm::length(r[i] - B2));
            float amp = 22.f * sstep(90.f, 260.f, dB);
            glm::vec2 t = glm::normalize(r[i + 1] - r[i - 1]);
            glm::vec2 nn(-t.y, t.x);
            float ph = float(i) * 4.f;
            rr[i] = r[i] + nn * amp * (std::sin(ph / 190.f) * 0.7f + std::sin(ph / 77.f + 1.3f) * 0.3f);
        }
        W.river = catmull(rr, 4.f);
        // obciecie do terenu
        std::vector<glm::vec2> clip;
        for (auto& p : W.river)
            if (std::abs(p.x) < W.terrainHalf + 100.f && std::abs(p.y) < W.terrainHalf + 100.f) clip.push_back(p);
        W.river = clip;
        // poziom wody: teren - 4 m, wygladzony, nierosnacy z biegiem rzeki, ponizej mostow
        size_t n = W.river.size();
        std::vector<float> lv(n);
        for (size_t i = 0; i < n; ++i) lv[i] = naturalHeight(W.river[i].x, W.river[i].y) - 3.8f;
        std::vector<float> sm(n);
        for (size_t i = 0; i < n; ++i) {
            double a = 0;
            int c = 0;
            for (long k = long(i) - 60; k <= long(i) + 60; ++k)
                if (k >= 0 && k < long(n)) { a += lv[size_t(k)]; ++c; }
            sm[i] = float(a / c);
        }
        for (size_t i = 0; i < n; ++i) {
            float dB1 = glm::length(W.river[i] - B1), dB2 = glm::length(W.river[i] - B2);
            if (dB1 < 150.f) sm[i] = std::min(sm[i], b1.pos.y - 4.6f);
            if (dB2 < 150.f) sm[i] = std::min(sm[i], b2.pos.y - 4.6f);
        }
        for (size_t i = 1; i < n; ++i) sm[i] = std::min(sm[i], sm[i - 1] - 0.0004f * 4.f);
        W.riverLevel = sm;
        W.riverField.pts = W.river;
        W.riverField.line.assign(W.river.size(), 0);
        W.riverField.build(W.terrainHalf + 200.f, 8.f, 210.f);
    }
    // ---- drogi
    {
        W.roads.clear();
        glm::vec2 gA = plantPt(W, 120.f, W.plantMax.y);
        Road A;
        A.asphalt = true;
        A.width = 6.f;
        A.name = "ul. Fabryczna (do Siedlec)";
        std::vector<glm::vec2> ca = {plantPt(W, 120.f, W.plantMax.y - 60.f), gA, gA + glm::vec2(40.f, 260.f),
                                     gA + glm::vec2(-40.f, 700.f), {gA.x + 60.f, W.terrainHalf - 2.f}};
        // droga gruntowa B: brama wschodnia -> przejazd 1 -> wnetrze petli (wies) -> przejazd 2 -> polnoc
        PathSample c1 = P.at(T.sCrossing1), c2 = P.at(T.sCrossing2);
        glm::vec3 m1 = P.rightH(T.sCrossing1), m2 = P.rightH(T.sCrossing2);
        glm::vec2 C1(c1.pos.x, c1.pos.z), C2(c2.pos.x, c2.pos.z), N1(m1.x, m1.z), N2(m2.x, m2.z);
        W.villageCenter = glm::mix(C1 - N1 * 60.f, C2 - N2 * 60.f, 0.58f) + glm::vec2(-120.f, 0.f);
        Road B;
        B.width = 4.5f;
        B.name = "droga gruntowa";
        glm::vec2 gB = plantPt(W, W.plantMax.x - 40.f, 150.f);
        std::vector<glm::vec2> cb = {plantPt(W, W.plantMax.x - 90.f, 150.f), gB, gB + glm::vec2(140.f, 30.f),
                                     C1 + N1 * 110.f + glm::vec2(-120.f, 0.f), C1 + N1 * 45.f, C1 + N1 * 20.f, C1,
                                     C1 - N1 * 20.f, C1 - N1 * 45.f, C1 - N1 * 150.f + glm::vec2(-40.f, 0.f),
                                     glm::mix(C1, C2, 0.32f) + glm::vec2(-90.f, 0.f), W.villageCenter,
                                     glm::mix(C1, C2, 0.82f) + glm::vec2(40.f, 0.f), C2 - N2 * 140.f, C2 - N2 * 45.f,
                                     C2 - N2 * 20.f, C2, C2 + N2 * 20.f, C2 + N2 * 45.f, C2 + N2 * 220.f,
                                     {C2.x - 250.f, -W.terrainHalf + 2.f}};
        Road C;
        C.width = 5.f;
        C.asphalt = true;
        C.name = "ul. Kolejowa";
        glm::vec2 V = W.villageCenter;
        std::vector<glm::vec2> cc = {V + glm::vec2(-6.f, 0.f), V + glm::vec2(-260.f, 40.f), V + glm::vec2(-560.f, 10.f),
                                     V + glm::vec2(-760.f, -60.f)};
        for (auto* pr : {&A, &B, &C}) {
            const auto& ctrl = pr == &A ? ca : (pr == &B ? cb : cc);
            std::vector<glm::vec2> d = catmull(ctrl, 2.f);
            for (auto& p : d) pr->pts.push_back({p.x, 0.f, p.y});
            W.roads.push_back(*pr);
        }
        // niweleta: teren bez drog, wygladzona; przy przejazdach = glowka szyny
        for (auto& rd : W.roads) {
            std::vector<float> h(rd.pts.size());
            for (size_t i = 0; i < rd.pts.size(); ++i) h[i] = groundHeightAt(W, rd.pts[i].x, rd.pts[i].z) + 0.15f;
            std::vector<float> s2(h.size());
            for (size_t i = 0; i < h.size(); ++i) {
                double a = 0;
                int c = 0;
                for (long k = long(i) - 15; k <= long(i) + 15; ++k)
                    if (k >= 0 && k < long(h.size())) { a += h[size_t(k)]; ++c; }
                s2[i] = float(a / c);
            }
            for (size_t i = 0; i < h.size(); ++i) {
                glm::vec2 p(rd.pts[i].x, rd.pts[i].z);
                NearTrack nt = nearestTrack(W, p.x, p.y, 80.f);
                float y = s2[i];
                if (nt.d < 70.f) y = lerpf(y, nt.y - 0.01f, 1.f - sstep(9.f, 60.f, nt.d));
                // nad rzeka: przepust (droga nie schodzi do doliny)
                float lv = 0.f;
                float drv = distToRiver(W, p.x, p.y, &lv);
                if (drv < 45.f) y = std::max(y, lerpf(lv + 2.0f, y, sstep(15.f, 45.f, drv)));
                rd.pts[i].y = y;
            }
        }
        W.roadField.pts.clear();
        W.roadField.line.clear();
        W.roadPtRoad.clear();
        W.roadPtY.clear();
        for (size_t r = 0; r < W.roads.size(); ++r)
            for (auto& p : W.roads[r].pts) {
                W.roadField.pts.push_back({p.x, p.z});
                W.roadField.line.push_back(int(r));
                W.roadPtRoad.push_back(int(r));
                W.roadPtY.push_back(p.y);
            }
        W.roadField.build(W.terrainHalf + 200.f, 8.f, 40.f);
    }
}

// ---------------------------------------------------------------- kafle terenu
namespace {
template <class F>
void parallelFor(int n, F&& f) {
    int nt = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
    std::vector<std::thread> th;
    for (int t = 0; t < nt; ++t)
        th.emplace_back([&, t]() {
            for (int i = t; i < n; i += nt) f(i);
        });
    for (auto& x : th) x.join();
}
}  // namespace

void buildTerrain(WorldData& W, gfx::Renderer& r) {
    const float half = W.terrainHalf;
    const float cs = 8.f;
    const int N = int(2.f * half / cs) + 1;  // 751
    W.hgCell = cs;
    W.hgN = N;
    W.hgH.assign(size_t(N) * N, 0.f);
    std::vector<glm::vec3> col(size_t(N) * N);
    std::vector<float> dTrack(size_t(N) * N);
    parallelFor(N, [&](int j) {
        for (int i = 0; i < N; ++i) {
            float x = -half + i * cs, z = -half + j * cs;
            NearTrack nt = nearestTrack(W, x, z, 230.f);
            float h = flattenedGround(W, x, z, nt);
            if (nt.d < 90.f && !inBridge(W, nt.s)) {
                float yf = nt.y - 0.71f;
                h = std::clamp(h, yf - std::max(0.f, nt.d - 3.6f) / 1.5f, yf + std::max(0.f, nt.d - 4.6f) / 1.5f);
            }
            size_t k = size_t(j) * N + i;
            W.hgH[k] = h;
            // otwor w terenie tylko tam, gdzie jest siatka torowiska (nie w hali i nie pod mostami)
            bool corridor = !(nt.path <= 0 && nt.s < W.track.sHallEnd + 3.f) && !(nt.path == -1 && inBridge(W, nt.s)) &&
                            !(nt.path == -1 && (inBridge(W, nt.s - 12.f) || inBridge(W, nt.s + 12.f)));
            dTrack[k] = corridor ? nt.d : 1e9f;
            col[k] = groundColorS(W, x, z, h, nt);
        }
    });
    auto H = [&](int i, int j) {
        i = std::clamp(i, 0, N - 1);
        j = std::clamp(j, 0, N - 1);
        return W.hgH[size_t(j) * N + i];
    };
    // klasa powierzchni w srodkach komorek
    std::vector<uint8_t> cls(size_t(N - 1) * (N - 1));
    parallelFor(N - 1, [&](int j) {
        for (int i = 0; i < N - 1; ++i) {
            float x = -half + (i + 0.5f) * cs, z = -half + (j + 0.5f) * cs;
            NearTrack nt = nearestTrack(W, x, z, 60.f);
            cls[size_t(j) * (N - 1) + i] = uint8_t(surfaceClass(W, x, z, nt));
        }
    });
    auto clsAt = [&](int i, int j) {
        i = std::clamp(i, 0, N - 2);
        j = std::clamp(j, 0, N - 2);
        return int(cls[size_t(j) * (N - 1) + i]);
    };
    const int tilesN = 15;
    const int cellsPerTile = (N - 1) / tilesN;  // 50
    const int strides[4] = {1, 2, 5, 10};
    const float ranges[5] = {0.f, 650.f, 1700.f, 3400.f, 1e9f};
    int made = 0, trisAll = 0;
    for (int tz = 0; tz < tilesN; ++tz)
        for (int tx = 0; tx < tilesN; ++tx) {
            int i0 = tx * cellsPerTile, j0 = tz * cellsPerTile;
            float minD = 1e9f;
            for (int j = j0; j <= j0 + cellsPerTile; j += 2)
                for (int i = i0; i <= i0 + cellsPerTile; i += 2) minD = std::min(minD, dTrack[size_t(j) * N + i]);
            bool needL0 = minD < 900.f;
            for (int L = needL0 ? 0 : 1; L < 4; ++L) {
                int st = strides[L];
                int n = cellsPerTile / st;
                std::vector<gfx::Vertex> verts;
                std::vector<uint32_t> grid(size_t(n + 1) * (n + 1));
                for (int b = 0; b <= n; ++b)
                    for (int a = 0; a <= n; ++a) {
                        int i = i0 + a * st, j = j0 + b * st;
                        float x = -half + i * cs, z = -half + j * cs;
                        gfx::Vertex v;
                        v.pos = {x, H(i, j), z};
                        v.normal = glm::normalize(glm::vec3(H(i - 1, j) - H(i + 1, j), 2.f * cs, H(i, j - 1) - H(i, j + 1)));
                        v.uv0 = {x / 4.f, z / 4.f};
                        float dt = dTrack[size_t(j) * N + i];
                        v.uv1 = {dt < 1e8f ? 1.f - sstep(3.5f, 5.f, dt) : 0.f, 0.f};  // zwir przy torze
                        v.color = lin(col[size_t(j) * N + i]);
                        verts.push_back(v);
                        grid[size_t(b) * (n + 1) + a] = uint32_t(verts.size() - 1);
                    }
                // trojkaty wg klas
                std::vector<std::vector<uint32_t>> byCls(kSurfCount);
                for (int b = 0; b < n; ++b)
                    for (int a = 0; a < n; ++a) {
                        uint32_t v00 = grid[size_t(b) * (n + 1) + a], v10 = grid[size_t(b) * (n + 1) + a + 1];
                        uint32_t v01 = grid[size_t(b + 1) * (n + 1) + a], v11 = grid[size_t(b + 1) * (n + 1) + a + 1];
                        auto dOf = [&](int aa, int bb) { return dTrack[size_t(j0 + bb * st) * N + (i0 + aa * st)]; };
                        float d00 = dOf(a, b), d10 = dOf(a + 1, b), d01 = dOf(a, b + 1), d11 = dOf(a + 1, b + 1);
                        const float cut = 27.f;
                        int ci = i0 + a * st + st / 2, cj = j0 + b * st + st / 2;
                        // dla st=1 kazdy trojkat ma klase swojej komorki (granice pol na krawedziach siatki)
                        std::vector<uint32_t>& ix = byCls[size_t(clsAt(ci, cj))];
                        bool alt = ((a + b) & 1) != 0;
                        if (!alt) {
                            if (L > 1 || !(d00 < cut && d01 < cut && d11 < cut)) ix.insert(ix.end(), {v00, v01, v11});
                            if (L > 1 || !(d00 < cut && d11 < cut && d10 < cut)) ix.insert(ix.end(), {v00, v11, v10});
                        } else {
                            if (L > 1 || !(d00 < cut && d01 < cut && d10 < cut)) ix.insert(ix.end(), {v00, v01, v10});
                            if (L > 1 || !(d10 < cut && d01 < cut && d11 < cut)) ix.insert(ix.end(), {v10, v01, v11});
                        }
                    }
                // spodnice (klasa komorki brzegowej)
                float depth = L == 0 ? 1.5f : 4.f;
                auto skirt = [&](int a0, int b0, int da, int db, int ca, int cb) {
                    for (int k = 0; k < n; ++k) {
                        int a = a0 + da * k, b = b0 + db * k;
                        uint32_t p = grid[size_t(b) * (n + 1) + a], q = grid[size_t(b + db) * (n + 1) + a + da];
                        gfx::Vertex vp = verts[p], vq = verts[q];
                        vp.pos.y -= depth;
                        vq.pos.y -= depth;
                        uint32_t pp = uint32_t(verts.size());
                        verts.push_back(vp);
                        verts.push_back(vq);
                        int c2 = clsAt(i0 + (a + da * ca) * st, j0 + (b + db * cb) * st);
                        auto& ix = byCls[size_t(c2)];
                        ix.insert(ix.end(), {p, q, pp + 1, p, pp + 1, pp, p, pp + 1, q, p, pp, pp + 1});
                    }
                };
                skirt(0, 0, 1, 0, 0, 0);
                skirt(0, n, 1, 0, 0, -1);
                skirt(0, 0, 0, 1, 0, 0);
                skirt(n, 0, 0, 1, -1, 0);
                for (int c = 0; c < kSurfCount; ++c) {
                    const auto& ix = byCls[size_t(c)];
                    if (ix.empty()) continue;
                    MeshBuilder mb;
                    std::vector<int32_t> remap(verts.size(), -1);
                    for (uint32_t id : ix) {
                        if (remap[id] < 0) {
                            remap[id] = int32_t(mb.v.size());
                            mb.v.push_back(verts[id]);
                        }
                        mb.idx.push_back(uint32_t(remap[id]));
                    }
                    Drawable d;
                    d.mesh = r.createMesh(mb.data("teren"));
                    d.mat = W.mat.surf[c];
                    for (const auto& v : mb.v) d.box.extend(v.pos);
                    d.minD = (L == 1 && !needL0) ? 0.f : ranges[L];
                    d.maxD = ranges[L + 1];
                    d.flags.castShadow = false;
                    d.tris = int(mb.tris());
                    W.drawables.push_back(d);
                    trisAll += d.tris;
                    ++made;
                }
            }
        }
    W.totalTris += trisAll;
    // ---- pierscien daleki (6..16 km) - horyzont
    {
        MeshBuilder mb;
        const float R0 = half, R1 = 16000.f;
        const int segs = 40;
        std::vector<float> rings = {R0, R0 + 400.f, R0 + 1200.f, R0 + 3000.f, R0 + 6000.f, R1};
        for (size_t rr = 0; rr + 1 < rings.size(); ++rr) {
            for (int side = 0; side < 4; ++side) {
                for (int k = 0; k < segs; ++k) {
                    auto P = [&](float rad, float t) {
                        glm::vec2 p;
                        float u = -1.f + 2.f * t;
                        if (side == 0) p = {u * rad, -rad};
                        else if (side == 1) p = {rad, u * rad};
                        else if (side == 2) p = {-u * rad, rad};
                        else p = {-rad, -u * rad};
                        return p;
                    };
                    float t0 = float(k) / segs, t1 = float(k + 1) / segs;
                    glm::vec2 q[4] = {P(rings[rr], t0), P(rings[rr], t1), P(rings[rr + 1], t1), P(rings[rr + 1], t0)};
                    uint32_t ids[4];
                    for (int c = 0; c < 4; ++c) {
                        float x = q[c].x, z = q[c].y;
                        float h = naturalHeight(x, z) - 0.5f;
                        if (rr == 0 && (c == 0 || c == 1)) h = groundHeightAt(W, std::clamp(x, -half, half), std::clamp(z, -half, half)) - 0.3f;
                        float fm = forestMask(W, x, z);
                        glm::vec3 cc = glm::mix(surfaceColor(fieldCrop(x, z)), glm::vec3(0.16f, 0.22f, 0.10f), fm);
                        float far = sat((std::max(std::abs(x), std::abs(z)) - half) / 6000.f);
                        cc = glm::mix(cc, glm::vec3(0.25f, 0.33f, 0.16f), far * 0.7f);
                        ids[c] = mb.vert({x, h + fm * 12.f * (rr > 0 ? 1.f : 0.f), z}, {0, 1, 0}, {x / 4.f, z / 4.f}, lin(cc));
                    }
                    // kolejnosc CCW z gory
                    glm::vec3 a = mb.v[ids[0]].pos, b = mb.v[ids[1]].pos, c = mb.v[ids[2]].pos;
                    if (glm::cross(b - a, c - a).y > 0.f) mb.quad(ids[0], ids[1], ids[2], ids[3]);
                    else mb.quad(ids[0], ids[3], ids[2], ids[1]);
                }
            }
        }
        addDrawable(W, r, mb, W.mat.terrainFar, kLodAll, "teren_horyzont", false);
    }
    // ---- woda (wstega wzdluz rzeki)
    {
        Buckets bk(400.f);
        const auto& R = W.river;
        float hw = W.riverHalfWidth + 1.2f;
        for (size_t i = 0; i + 1 < R.size(); ++i) {
            glm::vec2 t0 = glm::normalize(R[std::min(i + 1, R.size() - 1)] - R[i > 0 ? i - 1 : 0]);
            glm::vec2 t1 = glm::normalize(R[std::min(i + 2, R.size() - 1)] - R[i]);
            glm::vec2 n0(-t0.y, t0.x), n1(-t1.y, t1.x);
            float y0 = W.riverLevel[i], y1 = W.riverLevel[i + 1];
            glm::vec3 a(R[i].x - n0.x * hw, y0, R[i].y - n0.y * hw), b(R[i].x + n0.x * hw, y0, R[i].y + n0.y * hw);
            glm::vec3 c(R[i + 1].x + n1.x * hw, y1, R[i + 1].y + n1.y * hw), d(R[i + 1].x - n1.x * hw, y1, R[i + 1].y - n1.y * hw);
            MeshBuilder& mb = bk.get(W.mat.water, kLodFar, a);
            uint32_t ia = mb.vert(a, {0, 1, 0}, {0, float(i) * 0.25f}), ib = mb.vert(b, {0, 1, 0}, {1, float(i) * 0.25f});
            uint32_t ic = mb.vert(c, {0, 1, 0}, {1, float(i + 1) * 0.25f}), id = mb.vert(d, {0, 1, 0}, {0, float(i + 1) * 0.25f});
            if (glm::cross(b - a, c - a).y > 0.f) mb.quad(ia, ib, ic, id);
            else mb.quad(ia, id, ic, ib);
        }
        bk.flush(r, W, "woda", false);
    }
    LOGI("Teren: %d kafli/LOD, %d trojkatow (wszystkie LOD)", made, trisAll);
}

}  // namespace world::detail
