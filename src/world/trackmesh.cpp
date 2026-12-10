// ============================================================================
//  SWIAT - nawierzchnia: szyny 60E1 (profil wyciagniety wzdluz osi, pochylenie 1:40), podklady PS-94
//  (instancje) z przytwierdzeniem, podrozjazdnice, pryzma tluczniowa, torowisko z rowami, posadzka hali.
// ============================================================================
#include "world/world_internal.h"
#include "core/log.h"

#include <algorithm>

namespace world::detail {

namespace {

constexpr float kRailAxis = 0.7575f;  // os szyny od osi toru (rozstaw 1435 mm 14 mm pod glowka, pochylenie 1:40)
constexpr float kRailH = 0.172f;
constexpr float kSleeperTop = 0.182f;  // glebokosc wierzchu podkladu pod glowka

// Profil 60E1 (mm), przeciwnie do ruchu wskazowek zegara, bez stopki od spodu.
const float kProf[][2] = {{75, 0},     {75, 11.5f},  {40, 23},     {14, 33},    {9, 42},     {8.25f, 50},
                          {8.25f, 112}, {11, 119},   {22, 125},    {34, 131},   {36, 136},   {36, 158},
                          {34.5f, 165.5f}, {30, 169.8f}, {20, 171.4f}, {0, 172},  {-20, 171.4f}, {-30, 169.8f},
                          {-34.5f, 165.5f}, {-36, 158}, {-36, 136},   {-34, 131},  {-22, 125},  {-11, 119},
                          {-8.25f, 112}, {-8.25f, 50}, {-9, 42},     {-14, 33},   {-40, 23},   {-75, 11.5f},
                          {-75, 0}};
constexpr int kProfN = int(sizeof(kProf) / sizeof(kProf[0]));
constexpr int kHeadFirst = 12, kHeadLast = 18;  // krawedzie glowki (polysk)

struct TurnoutPair {
    int a;  // sciezka dominujaca (-1 = glowna)
    float a0, a1;
    int b;
    float b0, b1;
};

const SampledPath& pathOf(const WorldData& W, int id) { return id < 0 ? W.track.path : W.extra[size_t(id)]; }

// Przesuniecie boczne sciezki "other" (najblizszy punkt w zakresie) wzgledem punktu sciezki "self".
bool lateralOffset(const SampledPath& self, float s, const SampledPath& other, float o0, float o1, float& off) {
    PathSample p = self.at(s);
    glm::vec3 rh = self.rightH(s);
    float best = 1e9f, bs = o0;
    for (float q = o0; q <= o1; q += 1.f) {
        glm::vec3 d = other.at(q).pos - p.pos;
        float l = d.x * d.x + d.z * d.z;
        if (l < best) { best = l; bs = q; }
    }
    for (float q = std::max(o0, bs - 1.f); q <= std::min(o1, bs + 1.f); q += 0.1f) {
        glm::vec3 d = other.at(q).pos - p.pos;
        float l = d.x * d.x + d.z * d.z;
        if (l < best) { best = l; bs = q; }
    }
    glm::vec3 d = other.at(bs).pos - p.pos;
    off = glm::dot(d, rh);
    return std::sqrt(best) < 15.f;
}

void computeSmoothNormals(MeshBuilder& mb, size_t v0) {
    for (size_t i = v0; i < mb.v.size(); ++i) mb.v[i].normal = glm::vec3(0.f);
    for (size_t i = 0; i + 2 < mb.idx.size(); i += 3) {
        uint32_t a = mb.idx[i], b = mb.idx[i + 1], c = mb.idx[i + 2];
        if (a < v0 || b < v0 || c < v0) continue;
        glm::vec3 n = glm::cross(mb.v[b].pos - mb.v[a].pos, mb.v[c].pos - mb.v[a].pos);
        mb.v[a].normal += n;
        mb.v[b].normal += n;
        mb.v[c].normal += n;
    }
    for (size_t i = v0; i < mb.v.size(); ++i) {
        float l = glm::length(mb.v[i].normal);
        mb.v[i].normal = l > 1e-9f ? mb.v[i].normal / l : glm::vec3(0, 1, 0);
    }
}

MeshBuilder sleeperMesh(bool turnout, float len) {
    // PS-94: 2.6 m, trapez 0.30 (dol) / 0.20 (gora), wys. 0.21 pod szyna, 0.18 w srodku
    MeshBuilder mb;
    glm::vec4 c(1.f);
    float hl = len * 0.5f;
    std::vector<float> xs = turnout ? std::vector<float>{-hl, hl} : std::vector<float>{-hl, -0.45f, 0.45f, hl};
    auto H = [&](float x) { return turnout ? 0.2f : (std::abs(x) < 0.5f ? 0.18f : 0.21f); };
    float bw = turnout ? 0.15f : 0.15f, tw = turnout ? 0.13f : 0.10f;
    for (size_t i = 0; i + 1 < xs.size(); ++i) {
        float x0 = xs[i], x1 = xs[i + 1];
        float h0 = H(x0 + 0.01f), h1 = H(x1 - 0.01f);
        // gora
        mb.quadP({x0, 0, tw}, {x1, 0, tw}, {x1, 0, -tw}, {x0, 0, -tw}, c, {x0, 0}, {x1, 0.3f});
        // boki (pochylone)
        mb.quadP({x0, -h0, bw}, {x1, -h1, bw}, {x1, 0, tw}, {x0, 0, tw}, c, {x0, 0}, {x1, 0.2f});
        mb.quadP({x1, -h1, -bw}, {x0, -h0, -bw}, {x0, 0, -tw}, {x1, 0, -tw}, c, {x0, 0}, {x1, 0.2f});
    }
    // czola
    float h = H(-hl + 0.01f);
    mb.quadP({-hl, -h, -bw}, {-hl, -h, bw}, {-hl, 0, tw}, {-hl, 0, -tw}, c);
    mb.quadP({hl, -h, bw}, {hl, -h, -bw}, {hl, 0, -tw}, {hl, 0, tw}, c);
    // obnizenie srodka (gora w srodku nizej o 3 cm) pomijamy - widoczne tylko z bliska
    return mb;
}

MeshBuilder fasteningMesh() {
    // przekladki pod stopka + lapki sprezyste typu Skl + sruby + wkladki
    MeshBuilder mb;
    glm::vec4 c(1.f);
    for (int side = -1; side <= 1; side += 2) {
        float ax = side * kRailAxis;
        for (int io = -1; io <= 1; io += 2) {  // strona zewn./wewn. stopki
            float cx = ax + io * 0.105f;
            // wkladka kierujaca
            mb.box(glm::translate(glm::mat4(1.f), {cx + io * 0.015f, 0.f, 0.f}), {-0.035f, 0.f, -0.075f},
                   {0.035f, 0.022f, 0.075f}, c, 0.f, false);
            // lapka (luk "omega")
            std::vector<glm::vec3> pts = {{cx - io * 0.03f, 0.016f, -0.055f}, {cx + io * 0.01f, 0.05f, -0.035f},
                                          {cx + io * 0.01f, 0.05f, 0.035f}, {cx - io * 0.03f, 0.016f, 0.055f}};
            mb.tube(pts, 0.007f, 4, c, false);
            // sruba
            mb.cylinder(glm::translate(glm::mat4(1.f), {cx + io * 0.02f, 0.02f, 0.f}), 0.014f, 0.014f, 0.04f, 6, c, true);
        }
    }
    return mb;
}

MeshBuilder padMesh() {
    MeshBuilder mb;
    for (int side = -1; side <= 1; side += 2)
        mb.box(glm::translate(glm::mat4(1.f), {side * kRailAxis, 0.f, 0.f}), {-0.085f, 0.f, -0.09f},
               {0.085f, 0.010f, 0.09f}, glm::vec4(1.f), 0.f, false);
    return mb;
}

}  // namespace

void buildTrackMeshes(WorldData& W, gfx::Renderer& r) {
    const TestTrack& T = W.track;
    Buckets bk(250.f);
    Buckets ib(50.f);
    MeshBuilder slMb = sleeperMesh(false, 2.6f);
    MeshBuilder fMb = fasteningMesh();
    MeshBuilder pMb = padMesh();
    gfx::MeshId slMesh = W.makeShared(r, slMb, "podklad_PS94");
    gfx::MeshId fMesh = W.makeShared(r, fMb, "przytwierdzenie");
    gfx::MeshId pMesh = W.makeShared(r, pMb, "przekladki");
    gfx::AABB slBox = r.meshBounds(slMesh), fBox = r.meshBounds(fMesh), pBox = r.meshBounds(pMesh);

    // strefy rozjazdow: (dominujaca, zakres) <-> (galaz, zakres)
    std::vector<TurnoutPair> pairs;
    pairs.push_back({-1, T.length() - 90.f, T.length(), -1, T.Ls - 90.f, T.Ls});
    if (!W.extra.empty()) {
        const SampledPath& e = W.extra[0];
        pairs.push_back({-1, 170.f, 320.f, 0, e.len - 110.f, e.len});
    }
    auto partner = [&](int pid, float s, float& off) -> bool {
        for (const auto& p : pairs) {
            if (p.a == pid && s >= p.a0 && s <= p.a1 && !(pid == -1 && p.b == -1 && s < T.Ls)) {
                if (lateralOffset(pathOf(W, pid), s, pathOf(W, p.b), p.b0, p.b1, off)) return true;
            }
            if (p.b == pid && s >= p.b0 && s <= p.b1) {
                if (lateralOffset(pathOf(W, pid), s, pathOf(W, p.a), p.a0, p.a1, off)) return true;
            }
        }
        return false;
    };
    auto isBranch = [&](int pid, float s) {
        for (const auto& p : pairs)
            if (p.b == pid && s >= p.b0 && s <= p.b1 && !(pid == -1 && s > T.Ls)) return true;
        return false;
    };

    int npaths = 1 + int(W.extra.size());
    for (int pid = -1; pid < npaths - 1; ++pid) {
        const SampledPath& P = pathOf(W, pid);
        const float hallEnd = T.sHallEnd;
        // ---------------- szyny (pierscienie co ds zaleznie od krzywizny)
        const float chunk = 250.f;
        for (float c0 = 0.f; c0 < P.len - 0.01f; c0 += chunk) {
            float c1 = std::min(P.len, c0 + chunk);
            std::vector<float> ss;
            for (float s = c0; s < c1;) {
                ss.push_back(s);
                float k = std::abs(P.at(s).k);
                float st = k > 1e-5f ? std::clamp(std::sqrt(0.016f / k), 1.5f, 6.f) : 6.f;
                s += st;
            }
            ss.push_back(c1);
            glm::vec3 ref = P.at(0.5f * (c0 + c1)).pos;
            MeshBuilder& head = bk.get(W.mat.railHead, kLodNear, ref, uint32_t(pid + 10));
            MeshBuilder& body = bk.get(W.mat.railBody, kLodNear, ref, uint32_t(pid + 10));
            MeshBuilder& far = bk.get(W.mat.railHead, kLodRailFar, ref, uint32_t(pid + 10));
            for (int side = -1; side <= 1; side += 2) {
                float ax = side * kRailAxis;
                const float tilt = 1.f / 40.f;
                // profil 2D w ukladzie toru (x w prawo, y w gore od glowki)
                std::vector<glm::vec2> pr(kProfN);
                for (int k = 0; k < kProfN; ++k) {
                    float x = kProf[k][0] * 0.001f, y = kProf[k][1] * 0.001f;
                    float xr = x - y * tilt * float(side), yr = y + x * tilt * float(side);
                    pr[size_t(k)] = {ax + xr, yr - kRailH};
                }
                std::vector<glm::vec2> en(kProfN - 1);
                for (int k = 0; k + 1 < kProfN; ++k) {
                    glm::vec2 d = pr[size_t(k + 1)] - pr[size_t(k)];
                    en[size_t(k)] = glm::normalize(glm::vec2(d.y, -d.x));
                }
                for (int e = 0; e + 1 < kProfN; ++e) {
                    bool isHead = e >= kHeadFirst && e < kHeadLast;
                    MeshBuilder& mb = isHead ? head : body;
                    glm::vec2 na = en[size_t(e)], nb = en[size_t(e)];
                    if (e > 0 && glm::dot(en[size_t(e - 1)], en[size_t(e)]) > 0.8f) na = glm::normalize(en[size_t(e - 1)] + en[size_t(e)]);
                    if (e + 2 < kProfN && glm::dot(en[size_t(e + 1)], en[size_t(e)]) > 0.8f) nb = glm::normalize(en[size_t(e + 1)] + en[size_t(e)]);
                    uint32_t base = uint32_t(mb.v.size());
                    for (size_t j = 0; j < ss.size(); ++j) {
                        PathSample q = P.at(ss[j]);
                        auto W3 = [&](glm::vec2 p) { return q.pos + q.right * p.x + q.up * p.y; };
                        auto N3 = [&](glm::vec2 n) { return glm::normalize(q.right * n.x + q.up * n.y); };
                        mb.vert(W3(pr[size_t(e)]), N3(na), {float(e) * 0.02f, ss[j]});
                        mb.vert(W3(pr[size_t(e + 1)]), N3(nb), {float(e + 1) * 0.02f, ss[j]});
                    }
                    for (size_t j = 0; j + 1 < ss.size(); ++j) {
                        uint32_t a = base + uint32_t(2 * j);
                        // kierunek +s = -Z lokalnie; profil CCW w (right, up) -> zewnetrzna normalna przy (a, a+2, a+3, a+1)
                        mb.quad(a, a + 2, a + 3, a + 1);
                    }
                }
                // daleki LOD: odwrocone U
                glm::vec2 fp[4] = {{ax + 0.036f, -kRailH + 0.03f}, {ax + 0.036f, 0.f}, {ax - 0.036f, 0.f}, {ax - 0.036f, -kRailH + 0.03f}};
                for (int e = 0; e < 3; ++e) {
                    glm::vec2 d = fp[e + 1] - fp[e];
                    glm::vec2 n = glm::normalize(glm::vec2(d.y, -d.x));
                    uint32_t base = uint32_t(far.v.size());
                    for (size_t j = 0; j < ss.size(); j += 2) {
                        PathSample q = P.at(ss[j]);
                        far.vert(q.pos + q.right * fp[e].x + q.up * fp[e].y, glm::normalize(q.right * n.x + q.up * n.y), {0, ss[j]});
                        far.vert(q.pos + q.right * fp[e + 1].x + q.up * fp[e + 1].y, glm::normalize(q.right * n.x + q.up * n.y), {1, ss[j]});
                    }
                    size_t cnt = (ss.size() + 1) / 2;
                    for (size_t j = 0; j + 1 < cnt; ++j) {
                        uint32_t a = base + uint32_t(2 * j);
                        far.quad(a, a + 2, a + 3, a + 1);
                    }
                }
            }
        }

        // ---------------- podklady + przytwierdzenia (instancje co 0.6 m)
        bool hallPath = pid < 0 || pid == 0;
        for (float s = 0.35f; s < P.len - 0.2f; s += 0.6f) {
            PathSample q = P.at(s);
            bool inHall = hallPath && s < hallEnd;
            float off;
            bool hasPartner = partner(pid, s, off);
            if (hasPartner && std::abs(off) < 3.7f && isBranch(pid, s)) continue;  // galaz bez wlasnych podkladow
            glm::mat4 M = basis(q.right, q.up, -q.t, q.pos - q.up * kSleeperTop);
            if (!inHall) {
                if (hasPartner && std::abs(off) < 3.7f && std::abs(off) > 0.05f) {
                    // podrozjazdnica: wydluzony podklad obejmujacy oba tory
                    float a = off > 0.f ? -1.3f : off - 1.3f, b = off > 0.f ? off + 1.3f : 1.3f;
                    MeshBuilder& mb = bk.get(W.mat.sleeper, kLodNear, q.pos, 2);
                    mb.box(M, {a, -0.2f, -0.13f}, {b, 0.f, 0.13f}, glm::vec4(0.92f, 0.92f, 0.9f, 1.f), 1.f, false);
                } else {
                    ib.inst(slMesh, W.mat.sleeper, kLodNear, M, slBox);
                }
            }
            ib.inst(fMesh, W.mat.fastening, kLodVeryClose, M, fBox, 25.f);
            ib.inst(pMesh, W.mat.pad, kLodClose, M, pBox, 50.f);
        }

        // ---------------- tluczen + torowisko (przekroje)
        for (float c0 = 0.f; c0 < P.len - 0.01f; c0 += 250.f) {
            float c1 = std::min(P.len, c0 + 250.f);
            std::vector<float> ss;
            for (float s = c0; s < c1;) {
                ss.push_back(s);
                float k = std::abs(P.at(s).k);
                s += k > 1.f / 2000.f ? 4.f : 8.f;
            }
            ss.push_back(c1);
            glm::vec3 ref = P.at(0.5f * (c0 + c1)).pos;
            MeshBuilder& bal = bk.get(W.mat.ballast, kLodFar, ref, uint32_t(pid + 20));
            // tluczen: przekroj (x, y, czy w ukladzie przechylonym)
            struct BP { float x, y; bool canted; };
            const BP bp[] = {{-2.5f, -0.78f, false}, {-1.75f, -0.24f, true}, {-0.95f, -0.225f, true},
                             {0.95f, -0.225f, true}, {1.75f, -0.24f, true},  {2.5f, -0.78f, false}};
            const int nb = 6;
            int prevOk = 0;
            uint32_t prevBase = 0;
            // torowisko: offsety; do 14 m pas kolejowy (pobocze), dalej klasa terenu (pola) - wspolne granice z terenem
            std::vector<float> offs;
            for (float o : {-30.f, -26.f, -22.f, -18.f, -14.f, -11.f, -8.f}) offs.push_back(o);
            for (float o = -7.5f; o <= -3.55f; o += 0.5f) offs.push_back(o);
            offs.push_back(-3.0f);
            offs.push_back(3.0f);
            for (float o = 3.6f; o <= 7.55f; o += 0.5f) offs.push_back(o);
            for (float o : {8.f, 11.f, 14.f, 18.f, 22.f, 26.f, 30.f}) offs.push_back(o);
            const int nc = int(offs.size());
            struct CV { glm::vec3 p; glm::vec4 col; glm::vec2 uv1; };
            std::vector<std::vector<CV>> secs;
            std::vector<int> run;
            int runId = 0;
            bool lastOk = false;
            size_t balV0 = bal.v.size();
            for (size_t j = 0; j < ss.size(); ++j) {
                float s = ss[j];
                bool skip = (hallPath && s < hallEnd - 1.f);
                bool noCorridor = inBridge(W, s) && pid < 0;
                PathSample q = P.at(s);
                glm::vec3 rh = P.rightH(s);
                if (skip) { prevOk = 0; lastOk = false; continue; }
                // --- tluczen
                uint32_t base = uint32_t(bal.v.size());
                float acc = 0.f;
                for (int k = 0; k < nb; ++k) {
                    glm::vec3 p = bp[k].canted ? q.pos + q.right * bp[k].x + q.up * bp[k].y
                                               : glm::vec3(q.pos.x, q.pos.y + bp[k].y, q.pos.z) + rh * bp[k].x;
                    if (k > 0) acc += std::abs(bp[k].x - bp[k - 1].x) + std::abs(bp[k].y - bp[k - 1].y);
                    bal.vert(p, q.up, {acc, s});
                }
                if (prevOk)
                    for (int k = 0; k + 1 < nb; ++k) bal.quad(prevBase + k, prevBase + k + 1, base + k + 1, base + k);
                prevBase = base;
                prevOk = 1;
                // --- torowisko
                float off = 0.f;
                if (noCorridor) { lastOk = false; continue; }
                bool hp = partner(pid, s, off) && std::abs(off) < 14.f;
                if (hp && isBranch(pid, s) && std::abs(off) < 6.f) { lastOk = false; continue; }
                if (!lastOk) ++runId;
                lastOk = true;
                float yf = q.pos.y - 0.71f;
                std::vector<CV> sec(static_cast<size_t>(nc), CV{});
                for (int k = 0; k < nc; ++k) {
                    float o = offs[size_t(k)];
                    glm::vec3 p = glm::vec3(q.pos.x, 0.f, q.pos.z) + rh * o;
                    float ao = std::abs(o);
                    float wide = (hp && ((o > 0.f) == (off > 0.f))) ? std::abs(off) : 0.f;  // poszerzenie przy rozjezdzie
                    float ae = std::max(0.f, ao - wide);
                    NearTrack nt{ao, q.pos.y, s, pid, {0, 0}};
                    float y;
                    float G = 0.f;
                    if (ae <= 3.6f) y = yf;
                    else if (ae <= 7.6f) {
                        G = flattenedGround(W, p.x, p.z, nt);
                        y = std::clamp(G, yf - (ae - 3.6f) / 1.5f, yf + (ae - 4.6f) / 1.5f);
                        float toe = 3.6f + 1.5f * std::max(0.f, yf - G);
                        float dc = toe + 1.1f;
                        if (dc < 6.6f && std::abs(y - G) < 0.05f) {
                            float dd = std::abs(ae - dc);
                            if (dd < 0.9f) y = std::min(y, G - 0.42f * (1.f - dd / 0.9f));
                        }
                    } else {
                        y = groundHeightAt(W, p.x, p.z) - (ao > 24.f ? 0.03f : 0.f);
                    }
                    p.y = y;
                    glm::vec3 col = groundColor(W, p.x, p.z, y, nt);
                    if (ae <= 3.7f) col = glm::vec3(0.52f, 0.49f, 0.44f);
                    // G1 Terrain: uv1.x = zwir (laweczka torowiska), uv1.y = ziemia (dno rowu)
                    float grav = 1.f - sstep(3.4f, 4.4f, ae);
                    float mud = (ae > 4.6f && ae < 7.6f && y < G - 0.2f) ? 0.6f : 0.f;
                    sec[size_t(k)] = {p, lin(col), {grav, mud}};
                }
                secs.push_back(std::move(sec));
                run.push_back(runId);
            }
            // emisja: trojkaty wg klasy powierzchni, normalne z sasiadow
            auto Pp = [&](long j, long k) {
                j = std::clamp(j, 0L, long(secs.size()) - 1);
                k = std::clamp(k, 0L, long(nc) - 1);
                return secs[size_t(j)][size_t(k)].p;
            };
            auto nrm = [&](size_t j, int k) {
                long ja = long(j) - 1, jb = long(j) + 1;
                if (ja < 0 || run[size_t(ja)] != run[j]) ja = long(j);
                if (jb >= long(secs.size()) || run[size_t(jb)] != run[j]) jb = long(j);
                glm::vec3 a = Pp(long(j), k + 1) - Pp(long(j), k - 1), b = Pp(jb, k) - Pp(ja, k);
                glm::vec3 n = glm::cross(a, b);
                float l = glm::length(n);
                return l > 1e-8f ? n / l : glm::vec3(0, 1, 0);
            };
            for (size_t j = 1; j < secs.size(); ++j) {
                if (run[j] != run[j - 1]) continue;
                for (int k = 0; k + 1 < nc; ++k) {
                    bool rail = std::abs(offs[size_t(k)]) <= 14.01f && std::abs(offs[size_t(k + 1)]) <= 14.01f;
                    int cl = kSurfVerge;
                    if (!rail) {
                        glm::vec3 c = 0.25f * (secs[j][size_t(k)].p + secs[j][size_t(k + 1)].p + secs[j - 1][size_t(k)].p + secs[j - 1][size_t(k + 1)].p);
                        NearTrack nt = nearestTrack(W, c.x, c.z, 60.f);
                        nt.d = std::max(nt.d, 14.5f);
                        cl = surfaceClass(W, c.x, c.z, nt);
                    }
                    MeshBuilder& mb = bk.get(W.mat.surf[cl], kLodFar, ref, uint32_t(pid + 20));
                    uint32_t b0 = uint32_t(mb.v.size());
                    const size_t jj[4] = {j - 1, j - 1, j, j};
                    const int kk[4] = {k, k + 1, k + 1, k};
                    for (int c = 0; c < 4; ++c) {
                        const CV& cv = secs[jj[c]][size_t(kk[c])];
                        uint32_t vi = mb.vert(cv.p, nrm(jj[c], kk[c]), {cv.p.x / 4.f, cv.p.z / 4.f}, cv.col);
                        mb.v[vi].uv1 = cv.uv1;
                    }
                    mb.quad(b0, b0 + 1, b0 + 2, b0 + 3);
                }
            }
            computeSmoothNormals(bal, balV0);
            // normalne tluczniu - prosto: z sasiednich trojkatow
        }
    }
    // normalne tluczniu (cale kubelki) - wykonywane przed flush przez przejscie po kubelkach nie jest dostepne,
    // dlatego tluczen ma normalna "up" toru; skosy dostaja lagodna normalna w shaderze z mapy normalnych.

    // ---------------- posadzka hali z kanalem rewizyjnym (tor 1) i torem 2
    {
        const SampledPath& P = T.path;
        MeshBuilder& fl = bk.get(W.mat.concrete, kLodMid, P.at(60.f).pos, 3);
        float y0 = P.at(0.f).pos.y - kRailH;
        for (float s = -8.f; s < T.sHallEnd; s += 4.f) {
            float s1 = std::min(T.sHallEnd, s + 4.f);
            PathSample q = P.at(std::max(0.f, s));
            glm::vec3 d = P.dirH(0.f), rt = P.rightH(0.f);
            glm::vec3 c = P.at(0.f).pos + d * s;
            glm::mat4 M = basis(rt, glm::vec3(0, 1, 0), -d, glm::vec3(c.x, y0, c.z));
            float ln = s1 - s;
            glm::vec4 col(0.85f, 0.85f, 0.83f, 1.f);
            // pasy posadzki: od lewej sciany (-12.25) do prawej (+5.75); kanal pod torem 1: -0.6..0.6
            fl.box(M, {-12.25f, -0.4f, -ln}, {-0.6f, 0.f, 0.f}, col, 2.f, false);
            fl.box(M, {0.6f, -0.4f, -ln}, {5.75f, 0.f, 0.f}, col, 2.f, false);
            if (s >= 0.f) fl.box(M, {-0.6f, -1.45f, -ln}, {0.6f, -1.4f, 0.f}, glm::vec4(0.5f, 0.5f, 0.5f, 1.f), 1.f, false);
            else fl.box(M, {-0.6f, -0.4f, -ln}, {0.6f, 0.f, 0.f}, col, 2.f, false);
            (void)q;
        }
        // sciany kanalu
        glm::vec3 d = P.dirH(0.f), rt = P.rightH(0.f);
        glm::vec3 c0 = P.at(0.f).pos;
        glm::mat4 M = basis(rt, glm::vec3(0, 1, 0), -d, glm::vec3(c0.x, y0, c0.z));
        fl.box(M, {-0.62f, -1.45f, -T.sHallEnd}, {-0.6f, 0.f, 0.f}, glm::vec4(0.7f, 0.7f, 0.68f, 1.f), 1.f, false);
        fl.box(M, {0.6f, -1.45f, -T.sHallEnd}, {0.62f, 0.f, 0.f}, glm::vec4(0.7f, 0.7f, 0.68f, 1.f), 1.f, false);
    }
    bk.flush(r, W, "nawierzchnia", true);
    ib.flushInst(r, W, true);
    LOGI("Nawierzchnia: zbudowano (drawables=%zu)", W.drawables.size());
}

}  // namespace world::detail
