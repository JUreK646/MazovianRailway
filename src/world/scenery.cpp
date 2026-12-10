// ============================================================================
//  SWIAT - scenografia: hala postojowa (start pociagu), hale zakladu Stadler Polska, ogrodzenie, drogi,
//  przejazdy kolejowo-drogowe (rogatki, sygnalizatory, krzyze sw. Andrzeja), mosty blachownicowe,
//  wies mazowiecka (domy "kostki", domy z dwuspadowym dachem, stodoly), baloty slomy.
// ============================================================================
#include "world/world_internal.h"
#include "core/log.h"

#include <algorithm>

namespace world::detail {

namespace {
const glm::vec4 kW(1.f);

struct Ctx {
    WorldData& W;
    Buckets& bk;
};

// Budynek prostopadloscienny z dachem. M: lokalne x = dlugosc (0..L), y = gora (0 = parter), z = glebokosc (0..D).
struct House {
    float L, D, H;
    float roofH;
    int roof;  // 0 plaski, 1 dwuspadowy (kalenica wzdluz x), 2 czterospadowy
    gfx::MaterialId wallMat, roofMat;
    glm::vec4 wallCol, roofCol;
    float winW = 1.2f, winH = 1.4f, winSpacing = 3.2f, sill = 0.9f;
    int floors = 1;
    float floorH = 2.9f;
    float litFrac = 0.4f;
    bool door = true;
    bool chimney = true;
    bool windowBand = false;  // hala: ciagle pasy okien
};

void buildHouse(Ctx& c, const glm::mat4& M, const House& h, uint32_t seed, int lod = kLodMid) {
    WorldData& W = c.W;
    glm::vec3 ref(M[3]);
    MeshBuilder& wall = c.bk.get(h.wallMat, lod, ref, 11);
    MeshBuilder& roof = c.bk.get(h.roofMat, lod, ref, 11);
    wall.box(M, {0.f, -2.5f, 0.f}, {h.L, h.H, h.D}, h.wallCol, h.wallMat == W.mat.cladding ? 1.f : 2.f, false);
    // cokol
    MeshBuilder& base = c.bk.get(W.mat.concreteDark, lod, ref, 11);
    base.box(M, {-0.05f, -2.5f, -0.05f}, {h.L + 0.05f, 0.45f, h.D + 0.05f}, kW, 1.f, false);
    auto P = [&](float x, float y, float z) { return glm::vec3(M * glm::vec4(x, y, z, 1.f)); };
    const float ov = 0.45f;
    if (h.roof == 1) {
        float rH = h.H + h.roofH;
        // szczyty
        for (int e = 0; e < 2; ++e) {
            float x = e ? h.L : 0.f;
            glm::vec3 a = P(x, h.H, 0.f), b = P(x, h.H, h.D), t = P(x, rH, h.D * 0.5f);
            glm::vec3 n = glm::normalize(glm::vec3(M * glm::vec4(e ? 1.f : -1.f, 0, 0, 0)));
            uint32_t i0 = wall.vert(a, n, {0, 0}, h.wallCol), i1 = wall.vert(b, n, {h.D / 2.f, 0}, h.wallCol), i2 = wall.vert(t, n, {h.D / 4.f, h.roofH / 2.f}, h.wallCol);
            if (e) wall.tri(i0, i2, i1);
            else wall.tri(i0, i1, i2);
        }
        // polacie
        glm::vec3 e0 = P(-ov, h.H - ov * h.roofH / (h.D * 0.5f), -ov), e1 = P(h.L + ov, h.H - ov * h.roofH / (h.D * 0.5f), -ov);
        glm::vec3 r0 = P(-ov, rH, h.D * 0.5f), r1 = P(h.L + ov, rH, h.D * 0.5f);
        glm::vec3 f0 = P(-ov, h.H - ov * h.roofH / (h.D * 0.5f), h.D + ov), f1 = P(h.L + ov, h.H - ov * h.roofH / (h.D * 0.5f), h.D + ov);
        float sl = glm::length(r0 - e0);
        roof.quadP(e0, r0, r1, e1, h.roofCol, {0, 0}, {sl, h.L + 2 * ov});
        roof.quadP(f1, r1, r0, f0, h.roofCol, {0, 0}, {sl, h.L + 2 * ov});
        roof.quadP(e0, e1, r1, r0, h.roofCol * 0.6f, {0, 0}, {1, 1});
        roof.quadP(f0, r0, r1, f1, h.roofCol * 0.6f, {0, 0}, {1, 1});
    } else if (h.roof == 2) {
        float rH = h.H + h.roofH;
        float in = std::min(h.L, h.D) * 0.5f;
        glm::vec3 c00 = P(-ov, h.H - 0.25f, -ov), c10 = P(h.L + ov, h.H - 0.25f, -ov), c11 = P(h.L + ov, h.H - 0.25f, h.D + ov),
                  c01 = P(-ov, h.H - 0.25f, h.D + ov);
        glm::vec3 ra = P(in, rH, h.D * 0.5f), rb = P(h.L - in, rH, h.D * 0.5f);
        roof.quadP(c00, ra, rb, c10, h.roofCol, {0, 0}, {4, h.L});
        roof.quadP(c11, rb, ra, c01, h.roofCol, {0, 0}, {4, h.L});
        uint32_t a = roof.vert(c01, {0, 1, 0}, {0, 0}, h.roofCol), b = roof.vert(ra, {0, 1, 0}, {2, 4}, h.roofCol), cc = roof.vert(c00, {0, 1, 0}, {4, 0}, h.roofCol);
        glm::vec3 n1 = glm::normalize(glm::cross(roof.v[b].pos - roof.v[a].pos, roof.v[cc].pos - roof.v[a].pos));
        roof.v[a].normal = roof.v[b].normal = roof.v[cc].normal = n1;
        roof.tri(a, b, cc);
        a = roof.vert(c10, {0, 1, 0}, {0, 0}, h.roofCol);
        b = roof.vert(rb, {0, 1, 0}, {2, 4}, h.roofCol);
        cc = roof.vert(c11, {0, 1, 0}, {4, 0}, h.roofCol);
        glm::vec3 n2 = glm::normalize(glm::cross(roof.v[b].pos - roof.v[a].pos, roof.v[cc].pos - roof.v[a].pos));
        roof.v[a].normal = roof.v[b].normal = roof.v[cc].normal = n2;
        roof.tri(a, b, cc);
    } else {
        // attyka
        wall.box(M, {-0.1f, h.H, -0.1f}, {h.L + 0.1f, h.H + 0.5f, 0.15f}, h.wallCol, 2.f, false);
        wall.box(M, {-0.1f, h.H, h.D - 0.15f}, {h.L + 0.1f, h.H + 0.5f, h.D + 0.1f}, h.wallCol, 2.f, false);
        roof.box(M, {0.f, h.H, 0.f}, {h.L, h.H + 0.08f, h.D}, h.roofCol, 2.f, false);
    }
    // okna
    Rng rng(seed);
    MeshBuilder& win = c.bk.get(W.mat.window, kLodNear, ref, 12);
    MeshBuilder& wlit = c.bk.get(W.mat.windowLit, kLodMid, ref, 12);
    auto windowQ = [&](glm::vec3 o, glm::vec3 x, glm::vec3 y, float w, float hh) {
        glm::vec3 n = glm::normalize(glm::cross(x, y));
        bool lit = rng.f() < h.litFrac;
        MeshBuilder& mb = lit ? wlit : win;
        mb.quadP(o + n * 0.03f, o + n * 0.03f + x * w, o + n * 0.03f + x * w + y * hh, o + n * 0.03f + y * hh, kW);
    };
    glm::vec3 X = glm::normalize(glm::vec3(M[0])), Y(0, 1, 0), Z = glm::normalize(glm::vec3(M[2]));
    for (int fl = 0; fl < h.floors; ++fl) {
        float y0 = h.sill + fl * h.floorH;
        if (h.windowBand) {
            for (float x = 1.f; x + h.winW <= h.L - 1.f; x += h.winW) {
                windowQ(P(x + h.winW, y0, 0.f), -X, Y, h.winW, h.winH);
                windowQ(P(x, y0, h.D), X, Y, h.winW, h.winH);
            }
            continue;
        }
        int nx = std::max(1, int((h.L - 1.f) / h.winSpacing));
        float sp = h.L / float(nx);
        for (int i = 0; i < nx; ++i) {
            float x = sp * (i + 0.5f) - h.winW * 0.5f;
            if (h.door && fl == 0 && i == nx / 2) continue;
            windowQ(P(x + h.winW, y0, 0.f), -X, Y, h.winW, h.winH);
            windowQ(P(x, y0, h.D), X, Y, h.winW, h.winH);
        }
        int nz = std::max(1, int((h.D - 1.f) / h.winSpacing));
        float spz = h.D / float(nz);
        for (int i = 0; i < nz; ++i) {
            float z = spz * (i + 0.5f) - h.winW * 0.5f;
            windowQ(P(0.f, y0, z), Z, Y, h.winW, h.winH);
            windowQ(P(h.L, y0, z + h.winW), -Z, Y, h.winW, h.winH);
        }
    }
    if (h.door) {
        int nx = std::max(1, int((h.L - 1.f) / h.winSpacing));
        float x = h.L / float(nx) * (nx / 2 + 0.5f) - 0.55f;
        MeshBuilder& dr = c.bk.get(W.mat.wood, kLodNear, ref, 12);
        glm::vec3 o = P(x, 0.45f, 0.f) - Z * 0.03f;
        dr.quadP(o + X * 1.1f, o, o + Y * 2.1f, o + X * 1.1f + Y * 2.1f, glm::vec4(0.55f, 0.4f, 0.3f, 1.f));
    }
    if (h.chimney && h.roof != 0) {
        MeshBuilder& ch = c.bk.get(W.mat.concreteDark, lod, ref, 11);
        float cx = h.L * (0.3f + 0.4f * rng.f());
        ch.box(M, {cx - 0.3f, h.H, h.D * 0.5f - 0.3f}, {cx + 0.3f, h.H + h.roofH + 0.9f, h.D * 0.5f + 0.3f}, glm::vec4(0.75f, 0.45f, 0.38f, 1.f), 1.f, false);
    }
    // obrys na mape
    std::array<glm::vec2, 4> q;
    glm::vec3 p0 = P(0, 0, 0), p1 = P(h.L, 0, 0), p2 = P(h.L, 0, h.D), p3 = P(0, 0, h.D);
    q = {glm::vec2(p0.x, p0.z), glm::vec2(p1.x, p1.z), glm::vec2(p2.x, p2.z), glm::vec2(p3.x, p3.z)};
    W.buildings2d.push_back(q);
}

glm::vec3 plant3(const WorldData& W, float u, float v, float y) {
    glm::vec2 p = plantPt(W, u, v);
    return {p.x, y, p.y};
}

}  // namespace

void buildScenery(WorldData& W, gfx::Renderer& r) {
    const TestTrack& T = W.track;
    const SampledPath& P = T.path;
    Buckets bk(250.f);
    Ctx c{W, bk};
    glm::vec3 U3 = P.dirH(0.f), V3 = P.rightH(0.f), Y(0, 1, 0);
    auto plantM = [&](float u, float v, float y) { return basis(U3, Y, V3, plant3(W, u, v, y)); };
    const float yard = W.plantLevel;
    const float floorY = P.at(0.f).pos.y - 0.172f;

    // ======================================================= hala postojowa (2 tory, 138 x 18 m)
    {
        const float u0 = -8.f, u1 = T.sHallEnd, v0 = -12.25f, v1 = 5.75f, H = 9.5f, ridge = 12.2f;
        const float vm = 0.5f * (v0 + v1);
        glm::mat4 M = plantM(0.f, 0.f, floorY);
        glm::vec3 ref = plant3(W, 60.f, 0.f, floorY);
        MeshBuilder& cl = bk.get(W.mat.cladding, kLodFar, ref, 20);
        MeshBuilder& cn = bk.get(W.mat.concrete, kLodMid, ref, 20);
        MeshBuilder& st = bk.get(W.mat.paint, kLodMid, ref, 20);
        glm::vec4 wc = lin(0.86f, 0.87f, 0.88f), band = lin(0.12f, 0.24f, 0.45f);
        const float t = 0.25f, dy = yard - floorY - 0.3f;
        // sciany dlugie (cokol betonowy + blacha) z pasem okien
        for (float v : {v0, v1}) {
            float a = v == v0 ? v - t : v, b = v == v0 ? v : v + t;
            cn.box(M, {u0, dy, a}, {u1, 1.2f, b}, kW, 1.f, false);
            cl.box(M, {u0, 1.2f, a}, {u1, 4.4f, b}, wc, 1.f, false);
            cl.box(M, {u0, 6.6f, a}, {u1, H, b}, wc, 1.f, false);
            cl.box(M, {u0, 8.4f, a - 0.02f}, {u1, 9.0f, b + 0.02f}, band, 1.f, false);
            MeshBuilder& gl = bk.get(W.mat.window, kLodMid, ref, 21);
            for (float u = u0 + 0.5f; u < u1 - 2.5f; u += 3.f) {
                float vv = v == v0 ? a : b;
                glm::vec3 p0 = glm::vec3(M * glm::vec4(u, 4.4f, vv, 1)), p1 = glm::vec3(M * glm::vec4(u + 3.f, 4.4f, vv, 1));
                glm::vec3 p2 = glm::vec3(M * glm::vec4(u + 3.f, 6.6f, vv, 1)), p3 = glm::vec3(M * glm::vec4(u, 6.6f, vv, 1));
                if (v == v0) { gl.quadP(p1, p0, p3, p2, kW); gl.quadP(p0, p1, p2, p3, kW * 0.6f); }
                else { gl.quadP(p0, p1, p2, p3, kW); gl.quadP(p1, p0, p3, p2, kW * 0.6f); }
            }
            // slupy wewnetrzne
            for (float u = u0 + 1.f; u <= u1; u += 6.f) st.box(M, {u - 0.15f, 0.f, (v == v0 ? v + 0.02f : v - 0.32f)}, {u + 0.15f, H, (v == v0 ? v + 0.32f : v - 0.02f)}, lin(0.3f, 0.32f, 0.35f));
        }
        // sciana tylna i szczyty
        cn.box(M, {u0 - t, dy, v0 - t}, {u0, 1.2f, v1 + t}, kW, 1.f, false);
        cl.box(M, {u0 - t, 1.2f, v0 - t}, {u0, H, v1 + t}, wc, 1.f, false);
        // czolo z wrotami: otwor v -9.1..2.6, wys. 7.2
        const float ov0 = -9.1f, ov1 = 2.6f, oh = 7.2f;
        cn.box(M, {u1, dy, v0 - t}, {u1 + t, 1.2f, ov0}, kW, 1.f, false);
        cn.box(M, {u1, dy, ov1}, {u1 + t, 1.2f, v1 + t}, kW, 1.f, false);
        cl.box(M, {u1, 1.2f, v0 - t}, {u1 + t, H, ov0}, wc, 1.f, false);
        cl.box(M, {u1, 1.2f, ov1}, {u1 + t, H, v1 + t}, wc, 1.f, false);
        cl.box(M, {u1, oh, ov0}, {u1 + t, H, ov1}, wc, 1.f, false);
        st.box(M, {u1 + t, oh, ov0 - 0.2f}, {u1 + t + 0.55f, oh + 0.6f, ov1 + 0.2f}, lin(0.5f, 0.52f, 0.55f));  // kaseta bramy rolowanej
        st.box(M, {u1 + t, 0.f, ov0 - 0.25f}, {u1 + t + 0.15f, oh, ov0}, lin(0.95f, 0.75f, 0.1f));  // prowadnice (zolte)
        st.box(M, {u1 + t, 0.f, ov1}, {u1 + t + 0.15f, oh, ov1 + 0.25f}, lin(0.95f, 0.75f, 0.1f));
        // trojkaty szczytowe
        for (int e = 0; e < 2; ++e) {
            float u = e ? u1 + t : u0 - t;
            glm::vec3 a = glm::vec3(M * glm::vec4(u, H, v0 - t, 1)), b = glm::vec3(M * glm::vec4(u, H, v1 + t, 1)), tt = glm::vec3(M * glm::vec4(u, ridge, vm, 1));
            glm::vec3 n = (e ? 1.f : -1.f) * U3;
            uint32_t i0 = cl.vert(a, n, {0, 0}, wc), i1 = cl.vert(b, n, {18, 0}, wc), i2 = cl.vert(tt, n, {9, 2.7f}, wc);
            if (e) cl.tri(i0, i2, i1);
            else cl.tri(i0, i1, i2);
            uint32_t j0 = cl.vert(a, -n, {0, 0}, wc * 0.7f), j1 = cl.vert(b, -n, {18, 0}, wc * 0.7f), j2 = cl.vert(tt, -n, {9, 2.7f}, wc * 0.7f);
            if (e) cl.tri(j0, j1, j2);
            else cl.tri(j0, j2, j1);
        }
        // dach (dwie polacie + spod) + swietlik
        MeshBuilder& rf = bk.get(W.mat.roofMetal, kLodFar, ref, 20);
        glm::vec4 rc = lin(0.55f, 0.57f, 0.6f);
        for (int sd = 0; sd < 2; ++sd) {
            float ve = sd ? v1 + t + 0.5f : v0 - t - 0.5f;
            float ye = H - 0.5f * (ridge - H) / (0.5f * (v1 - v0));
            glm::vec3 e0 = glm::vec3(M * glm::vec4(u0 - 0.8f, ye, ve, 1)), e1 = glm::vec3(M * glm::vec4(u1 + 0.8f, ye, ve, 1));
            glm::vec3 r0 = glm::vec3(M * glm::vec4(u0 - 0.8f, ridge, vm, 1)), r1 = glm::vec3(M * glm::vec4(u1 + 0.8f, ridge, vm, 1));
            if (sd) { rf.quadP(e1, r1, r0, e0, rc, {0, 0}, {140, 10}); rf.quadP(e0, r0, r1, e1, lin(0.35f, 0.36f, 0.38f), {0, 0}, {140, 10}); }
            else { rf.quadP(e0, r0, r1, e1, rc, {0, 0}, {140, 10}); rf.quadP(e1, r1, r0, e0, lin(0.35f, 0.36f, 0.38f), {0, 0}, {140, 10}); }
        }
        // kratownice dachu (pas dolny na 9.0 m) + lampy
        for (float u = u0 + 1.f; u <= u1; u += 6.f) {
            glm::vec3 a = glm::vec3(M * glm::vec4(u, 9.0f, v0, 1)), b = glm::vec3(M * glm::vec4(u, 9.0f, v1, 1)), tt = glm::vec3(M * glm::vec4(u, ridge - 0.3f, vm, 1));
            st.rod(a, b, 0.08f, 5, lin(0.3f, 0.32f, 0.35f));
            st.rod(a, tt, 0.07f, 5, lin(0.3f, 0.32f, 0.35f));
            st.rod(b, tt, 0.07f, 5, lin(0.3f, 0.32f, 0.35f));
            st.rod(glm::mix(a, b, 0.5f), tt, 0.05f, 4, lin(0.3f, 0.32f, 0.35f));
            if (int(u) % 12 == 5 || true) {
                for (float v : {-2.75f, -8.5f, 3.2f}) {
                    glm::vec3 lp = glm::vec3(M * glm::vec4(u + 3.f, 8.6f, v, 1));
                    MeshBuilder& lm = bk.get(W.mat.emissiveWhite, kLodMid, ref, 22);
                    lm.box(basis(U3, Y, V3, lp), {-0.6f, -0.05f, -0.12f}, {0.6f, 0.05f, 0.12f}, kW);
                    if (int(u) % 12 == 5) {
                        LampPost L;
                        L.pos = lp - glm::vec3(0, 0.3f, 0);
                        L.intensity = 60.f;
                        L.range = 16.f;
                        L.color = {0.95f, 0.97f, 1.f};
                        W.lamps.push_back(L);
                    }
                }
            }
        }
        // napis nad brama
        if (W.font.ok) {
            glm::vec3 o = glm::vec3(M * glm::vec4(u1 + t + 0.02f, 8.75f, vm, 1));
            MeshBuilder& bd = bk.get(W.mat.signFace, kLodMid, ref, 23);
            glm::vec3 xd = -V3;  // patrzac na czolo od strony toru (kierunek -U)
            bd.quadP(o - xd * 6.5f - Y * 0.75f, o + xd * 6.5f - Y * 0.75f, o + xd * 6.5f + Y * 0.75f, o - xd * 6.5f + Y * 0.75f, band);
            MeshBuilder& tx = bk.get(W.mat.text, kLodMid, ref, 23);
            emitText(tx, W.font, "STADLER  ·  Hala postojowa EZT", o + U3 * 0.01f - Y * 0.32f, xd, Y, 0.62f, kW, 1);
        }
        std::array<glm::vec2, 4> q = {plantPt(W, u0, v0), plantPt(W, u1, v0), plantPt(W, u1, v1), plantPt(W, u0, v1)};
        W.buildings2d.push_back(q);
        // kozly oporowe (tor 1 i tor 2)
        for (int k = 0; k < 1 + int(W.extra.size()); ++k) {
            const SampledPath& pp = k == 0 ? P : W.extra[size_t(k - 1)];
            PathSample q0 = pp.at(0.f);
            glm::vec3 d = pp.dirH(0.f), rt = pp.rightH(0.f);
            glm::mat4 B = basis(rt, Y, -d, q0.pos - Y * 0.172f - d * 0.6f);
            MeshBuilder& kb = bk.get(W.mat.paint, kLodNear, q0.pos, 24);
            kb.box(B, {-1.1f, 0.f, -0.4f}, {1.1f, 1.25f, 0.4f}, lin(0.2f, 0.2f, 0.22f));
            for (float x : {-0.88f, 0.88f})
                kb.cylinder(basis(rt, -d, Y, q0.pos - Y * 0.172f + Y * 1.06f - d * 0.2f + rt * x), 0.17f, 0.17f, 0.45f, 10, lin(0.25f, 0.25f, 0.27f), true);
            // tarcza "koniec toru" (czerwono-biala)
            glm::vec3 o = q0.pos + Y * 1.35f - d * 0.15f;
            kb.quadP(o - rt * 0.5f, o + rt * 0.5f, o + rt * 0.5f + Y * 0.35f, o - rt * 0.5f + Y * 0.35f, lin(0.85f, 0.1f, 0.08f));
            kb.quadP(o - rt * 0.5f + Y * 0.35f, o + rt * 0.5f + Y * 0.35f, o + rt * 0.5f + Y * 0.6f, o - rt * 0.5f + Y * 0.6f, kW);
        }
    }

    // ======================================================= hale zakladu
    {
        House A{250.f, 96.f, 14.f, 2.5f, 1, W.mat.cladding, W.mat.roofMetal, lin(0.88f, 0.89f, 0.9f), lin(0.5f, 0.52f, 0.55f)};
        A.winW = 3.f; A.winH = 2.2f; A.sill = 6.f; A.windowBand = true; A.door = false; A.chimney = false; A.litFrac = 0.6f;
        buildHouse(c, plantM(-235.f, 40.f, yard), A, 101, kLodFar);
        House B = A;
        B.L = 250.f; B.D = 80.f; B.H = 12.f;
        buildHouse(c, plantM(-235.f, 170.f, yard), B, 102, kLodFar);
        House C{92.f, 34.f, 10.5f, 0.f, 0, W.mat.wall, W.mat.roofMetal, lin(0.93f, 0.93f, 0.91f), lin(0.4f, 0.4f, 0.42f)};
        C.floors = 3; C.floorH = 3.3f; C.winW = 1.6f; C.winH = 1.6f; C.winSpacing = 2.6f; C.sill = 1.1f; C.chimney = false; C.litFrac = 0.5f;
        buildHouse(c, plantM(55.f, 205.f, yard), C, 103, kLodFar);
        House D{110.f, 64.f, 10.f, 1.5f, 1, W.mat.cladding, W.mat.roofMetal, lin(0.8f, 0.82f, 0.84f), lin(0.5f, 0.52f, 0.55f)};
        D.winW = 3.f; D.winH = 1.6f; D.sill = 5.f; D.windowBand = true; D.door = false; D.chimney = false;
        buildHouse(c, plantM(50.f, 40.f, yard), D, 104, kLodFar);
        // pas firmowy + napis na hali A
        glm::mat4 MA = plantM(-235.f, 40.f, yard);
        MeshBuilder& bd = bk.get(W.mat.signFace, kLodFar, glm::vec3(MA[3]), 25);
        glm::vec3 o = glm::vec3(MA * glm::vec4(125.f, 11.2f, -0.04f, 1.f));
        glm::vec3 xd = -U3, zn = -V3;
        (void)zn;
        bd.quadP(o - xd * 125.f - Y * 1.1f, o + xd * 125.f - Y * 1.1f, o + xd * 125.f + Y * 1.1f, o - xd * 125.f + Y * 1.1f, lin(0.12f, 0.24f, 0.45f));
        // napis zwrocony na polnoc (w strone toru) - normalna -V3
        MeshBuilder& tx = bk.get(W.mat.text, kLodFar, glm::vec3(MA[3]), 25);
        emitText(tx, W.font, "STADLER POLSKA  ·  ZAKŁAD SIEDLCE", o - V3 * 0.02f - Y * 0.55f, -U3, Y, 1.4f, kW, 1);
        // komin kotlowni
        MeshBuilder& ch = bk.get(W.mat.concreteDark, kLodFar, plant3(W, -250.f, 300.f, yard), 26);
        ch.cylinder(basis(U3, Y, V3, plant3(W, -250.f, 300.f, yard - 1.f)), 2.2f, 1.2f, 42.f, 14, lin(0.62f, 0.33f, 0.26f), true);
        ch.cylinder(basis(U3, Y, V3, plant3(W, -250.f, 300.f, yard + 38.f)), 1.35f, 1.35f, 1.2f, 14, lin(0.25f, 0.22f, 0.2f), false);
        // ogrodzenie zakladu (panele 2.5 m, slupki)
        MeshBuilder& fe = bk.get(W.mat.fence, kLodNear, plant3(W, 0, 150, yard), 27);
        const glm::vec2 mn = W.plantMin, mx = W.plantMax;
        std::vector<glm::vec2> poly = {{mn.x, mn.y}, {mx.x, mn.y}, {mx.x, mx.y}, {mn.x, mx.y}, {mn.x, mn.y}};
        for (size_t e = 0; e + 1 < poly.size(); ++e) {
            glm::vec2 a = poly[e], b = poly[e + 1];
            float L = glm::length(b - a);
            int n = int(L / 2.5f);
            for (int i = 0; i < n; ++i) {
                glm::vec2 p0 = glm::mix(a, b, float(i) / n), p1 = glm::mix(a, b, float(i + 1) / n);
                glm::vec2 w0 = plantPt(W, p0.x, p0.y), w1 = plantPt(W, p1.x, p1.y);
                // przerwy: tory i drogi
                glm::vec2 mid = 0.5f * (w0 + w1);
                if (nearestTrack(W, mid.x, mid.y, 30.f).d < 7.f || distToRoad(W, mid.x, mid.y) < 5.f) continue;
                float g0 = groundHeightAt(W, w0.x, w0.y), g1 = groundHeightAt(W, w1.x, w1.y);
                glm::vec3 A3(w0.x, g0, w0.y), B3(w1.x, g1, w1.y);
                fe.quadP(A3, B3, B3 + Y * 2.f, A3 + Y * 2.f, kW, {0, 0}, {glm::length(B3 - A3), 2.f});
                MeshBuilder& ps = bk.get(W.mat.paint, kLodNear, A3, 27);
                ps.box(glm::translate(glm::mat4(1.f), A3), {-0.04f, -0.3f, -0.04f}, {0.04f, 2.1f, 0.04f}, lin(0.22f, 0.27f, 0.24f), 0.f, false);
            }
        }
    }

    // ======================================================= drogi (wstegi)
    for (const auto& rd : W.roads) {
        float hw = rd.width * 0.5f;
        gfx::MaterialId mat = rd.asphalt ? W.mat.asphalt : W.mat.gravel;
        size_t n = rd.pts.size();
        bool prev = false;
        uint32_t pb = 0;
        float along = 0.f;
        for (size_t i = 0; i < n; ++i) {
            glm::vec3 p = rd.pts[i];
            if (i > 0) along += glm::length(glm::vec2(p.x - rd.pts[i - 1].x, p.z - rd.pts[i - 1].z));
            glm::vec3 d = rd.pts[std::min(i + 1, n - 1)] - rd.pts[i > 0 ? i - 1 : 0];
            d.y = 0.f;
            d = glm::normalize(d);
            glm::vec3 nn(-d.z, 0.f, d.x);
            NearTrack nt = nearestTrack(W, p.x, p.z, 30.f);
            bool gap = nt.d < 2.1f || inPlant(W, p.x, p.z, -6.f);
            MeshBuilder& mb = bk.get(mat, kLodFar, p, 30);
            if (gap) { prev = false; continue; }
            float y = p.y;
            // nad przepustem/rzeka: niweleta nie nizej niz woda + 1.8
            uint32_t b = uint32_t(mb.v.size());
            const float xs[5] = {-hw - 0.7f, -hw, 0.f, hw, hw + 0.7f};
            const float ys[5] = {-0.55f, 0.f, 0.05f, 0.f, -0.55f};
            for (int k = 0; k < 5; ++k) {
                glm::vec3 q = glm::vec3(p.x, y + ys[k], p.z) + nn * xs[k];
                glm::vec4 col = (k == 0 || k == 4) ? lin(0.42f, 0.45f, 0.3f) : kW;
                mb.vert(q, {0, 1, 0}, {(xs[k] + hw) / 2.f, along / 2.f}, col);
            }
            if (prev && &mb == &bk.get(mat, kLodFar, rd.pts[i - 1], 30)) {
                for (int k = 0; k < 4; ++k) mb.quad(pb + k, pb + k + 1, b + k + 1, b + k);
            } else if (prev) {
                // przejscie miedzy kubelkami: powtorz poprzedni przekroj
                glm::vec3 pp = rd.pts[i - 1];
                glm::vec3 d2 = glm::normalize(glm::vec3(rd.pts[i].x - pp.x, 0.f, rd.pts[i].z - pp.z));
                glm::vec3 n2(-d2.z, 0.f, d2.x);
                uint32_t b2 = uint32_t(mb.v.size());
                for (int k = 0; k < 5; ++k)
                    mb.vert(glm::vec3(pp.x, pp.y + ys[k], pp.z) + n2 * xs[k], {0, 1, 0}, {(xs[k] + hw) / 2.f, (along - 2.f) / 2.f},
                            (k == 0 || k == 4) ? lin(0.42f, 0.45f, 0.3f) : kW);
                for (int k = 0; k < 4; ++k) mb.quad(b2 + k, b2 + k + 1, b + k + 1, b + k);
            }
            // normalne: gora z lekkim pochyleniem
            for (int k = 0; k < 5; ++k) mb.v[b + k].normal = glm::normalize(glm::vec3(0, 1, 0) + nn * (k < 2 ? -0.15f : (k > 2 ? 0.15f : 0.f)));
            pb = b;
            prev = true;
            // barierki nad rzeka (przepust)
            if (distToRiver(W, p.x, p.z) < W.riverHalfWidth + 3.f && i % 2 == 0) {
                MeshBuilder& br = bk.get(W.mat.concrete, kLodMid, p, 31);
                for (float sgn : {-1.f, 1.f}) {
                    glm::vec3 q = glm::vec3(p.x, y, p.z) + nn * (sgn * (hw + 0.25f));
                    br.box(basis(d, Y, glm::cross(d, Y), q), {-1.05f, -0.8f, -0.2f}, {1.05f, 0.75f, 0.2f}, kW, 1.f, false);
                }
            }
        }
    }

    // ======================================================= przejazdy kolejowo-drogowe
    {
        // ramie rogatki (biale z czerwonymi pasami), lokalnie wzdluz +X
        MeshBuilder bm;
        float len = 4.2f;
        for (float x = 0.f; x < len; x += 0.5f) {
            bool red = int(x / 0.5f) % 2 == 0;
            bm.box(glm::mat4(1.f), {x, -0.05f, -0.05f}, {std::min(len, x + 0.5f), 0.05f, 0.05f}, red ? lin(0.85f, 0.08f, 0.06f) : kW, 0.f, true);
        }
        bm.box(glm::mat4(1.f), {-0.8f, -0.12f, -0.1f}, {0.f, 0.12f, 0.1f}, lin(0.25f, 0.25f, 0.27f), 0.f, true);
        W.boomMesh = r.createMesh(bm.data("rogatka"));
        W.boomMat = W.mat.paint;
        for (int k = 0; k < 2; ++k) {
            LevelCrossing lc;
            lc.s = k == 0 ? T.sCrossing1 : T.sCrossing2;
            lc.barriers = k == 0;
            lc.boomLen = len;
            PathSample q = P.at(lc.s);
            glm::vec3 t = P.dirH(lc.s), n = P.rightH(lc.s);
            float yr = q.pos.y;
            float rw = 4.5f;
            // plyty przejazdowe
            MeshBuilder& pl = bk.get(W.mat.rubber, kLodMid, q.pos, 32);
            glm::mat4 B = basis(n, Y, -t, glm::vec3(q.pos.x, yr, q.pos.z));
            pl.box(B, {-0.68f, -0.25f, -(rw * 0.5f + 0.6f)}, {0.68f, -0.012f, rw * 0.5f + 0.6f}, lin(0.3f, 0.3f, 0.3f), 1.f, false);
            pl.box(B, {0.84f, -0.25f, -(rw * 0.5f + 0.6f)}, {2.2f, -0.012f, rw * 0.5f + 0.6f}, lin(0.3f, 0.3f, 0.3f), 1.f, false);
            pl.box(B, {-2.2f, -0.25f, -(rw * 0.5f + 0.6f)}, {-0.84f, -0.012f, rw * 0.5f + 0.6f}, lin(0.3f, 0.3f, 0.3f), 1.f, false);
            for (int sgi = 0; sgi < 2; ++sgi) {
                float sg = sgi ? -1.f : 1.f;
                // sygnalizator dla ruchu nadjezdzajacego od strony sg*n: po prawej stronie jezdni
                glm::vec3 basePos = glm::vec3(q.pos.x, 0.f, q.pos.z) + n * (sg * 6.5f) + t * (sg * (rw * 0.5f + 1.1f));
                basePos.y = groundHeightAt(W, basePos.x, basePos.z);
                glm::vec3 face = n * sg;
                glm::vec3 fx = glm::normalize(glm::cross(Y, face));
                MeshBuilder& st = bk.get(W.mat.paint, kLodMid, basePos, 32);
                st.cylinder(glm::translate(glm::mat4(1.f), basePos - Y * 0.3f), 0.07f, 0.07f, 4.2f, 8, kW, true);
                // pasy czerwono-biale na slupie
                for (float h = 0.4f; h < 2.4f; h += 0.8f)
                    st.cylinder(glm::translate(glm::mat4(1.f), basePos + Y * h), 0.075f, 0.075f, 0.4f, 8, lin(0.85f, 0.08f, 0.06f), false);
                // tarcza sygnalizatora: czarna, dwie lampy poziomo
                glm::vec3 hc = basePos + Y * 2.9f + face * 0.08f;
                st.box(basis(fx, Y, face, hc), {-0.55f, -0.22f, 0.f}, {0.55f, 0.22f, 0.04f}, lin(0.04f, 0.04f, 0.04f));
                for (int L = 0; L < 2; ++L) {
                    glm::vec3 lp = hc + fx * (L ? 0.3f : -0.3f) + face * 0.05f;
                    st.cylinder(basis(fx, face, -Y, lp), 0.16f, 0.16f, 0.16f, 12, lin(0.04f, 0.04f, 0.04f), false);
                    MeshBuilder& off = bk.get(W.mat.lampOff, kLodNear, lp, 32);
                    off.quadP(lp - fx * 0.12f - Y * 0.12f + face * 0.002f, lp + fx * 0.12f - Y * 0.12f + face * 0.002f,
                              lp + fx * 0.12f + Y * 0.12f + face * 0.002f, lp - fx * 0.12f + Y * 0.12f + face * 0.002f, kW);
                    lc.lightPos[sgi * 2 + L] = lp + face * 0.01f;
                    lc.lightFacing[sgi * 2 + L] = face;
                }
                // krzyz sw. Andrzeja (G-3)
                glm::vec3 cc = basePos + Y * 3.75f + face * 0.1f;
                MeshBuilder& cr = bk.get(W.mat.signFace, kLodMid, cc, 32);
                for (int a = 0; a < 2; ++a) {
                    float ang = a ? 0.785f : -0.785f;
                    glm::vec3 ax = fx * std::cos(ang) + Y * std::sin(ang), ay = glm::normalize(glm::cross(face, ax));
                    for (int seg = 0; seg < 6; ++seg) {
                        float x0 = -0.6f + seg * 0.2f;
                        glm::vec4 col = seg % 2 ? kW : lin(0.85f, 0.08f, 0.06f);
                        glm::vec3 o = cc + face * (a ? 0.01f : 0.f);
                        cr.quadP(o + ax * x0 - ay * 0.09f, o + ax * (x0 + 0.2f) - ay * 0.09f, o + ax * (x0 + 0.2f) + ay * 0.09f, o + ax * x0 + ay * 0.09f, col);
                    }
                }
                if (lc.barriers) {
                    glm::vec3 piv = basePos + Y * 1.0f - face * 0.0f + n * 0.f;
                    piv += -face * 0.35f;  // napedy rogatki przed sygnalizatorem
                    MeshBuilder& dr = bk.get(W.mat.paint, kLodMid, piv, 32);
                    dr.box(basis(fx, Y, face, piv - Y * 1.0f), {-0.25f, 0.f, -0.2f}, {0.25f, 1.15f, 0.2f}, lin(0.85f, 0.85f, 0.83f));
                    lc.boomPivot[sgi] = piv + Y * 0.12f;
                    lc.boomDir[sgi] = -t * sg;
                    lc.boomAxis[sgi] = glm::normalize(glm::cross(lc.boomDir[sgi], Y));
                }
            }
            W.crossings.push_back(lc);
        }
    }

    // ======================================================= mosty blachownicowe
    {
        struct Br { float s0, s1; };
        for (Br b : {Br{T.sBridge0, T.sBridge1}, Br{T.sBridgeB0, T.sBridgeB1}}) {
            glm::vec3 ref = P.at(0.5f * (b.s0 + b.s1)).pos;
            MeshBuilder& cn = bk.get(W.mat.concrete, kLodFar, ref, 40);
            MeshBuilder& sd = bk.get(W.mat.paint, kLodFar, ref, 40);
            glm::vec4 gcol = lin(0.30f, 0.40f, 0.42f);
            float lvl;
            glm::vec3 mid = P.at(0.5f * (b.s0 + b.s1)).pos;
            distToRiver(W, mid.x, mid.z, &lvl);
            // przyczolki
            for (int e = 0; e < 2; ++e) {
                float s = e ? b.s1 : b.s0;
                PathSample q = P.at(s);
                glm::vec3 t = P.dirH(s), n = P.rightH(s);
                glm::mat4 B = basis(n, Y, -t, glm::vec3(q.pos.x, q.pos.y, q.pos.z));
                float z0 = e ? -3.5f : -0.5f, z1 = e ? 0.5f : 3.5f;  // lokalne Z = -t
                cn.box(B, {-5.f, lvl - 1.5f - q.pos.y, z0}, {5.f, -0.75f, z1}, kW, 2.f, false);
                // skrzydla
                for (float sx : {-1.f, 1.f})
                    cn.box(B, {sx > 0 ? 4.5f : -5.5f, lvl - 1.f - q.pos.y, e ? -9.f : -0.5f}, {sx > 0 ? 5.5f : -4.5f, -0.3f, e ? 0.5f : 9.f}, kW, 2.f, false);
                // gzyms
                cn.box(B, {-3.4f, -0.75f, z0}, {3.4f, -0.1f, z1}, kW, 1.f, false);
            }
            // pomost (koryto tluczniowe) + dzwigary
            for (float s = b.s0 - 0.2f; s < b.s1 + 0.2f; s += 3.f) {
                float s2 = std::min(s + 3.f, b.s1 + 0.2f);
                PathSample q = P.at(0.5f * (s + s2));
                glm::vec3 t = P.dirH(q.pos.x * 0.f + 0.5f * (s + s2)), n = P.rightH(0.5f * (s + s2));
                glm::mat4 B = basis(n, Y, -t, q.pos);
                float hl = 0.5f * (s2 - s) + 0.02f;
                cn.box(B, {-2.9f, -1.25f, -hl}, {2.9f, -0.75f, hl}, kW, 1.f, true);
                cn.box(B, {-3.05f, -1.25f, -hl}, {-2.75f, -0.05f, hl}, kW, 1.f, false);
                cn.box(B, {2.75f, -1.25f, -hl}, {3.05f, -0.05f, hl}, kW, 1.f, false);
                for (float x : {-1.3f, 1.3f}) {
                    sd.box(B, {x - 0.3f, -1.29f, -hl}, {x + 0.3f, -1.25f, hl}, gcol, 0.f, true);   // pas gorny
                    sd.box(B, {x - 0.012f, -2.85f, -hl}, {x + 0.012f, -1.29f, hl}, gcol, 0.f, true);  // srodnik
                    sd.box(B, {x - 0.3f, -2.89f, -hl}, {x + 0.3f, -2.85f, hl}, gcol, 0.f, true);  // pas dolny
                    for (float zz : {-0.75f, 0.75f}) sd.box(B, {x - 0.12f, -2.85f, zz - 0.01f}, {x + 0.12f, -1.29f, zz + 0.01f}, gcol, 0.f, false);
                }
                // stezenia
                sd.rod(glm::vec3(B * glm::vec4(-1.3f, -2.8f, -hl, 1)), glm::vec3(B * glm::vec4(1.3f, -2.8f, hl, 1)), 0.04f, 4, gcol);
                // chodnik + bariera
                sd.box(B, {-3.6f, -0.12f, -hl}, {-3.05f, -0.08f, hl}, lin(0.45f, 0.45f, 0.45f), 0.f, true);
                sd.box(B, {3.05f, -0.12f, -hl}, {3.6f, -0.08f, hl}, lin(0.45f, 0.45f, 0.45f), 0.f, true);
                for (float x : {-3.55f, 3.55f}) {
                    sd.box(B, {x - 0.03f, -0.08f, -0.03f}, {x + 0.03f, 1.0f, 0.03f}, gcol, 0.f, false);
                    sd.box(B, {x - 0.025f, 0.95f, -hl}, {x + 0.025f, 1.02f, hl}, gcol, 0.f, false);
                    sd.box(B, {x - 0.015f, 0.45f, -hl}, {x + 0.015f, 0.5f, hl}, gcol, 0.f, false);
                }
            }
        }
    }

    // ======================================================= wies (domy przy drogach B i C)
    {
        Rng rng(4242);
        std::vector<glm::vec2> placed;
        auto tryHouse = [&](glm::vec2 roadP, glm::vec2 dir, float side, int type) {
            glm::vec2 nn(-dir.y, dir.x);
            float off = rng.range(14.f, 22.f);
            glm::vec2 front = roadP + nn * (side * off);
            float L = type == 0 ? rng.range(9.f, 11.f) : (type == 1 ? rng.range(10.f, 13.f) : rng.range(14.f, 20.f));
            float D = type == 0 ? rng.range(9.f, 10.5f) : (type == 1 ? rng.range(8.f, 9.5f) : rng.range(8.f, 10.f));
            glm::vec2 ctr = front + nn * (side * D * 0.5f);
            if (type == 2) ctr += nn * (side * 22.f) + dir * rng.range(-6.f, 6.f);
            for (auto& p : placed)
                if (glm::length(p - ctr) < 24.f) return;
            NearTrack nt = nearestTrack(W, ctr.x, ctr.y, 100.f);
            if (nt.d < 48.f || distToRiver(W, ctr.x, ctr.y) < 35.f || inPlant(W, ctr.x, ctr.y, 25.f)) return;
            if (std::abs(ctr.x) > W.terrainHalf - 50.f || std::abs(ctr.y) > W.terrainHalf - 50.f) return;
            placed.push_back(ctr);
            // uklad: x wzdluz drogi, z od drogi (front przy z=0)
            glm::vec3 X3(dir.x, 0.f, dir.y), Z3 = glm::vec3(nn.x, 0.f, nn.y) * side;
            if (side < 0.f) X3 = -X3;  // prawoskretnosc: X x Y = Z
            float g = 1e9f;
            glm::vec2 o2 = ctr - glm::vec2(X3.x, X3.z) * (L * 0.5f) - glm::vec2(Z3.x, Z3.z) * (D * 0.5f);
            for (int a = 0; a < 2; ++a)
                for (int b2 = 0; b2 < 2; ++b2) {
                    glm::vec2 q = o2 + glm::vec2(X3.x, X3.z) * (L * a) + glm::vec2(Z3.x, Z3.z) * (D * b2);
                    g = std::min(g, groundHeightAt(W, q.x, q.y));
                }
            glm::mat4 M = basis(X3, Y, Z3, glm::vec3(o2.x, g + 0.05f, o2.y));
            static const glm::vec3 walls[] = {{0.93f, 0.90f, 0.82f}, {0.95f, 0.95f, 0.93f}, {0.86f, 0.84f, 0.78f}, {0.90f, 0.86f, 0.70f},
                                              {0.80f, 0.82f, 0.80f}, {0.93f, 0.85f, 0.78f}, {0.78f, 0.74f, 0.68f}};
            static const glm::vec3 roofs[] = {{0.55f, 0.24f, 0.16f}, {0.35f, 0.2f, 0.15f}, {0.25f, 0.25f, 0.27f}, {0.62f, 0.3f, 0.18f}};
            House h{L, D, 0.f, 0.f, 0, W.mat.wall, W.mat.roofTile, lin(walls[rng.irange(0, 6)]), lin(roofs[rng.irange(0, 3)])};
            if (type == 0) {  // kostka
                h.H = 6.4f; h.floors = 2; h.roof = 2; h.roofH = 1.4f; h.roofMat = W.mat.roofMetal;
                h.roofCol = lin(rng.f() < 0.5f ? glm::vec3(0.32f, 0.3f, 0.3f) : glm::vec3(0.45f, 0.25f, 0.18f));
                h.winSpacing = 3.f;
            } else if (type == 1) {  // dom z dwuspadowym dachem
                h.H = 3.6f; h.floors = 1; h.roof = 1; h.roofH = rng.range(3.5f, 4.6f);
            } else {  // stodola / budynek gospodarczy
                h.H = 4.2f; h.roof = 1; h.roofH = 3.2f; h.wallMat = rng.f() < 0.5f ? W.mat.wood : W.mat.wall;
                h.wallCol = h.wallMat == W.mat.wood ? kW : lin(0.72f, 0.42f, 0.33f);
                h.roofMat = W.mat.roofMetal; h.roofCol = lin(0.45f, 0.46f, 0.47f);
                h.winW = 0.8f; h.winH = 0.6f; h.sill = 2.6f; h.winSpacing = 5.f; h.door = false; h.chimney = false; h.litFrac = 0.f;
            }
            buildHouse(c, M, h, rng.u());
        };
        for (const auto& rd : W.roads) {
            bool village = rd.name == "ul. Kolejowa" || rd.name == "droga gruntowa";
            bool south = rd.name.find("Fabryczna") != std::string::npos;
            float acc = 0.f;
            for (size_t i = 1; i + 1 < rd.pts.size(); ++i) {
                glm::vec2 p(rd.pts[i].x, rd.pts[i].z);
                acc += 2.f;
                if (acc < rng.range(26.f, 40.f)) continue;
                acc = 0.f;
                float dv = glm::length(p - W.villageCenter);
                bool ok = village ? (dv < 420.f || rd.name == "ul. Kolejowa") : (south && p.y > W.plantMax.y);
                if (!ok) {
                    if (rng.f() < 0.04f && !south) ok = true;  // pojedyncze zagrody
                    else continue;
                }
                glm::vec2 d = glm::normalize(glm::vec2(rd.pts[i + 1].x - rd.pts[i - 1].x, rd.pts[i + 1].z - rd.pts[i - 1].z));
                for (float side : {-1.f, 1.f}) {
                    if (rng.f() < 0.25f) continue;
                    int type = rng.f() < 0.45f ? 0 : 1;
                    tryHouse(p, d, side, type);
                    if (rng.f() < 0.35f) tryHouse(p, d, side, 2);
                }
            }
        }
        LOGI("Wies: %zu budynkow", placed.size());
    }

    // ======================================================= baloty slomy na scierniskach
    {
        MeshBuilder bm;
        bm.cylinder(glm::rotate(glm::translate(glm::mat4(1.f), {-0.6f, 0.75f, 0.f}), -kPi * 0.5f, glm::vec3(0, 0, 1)), 0.75f, 0.75f, 1.2f, 12, kW, true);
        gfx::MeshId bale = W.makeShared(r, bm, "balot");
        gfx::AABB bb = r.meshBounds(bale);
        Buckets ib(400.f);
        Rng rng(777);
        int cnt = 0;
        for (float z = -W.terrainHalf + 100.f; z < W.terrainHalf - 100.f; z += 70.f)
            for (float x = -W.terrainHalf + 100.f; x < W.terrainHalf - 100.f; x += 70.f) {
                if (rng.f() > 0.22f) continue;
                NearTrack nt = nearestTrack(W, x, z, 60.f);
                if (nt.d < 45.f || forestMask(W, x, z) > 0.f || distToRoad(W, x, z) < 15.f || inPlant(W, x, z, 20.f) || distToRiver(W, x, z) < 40.f) continue;
                int cl = surfaceClass(W, x, z, nt);
                if (cl != kSurfWheat && cl != kSurfBarley && cl != kSurfDisked) continue;
                int n = rng.irange(3, 9);
                for (int k = 0; k < n; ++k) {
                    float bx = x + rng.range(-25.f, 25.f), bz = z + rng.range(-25.f, 25.f);
                    float g = groundHeightAt(W, bx, bz);
                    glm::mat4 M = glm::rotate(glm::translate(glm::mat4(1.f), {bx, g - 0.05f, bz}), rng.range(0.f, kTwoPi), Y);
                    ib.inst(bale, W.mat.straw, kLodMid, M, bb);
                    ++cnt;
                }
            }
        ib.flushInst(r, W, true);
        LOGI("Baloty: %d", cnt);
    }
    bk.flush(r, W, "scenografia", true);
}

}  // namespace world::detail
