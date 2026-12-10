// ============================================================================
//  SWIAT - siec trakcyjna 3 kV DC: slupy z dwuteownika, wysiegniki rurowe z izolatorami, odciagi,
//  lina nosna (zwis), przewod jezdny 5.60 m nad glowka szyny z zygzakiem +/-0.25 m, wieszaki,
//  ciezary naprezajace, w hali zajezdni przewod podwieszony do konstrukcji dachu.
// ============================================================================
#include "world/world_internal.h"
#include "core/log.h"

#include <algorithm>

namespace world::detail {

namespace {

struct Sup {
    float s;
    int side;       // +1 slup po prawej, -1 po lewej
    float stagger;  // przesuniecie przewodu (w prawo +)
    bool hall;
    bool anchor;
};

const SampledPath& pathOf(const WorldData& W, int id) { return id < 0 ? W.track.path : W.extra[size_t(id)]; }

glm::vec3 contactPt(const SampledPath& P, float s, float stagger) {
    PathSample q = P.at(s);
    return q.pos + q.up * 5.6f + q.right * stagger;
}

void insulator(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, const glm::vec4& c) {
    // rdzen + 5 kloszy wzdluz odcinka a-b
    glm::vec3 d = b - a;
    float L = glm::length(d);
    if (L < 1e-4f) return;
    glm::vec3 y = d / L;
    glm::vec3 x = glm::normalize(glm::cross(std::abs(y.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), y));
    glm::vec3 z = glm::cross(x, y);
    glm::mat4 M = basis(x, y, z, a);
    mb.cylinder(M, 0.03f, 0.03f, L, 6, c, false);
    for (int i = 0; i < 5; ++i) {
        float t = (0.15f + 0.7f * float(i) / 4.f) * L;
        mb.cylinder(M * glm::translate(glm::mat4(1.f), {0.f, t, 0.f}), 0.075f, 0.04f, 0.03f, 8, c, true);
    }
}

}  // namespace

void buildCatenary(WorldData& W, gfx::Renderer& r) {
    const TestTrack& T = W.track;
    Buckets bk(250.f);
    const glm::vec4 white(1.f);
    int mastCount = 0;

    struct Zone { float a, b; };
    std::vector<Zone> forbidden = {{T.sBridge0 + 1.f, T.sBridge1 - 1.f}, {T.sBridgeB0 + 1.f, T.sBridgeB1 - 1.f},
                                   {T.sCrossing1 - 9.f, T.sCrossing1 + 9.f}, {T.sCrossing2 - 9.f, T.sCrossing2 + 9.f}};
    for (const auto& g : T.sig) forbidden.push_back({g.s - 5.f, g.s + 5.f});

    for (int pid = -1; pid < int(W.extra.size()); ++pid) {
        const SampledPath& P = pathOf(W, pid);
        // ---------------- punkty podparcia
        std::vector<std::vector<Sup>> runs;  // ciagle odcinki przewodu (glowny: odstawczy, petla)
        auto sideAt = [&](float s) {
            if (pid == 0) return -1;
            int side = 1;
            if (pid < 0) {
                for (const auto& st : T.st)
                    if (st.side > 0 && s > st.sStart - 25.f && s < st.sEnd + 25.f) side = -1;
                if (s > T.length() - 160.f || (s >= T.Ls && s < T.Ls + 12.f)) side = -1;  // rozjazd R1: odstawczy po prawej
            }
            return side;
        };
        auto spanAt = [&](float s) {
            float k = std::abs(P.at(s).k);
            return k > 1e-5f ? std::min(60.f, std::sqrt(3.2f / k)) : 60.f;
        };
        auto adjust = [&](float s0, float next) {
            for (int it = 0; it < 3; ++it)
                for (const auto& z : forbidden)
                    if (next > z.a && next < z.b) next = (z.a - 0.5f > s0 + 18.f) ? z.a - 0.5f : z.b + 0.5f;
            return next;
        };
        auto makeRun = [&](float s0, float s1, bool hallStart, bool closeLoop) {
            std::vector<Sup> run;
            float s = s0;
            int zig = 1;
            int idx = 0;
            while (s < s1 - 5.f) {
                bool hall = hallStart && s < T.sHallEnd - 2.f;
                float k = P.at(s).k;
                float st;
                if (hall) st = 0.f;
                else if (std::abs(k) > 1.f / 5000.f) st = k > 0.f ? 0.25f : -0.25f;
                else { st = 0.25f * zig; zig = -zig; }
                run.push_back({s, sideAt(s), st, hall, (!hall && idx % 24 == 12)});
                ++idx;
                float nx;
                if (hall) nx = std::min(s + 12.f, T.sHallEnd + 4.f);
                else nx = adjust(s, s + spanAt(s));
                s = nx;
            }
            if (!closeLoop) run.push_back({std::min(s, s1), sideAt(std::min(s, s1)), 0.f, false, true});
            runs.push_back(run);
        };
        if (pid < 0) {
            makeRun(4.f, T.Ls - 18.f, true, false);
            makeRun(T.Ls + 2.f, T.length() + 2.f, false, true);
        } else {
            makeRun(4.f, P.len - 14.f, true, false);
        }

        for (size_t ri = 0; ri < runs.size(); ++ri) {
            auto& run = runs[ri];
            bool closed = (pid < 0 && ri == 1);
            size_t n = run.size();
            for (size_t i = 0; i < n; ++i) {
                const Sup& sp = run[i];
                float s = T.wrapS(sp.s);
                if (pid >= 0) s = std::min(sp.s, P.len);
                PathSample q = P.at(s);
                glm::vec3 rh = P.rightH(s);
                glm::vec3 Pc = contactPt(P, s, sp.stagger);
                glm::vec3 Pm = Pc + glm::vec3(0, 1.4f, 0);
                // ---------------- konstrukcja wsporcza
                if (sp.hall) {
                    MeshBuilder& st = bk.get(W.mat.steelDark, kLodMid, Pc, uint32_t(pid + 5));
                    st.rod(Pc + glm::vec3(0, 0.05f, 0), glm::vec3(Pc.x, q.pos.y + 8.9f, Pc.z), 0.012f, 4, white);
                    st.box(glm::translate(glm::mat4(1.f), Pc), {-0.04f, 0.f, -0.04f}, {0.04f, 0.06f, 0.04f}, white);
                } else {
                    ++mastCount;
                    glm::vec3 base = glm::vec3(q.pos.x, q.pos.y - 0.71f, q.pos.z) + rh * (3.2f * float(sp.side));
                    if (pid < 0) base.y = std::min(base.y, groundHeightAt(W, base.x, base.z) + 0.05f);
                    glm::vec3 X = -rh * float(sp.side);  // od slupa ku torowi
                    glm::vec3 Y(0, 1, 0);
                    glm::vec3 Z = glm::cross(X, Y);
                    glm::mat4 M = basis(X, Y, Z, base);
                    float H = q.pos.y + 8.3f - base.y;
                    MeshBuilder& st = bk.get(W.mat.steel, kLodMid, base, uint32_t(pid + 5));
                    MeshBuilder& co = bk.get(W.mat.concrete, kLodNear, base, uint32_t(pid + 5));
                    MeshBuilder& ins = bk.get(W.mat.insulator, kLodNear, base, uint32_t(pid + 5));
                    // fundament + slup H
                    co.box(M, {-0.34f, -0.8f, -0.34f}, {0.34f, 0.22f, 0.34f}, white, 1.f, false);
                    st.box(M, {-0.2f, 0.22f, -0.2f}, {0.2f, 0.25f, 0.2f}, white, 0.f, false);
                    st.box(M, {-0.12f, 0.25f, -0.11f}, {-0.103f, H, 0.11f}, white, 0.f, false);
                    st.box(M, {0.103f, 0.25f, -0.11f}, {0.12f, H, 0.11f}, white, 0.f, false);
                    st.box(M, {-0.103f, 0.25f, -0.005f}, {0.103f, H, 0.005f}, white, 0.f, false);
                    st.box(M, {-0.13f, H, -0.12f}, {0.13f, H + 0.02f, 0.12f}, white, 0.f, false);
                    // lokalne wspolrzedne punktow przewodow
                    auto loc = [&](const glm::vec3& p) {
                        glm::vec3 d = p - base;
                        return glm::vec2(glm::dot(d, X), d.y);
                    };
                    auto wp = [&](float x, float y) { return base + X * x + Y * y; };
                    glm::vec2 c = loc(Pc), m = loc(Pm);
                    float ht = m.y + 0.12f;
                    // rura gorna (wysiegnik) z izolatorem przy slupie
                    insulator(ins, wp(0.12f, ht), wp(0.72f, ht), white);
                    st.rod(wp(0.72f, ht), wp(m.x + 0.3f, ht), 0.028f, 6, white, true);
                    // zastrzal z izolatorem
                    glm::vec3 sa = wp(0.12f, c.y - 0.1f), sb = wp(0.62f * m.x, ht);
                    glm::vec3 sd = glm::normalize(sb - sa);
                    insulator(ins, sa, sa + sd * 0.62f, white);
                    st.rod(sa + sd * 0.62f, sb, 0.025f, 6, white, false);
                    // uchwyt liny nosnej
                    st.rod(wp(m.x, ht), wp(m.x, m.y + 0.02f), 0.01f, 4, white);
                    st.box(basis(X, Y, Z, wp(m.x, m.y)), {-0.06f, -0.03f, -0.03f}, {0.06f, 0.03f, 0.03f}, white);
                    // rura odciagowa + ramie odciagowe (przewod jezdny)
                    float hr = c.y + 0.24f;
                    float tr = (hr - (c.y - 0.1f)) / std::max(0.1f, ht - (c.y - 0.1f));
                    glm::vec3 rs = glm::mix(sa, sb, tr);
                    glm::vec3 re = wp(c.x - 0.95f, hr);
                    st.rod(rs, re, 0.02f, 6, white, true);
                    st.rod(wp(c.x - 0.95f, ht), re, 0.012f, 4, white);  // podwieszenie
                    st.rod(re, wp(c.x, c.y + 0.015f), 0.011f, 4, white);
                    st.box(basis(X, Y, Z, wp(c.x, c.y + 0.02f)), {-0.05f, -0.02f, -0.025f}, {0.05f, 0.02f, 0.025f}, white);
                    // ciezary naprezajace na slupie kotwowym
                    if (sp.anchor) {
                        glm::vec3 wpnt = wp(-0.2f, 2.2f);
                        st.cylinder(basis(X, Y, Z, wpnt), 0.11f, 0.11f, 1.9f, 8, glm::vec4(0.55f, 0.55f, 0.55f, 1.f), true);
                        st.rod(wp(-0.2f, 4.1f), wp(-0.2f, H - 0.4f), 0.008f, 4, white);
                        st.cylinder(basis(Z, X, -Y, wp(-0.2f, H - 0.35f)), 0.22f, 0.22f, 0.04f, 10, white, true);
                        // odciag kotwowy do gruntu
                        st.rod(wp(0.f, H - 0.2f), wp(-5.5f, 0.1f), 0.012f, 4, white);
                        co.box(basis(X, Y, Z, wp(-5.5f, 0.f)), {-0.3f, -0.5f, -0.3f}, {0.3f, 0.12f, 0.3f}, white, 1.f, false);
                    }
                    // tabliczka z numerem slupa
                    if (W.font.ok) {
                        glm::vec3 face = wp(-0.125f, 2.6f);
                        MeshBuilder& pl = bk.get(W.mat.signFace, kLodClose, base, uint32_t(pid + 5));
                        glm::vec3 fx = Z, fy = Y;  // tabliczka zwrocona w strone nadjezdzajacych (os -t)
                        glm::vec3 tdir = q.t;
                        tdir.y = 0.f;
                        tdir = glm::normalize(tdir);
                        glm::vec3 fn = -tdir;  // normalna tabliczki
                        fx = glm::normalize(glm::cross(Y, fn));
                        glm::vec3 o = face + fn * 0.14f;
                        pl.quadP(o - fx * 0.07f - fy * 0.1f, o + fx * 0.07f - fy * 0.1f, o + fx * 0.07f + fy * 0.1f,
                                 o - fx * 0.07f + fy * 0.1f, white);
                        MeshBuilder& tx = bk.get(W.mat.text, kLodClose, base, uint32_t(pid + 5));
                        int num = (pid < 0 ? 0 : 900) + mastCount;
                        emitText(tx, W.font, std::to_string(num % 1000), o + fn * 0.004f - fy * 0.03f, fx, fy, 0.055f,
                                 glm::vec4(0.02f, 0.02f, 0.02f, 1.f), 1);
                    }
                }
                // ---------------- przeslo do nastepnego podparcia
                if (i + 1 >= n && !closed) continue;
                const Sup& nx = run[(i + 1) % n];
                float s2 = pid < 0 ? T.wrapS(nx.s) : std::min(nx.s, P.len);
                glm::vec3 Pc2 = contactPt(P, s2, nx.stagger);
                glm::vec3 Pm2 = Pc2 + glm::vec3(0, 1.4f, 0);
                float L = glm::length(Pc2 - Pc);
                MeshBuilder& cw = bk.get(W.mat.copper, kLodMid, 0.5f * (Pc + Pc2), uint32_t(pid + 5));
                cw.rod(Pc, Pc2, 0.0085f, 6, white);
                if (sp.hall || nx.hall) continue;  // w hali bez liny nosnej
                MeshBuilder& ms = bk.get(W.mat.bronze, kLodMid, 0.5f * (Pc + Pc2), uint32_t(pid + 5));
                float sag = std::min(1.05f, 1.05f * (L / 60.f) * (L / 60.f));
                std::vector<glm::vec3> mp;
                for (int k = 0; k <= 10; ++k) {
                    float t = float(k) / 10.f;
                    glm::vec3 p = glm::mix(Pm, Pm2, t);
                    p.y -= sag * 4.f * t * (1.f - t);
                    mp.push_back(p);
                }
                ms.tube(mp, 0.009f, 5, white);
                MeshBuilder& dr = bk.get(W.mat.bronze, kLodNear, 0.5f * (Pc + Pc2), uint32_t(pid + 5));
                int nd = std::max(2, int(L / 9.f));
                for (int k = 1; k < nd; ++k) {
                    float t = float(k) / float(nd);
                    glm::vec3 c = glm::mix(Pc, Pc2, t);
                    glm::vec3 m2 = glm::mix(Pm, Pm2, t);
                    m2.y -= sag * 4.f * t * (1.f - t);
                    dr.rod(c + glm::vec3(0, 0.005f, 0), m2, 0.003f, 4, white);
                }
            }
        }
    }
    bk.flush(r, W, "siec_trakcyjna", true);
    LOGI("Siec trakcyjna: %d slupow", mastCount);
}

}  // namespace world::detail
