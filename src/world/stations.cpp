// ============================================================================
//  SWIAT - perony (0.76 m nad glowka, krawedz 1.725 m od osi), wiaty, lawki, latarnie, tablice nazw,
//  wskazniki W4, semafory swietlne (maszt, tarcza tla, komory, tabliczki), W8/W9, slupki hektometrowe.
// ============================================================================
#include "world/world_internal.h"
#include "core/log.h"

#include <algorithm>
#include <cstdio>

namespace world::detail {

namespace {
const glm::vec4 kWhite(1.f), kBlack(0.02f, 0.02f, 0.02f, 1.f);

// Tablica: czarna ramka + lico + napis (linie od gory). n = normalna lica (do widza).
void board(Buckets& bk, const WorldData& W, int lod, const glm::vec3& c, const glm::vec3& xdir, const glm::vec3& ydir,
           float w, float h, const glm::vec4& bg, const glm::vec4& border, const std::vector<std::string>& lines,
           float capH, const glm::vec4& txt, bool backSide = true) {
    glm::vec3 n = glm::normalize(glm::cross(xdir, ydir));
    MeshBuilder& f = bk.get(W.mat.signFace, lod, c);
    float b = std::min(w, h) * 0.06f;
    auto Q = [&](MeshBuilder& mb, glm::vec3 o, float ww, float hh, glm::vec4 col, glm::vec3 x, glm::vec3 y) {
        mb.quadP(o - x * ww * 0.5f - y * hh * 0.5f, o + x * ww * 0.5f - y * hh * 0.5f, o + x * ww * 0.5f + y * hh * 0.5f,
                 o - x * ww * 0.5f + y * hh * 0.5f, col);
    };
    Q(f, c, w, h, border, xdir, ydir);
    Q(f, c + n * 0.003f, w - 2.f * b, h - 2.f * b, bg, xdir, ydir);
    if (backSide) Q(f, c - n * 0.004f, w, h, glm::vec4(0.45f, 0.46f, 0.47f, 1.f), -xdir, ydir);
    MeshBuilder& t = bk.get(W.mat.text, lod, c);
    float total = float(lines.size()) * capH * 1.45f;
    for (size_t i = 0; i < lines.size(); ++i) {
        float y = total * 0.5f - capH * 1.45f * (float(i) + 0.5f) - capH * 0.5f;
        emitText(t, W.font, lines[i], c + n * 0.007f + ydir * y, xdir, ydir, capH, txt, 1);
    }
}

void post(Buckets& bk, const WorldData& W, int lod, const glm::vec3& base, float h, float r = 0.035f) {
    MeshBuilder& st = bk.get(W.mat.steel, lod, base);
    st.cylinder(glm::translate(glm::mat4(1.f), base - glm::vec3(0, 0.4f, 0)), r, r, h + 0.4f, 6, kWhite, true);
}
}  // namespace

void buildStations(WorldData& W, gfx::Renderer& r) {
    const TestTrack& T = W.track;
    const SampledPath& P = T.path;
    Buckets bk(200.f);
    for (const Station& st : T.st) {
        const float sg = float(st.side);
        const float edge = 1.725f, width = 5.6f, back = edge + width;
        // ---------------- korpus peronu
        std::vector<float> ss;
        for (float s = st.sStart; s < st.sEnd; s += 4.f) ss.push_back(s);
        ss.push_back(st.sEnd);
        MeshBuilder& top = bk.get(W.mat.paving, kLodMid, P.at(st.sStart).pos, 1);
        MeshBuilder& wall = bk.get(W.mat.concrete, kLodMid, P.at(st.sStart).pos, 1);
        MeshBuilder& yl = bk.get(W.mat.yellowLine, kLodNear, P.at(st.sStart).pos, 1);
        auto at = [&](float s, float x, float y) {
            PathSample q = P.at(s);
            glm::vec3 rh = P.rightH(s);
            return glm::vec3(q.pos.x, q.pos.y + y, q.pos.z) + rh * (x * sg);
        };
        const float ytop = 0.76f;
        for (size_t j = 0; j + 1 < ss.size(); ++j) {
            float a = ss[j], b = ss[j + 1];
            // gorna powierzchnia: krawedz (jasna) + plyty
            auto strip = [&](MeshBuilder& mb, float x0, float x1, float y, glm::vec4 col, float uvs) {
                glm::vec3 p0 = at(a, x0, y), p1 = at(a, x1, y), p2 = at(b, x1, y), p3 = at(b, x0, y);
                glm::vec2 u0(x0 / uvs, a / uvs), u1(x1 / uvs, b / uvs);
                if (sg < 0) mb.quadP(p0, p3, p2, p1, col, {u0.y, u0.x}, {u1.y, u1.x});
                else mb.quadP(p0, p1, p2, p3, col, u0, u1);
            };
            strip(wall, edge, edge + 0.35f, ytop, glm::vec4(0.95f, 0.95f, 0.93f, 1.f), 1.f);
            strip(top, edge + 0.35f, back, ytop, kWhite, 2.f);
            strip(yl, 2.62f, 2.80f, ytop + 0.004f, kWhite, 1.f);
            // sciana czolowa (od toru) i tylna
            glm::vec3 f0 = at(a, edge, ytop), f1 = at(b, edge, ytop), f2 = at(b, edge, -0.55f), f3 = at(a, edge, -0.55f);
            if (sg < 0) wall.quadP(f3, f2, f1, f0, glm::vec4(0.8f, 0.8f, 0.78f, 1.f), {0, 0}, {(b - a), 1.3f});
            else wall.quadP(f0, f1, f2, f3, glm::vec4(0.8f, 0.8f, 0.78f, 1.f), {0, 0}, {(b - a), 1.3f});
            glm::vec3 g0 = at(a, back, ytop), g1 = at(b, back, ytop), g2 = at(b, back, -1.8f), g3 = at(a, back, -1.8f);
            if (sg < 0) wall.quadP(g0, g1, g2, g3, glm::vec4(0.8f, 0.8f, 0.78f, 1.f), {0, 0}, {(b - a), 2.5f});
            else wall.quadP(g3, g2, g1, g0, glm::vec4(0.8f, 0.8f, 0.78f, 1.f), {0, 0}, {(b - a), 2.5f});
            // pochwyt pod krawedzia (cien) - wneka pod plyta krawedziowa
        }
        // sciany czolowe konca peronu
        for (int e = 0; e < 2; ++e) {
            float s = e ? st.sEnd : st.sStart;
            glm::vec3 p0 = at(s, edge, -0.55f), p1 = at(s, back, -1.8f), p2 = at(s, back, ytop), p3 = at(s, edge, ytop);
            bool flip = (e == 0) == (sg > 0);
            if (flip) wall.quadP(p0, p1, p2, p3, kWhite, {0, 0}, {3, 1});
            else wall.quadP(p3, p2, p1, p0, kWhite, {0, 0}, {3, 1});
        }
        // ---------------- balustrada tylna i na koncach
        {
            MeshBuilder& rail = bk.get(W.mat.paint, kLodNear, at(st.sStart, back, 0), 2);
            glm::vec4 rc(0.25f, 0.33f, 0.40f, 1.f);
            for (float s = st.sStart + 1.f; s <= st.sEnd - 1.f; s += 2.5f) {
                rail.box(glm::translate(glm::mat4(1.f), at(s, back - 0.12f, ytop)), {-0.03f, 0.f, -0.03f}, {0.03f, 1.1f, 0.03f}, rc);
            }
            std::vector<glm::vec3> tr, mr;
            for (float s = st.sStart + 1.f; s <= st.sEnd - 0.99f; s += 4.f) {
                tr.push_back(at(s, back - 0.12f, ytop + 1.1f));
                mr.push_back(at(s, back - 0.12f, ytop + 0.55f));
            }
            rail.tube(tr, 0.025f, 5, rc);
            rail.tube(mr, 0.015f, 4, rc);
        }
        // ---------------- wiata (srodek peronu, 36 m)
        float sm = 0.5f * (st.sStart + st.sEnd);
        {
            MeshBuilder& fr = bk.get(W.mat.paint, kLodMid, at(sm, 5.f, 0), 3);
            MeshBuilder& rf = bk.get(W.mat.roofMetal, kLodMid, at(sm, 5.f, 0), 3);
            glm::vec4 steel(0.28f, 0.30f, 0.33f, 1.f);
            float s0 = sm - 18.f, s1 = sm + 18.f;
            for (float s = s0; s <= s1 + 0.01f; s += 6.f) {
                glm::vec3 b0 = at(s, 6.4f, ytop);
                fr.box(glm::translate(glm::mat4(1.f), b0), {-0.09f, 0.f, -0.09f}, {0.09f, 3.15f, 0.09f}, steel);
                // wspornik dachu
                fr.rod(at(s, 6.4f, ytop + 2.6f), at(s, 3.1f, ytop + 3.25f), 0.05f, 5, steel);
            }
            // dach (lekko pochylony od toru)
            for (float s = s0 - 0.5f; s < s1 + 0.5f; s += 4.f) {
                float b = std::min(s + 4.f, s1 + 0.5f);
                glm::vec3 a0 = at(s, 2.9f, ytop + 3.32f), a1 = at(s, 6.9f, ytop + 3.12f), a2 = at(b, 6.9f, ytop + 3.12f), a3 = at(b, 2.9f, ytop + 3.32f);
                glm::vec3 d(0, 0.12f, 0);
                if (sg < 0) {
                    rf.quadP(a0 + d, a3 + d, a2 + d, a1 + d, glm::vec4(0.7f, 0.72f, 0.75f, 1.f), {0, 0}, {4, 4});
                    rf.quadP(a0, a1, a2, a3, glm::vec4(0.55f, 0.57f, 0.6f, 1.f), {0, 0}, {4, 4});
                } else {
                    rf.quadP(a0 + d, a1 + d, a2 + d, a3 + d, glm::vec4(0.7f, 0.72f, 0.75f, 1.f), {0, 0}, {4, 4});
                    rf.quadP(a0, a3, a2, a1, glm::vec4(0.55f, 0.57f, 0.6f, 1.f), {0, 0}, {4, 4});
                }
                // obrobka krawedzi
                fr.box(glm::translate(glm::mat4(1.f), (a0 + a3) * 0.5f), {-0.08f, 0.f, -0.08f}, {0.08f, 0.14f, 0.08f}, steel);
            }
            fr.tube({at(s0 - 0.5f, 2.9f, ytop + 3.38f), at(s1 + 0.5f, 2.9f, ytop + 3.38f)}, 0.08f, 6, steel, true);
            // sciana tylna szklana
            MeshBuilder& gl = bk.get(W.mat.glass, kLodNear, at(sm, 6.5f, 0), 3);
            for (float s = s0; s < s1 - 0.01f; s += 6.f) {
                glm::vec3 p0 = at(s, 6.55f, ytop + 0.15f), p1 = at(s + 6.f, 6.55f, ytop + 0.15f), p2 = at(s + 6.f, 6.55f, ytop + 2.4f), p3 = at(s, 6.55f, ytop + 2.4f);
                gl.quadP(p0, p1, p2, p3, kWhite);
                fr.rod(at(s, 6.55f, ytop + 2.4f), at(s + 6.f, 6.55f, ytop + 2.4f), 0.03f, 4, steel);
                fr.rod(at(s, 6.55f, ytop + 0.15f), at(s + 6.f, 6.55f, ytop + 0.15f), 0.03f, 4, steel);
            }
            // lawki pod wiata
            MeshBuilder& wd = bk.get(W.mat.wood, kLodNear, at(sm, 5.f, 0), 3);
            for (int k = -2; k <= 2; ++k) {
                if (k == 0) continue;
                float s = sm + k * 6.5f;
                glm::vec3 c = at(s, 5.9f, ytop);
                PathSample q = P.at(s);
                glm::vec3 rh = P.rightH(s) * sg;
                glm::vec3 td = glm::normalize(glm::vec3(q.t.x, 0, q.t.z));
                glm::mat4 M = basis(td, glm::vec3(0, 1, 0), glm::cross(td, glm::vec3(0, 1, 0)), c);
                if (glm::dot(glm::cross(td, glm::vec3(0, 1, 0)), rh) > 0.f) M = basis(-td, glm::vec3(0, 1, 0), glm::cross(-td, glm::vec3(0, 1, 0)), c);
                // M: lokalne Z = od toru (tyl lawki)
                for (int sl = 0; sl < 3; ++sl)
                    wd.box(M, {-0.9f, 0.44f, -0.22f + sl * 0.15f}, {0.9f, 0.47f, -0.1f + sl * 0.15f}, kWhite, 1.f);
                for (int sl = 0; sl < 2; ++sl)
                    wd.box(M, {-0.9f, 0.6f + sl * 0.16f, 0.24f}, {0.9f, 0.72f + sl * 0.16f, 0.27f}, kWhite, 1.f);
                for (float lx : {-0.75f, 0.75f}) {
                    fr.box(M, {lx - 0.03f, 0.f, -0.2f}, {lx + 0.03f, 0.44f, 0.2f}, steel);
                    fr.box(M, {lx - 0.03f, 0.44f, 0.22f}, {lx + 0.03f, 0.9f, 0.27f}, steel);
                }
            }
            // kosze na smieci
            for (int k : {-1, 1}) {
                glm::vec3 c = at(sm + k * 16.f, 5.4f, ytop);
                fr.cylinder(glm::translate(glm::mat4(1.f), c), 0.2f, 0.2f, 0.75f, 8, glm::vec4(0.15f, 0.35f, 0.2f, 1.f), true);
            }
        }
        // ---------------- latarnie co 25 m
        {
            for (float s = st.sStart + 8.f; s < st.sEnd - 4.f; s += 24.f) {
                glm::vec3 b = at(s, 4.1f, ytop);
                MeshBuilder& lp = bk.get(W.mat.paint, kLodMid, b, 4);
                glm::vec4 c(0.3f, 0.32f, 0.35f, 1.f);
                lp.cylinder(glm::translate(glm::mat4(1.f), b), 0.07f, 0.045f, 5.2f, 6, c, false);
                glm::vec3 hd = b + glm::vec3(0, 5.2f, 0);
                glm::vec3 toT = -P.rightH(s) * sg;
                lp.rod(hd, hd + toT * 0.7f + glm::vec3(0, 0.15f, 0), 0.035f, 5, c);
                glm::vec3 lh = hd + toT * 0.85f + glm::vec3(0, 0.12f, 0);
                lp.box(glm::translate(glm::mat4(1.f), lh), {-0.22f, -0.05f, -0.22f}, {0.22f, 0.06f, 0.22f}, c);
                MeshBuilder& gl = bk.get(W.mat.lampGlass, kLodMid, b, 4);
                gl.quadP(lh + glm::vec3(-0.18f, -0.055f, 0.18f), lh + glm::vec3(-0.18f, -0.055f, -0.18f),
                         lh + glm::vec3(0.18f, -0.055f, -0.18f), lh + glm::vec3(0.18f, -0.055f, 0.18f), kWhite);
                LampPost L;
                L.pos = lh - glm::vec3(0, 0.12f, 0);
                L.intensity = 40.f;
                L.range = 24.f;
                W.lamps.push_back(L);
            }
        }
        // ---------------- tablice z nazwa stacji (granat, biale litery)
        {
            float fw = W.font.ok ? W.font.width(st.name) * 0.26f + 0.6f : 3.f;
            for (float s : {st.sStart + 20.f, sm + 26.f, st.sEnd - 20.f}) {
                glm::vec3 c = at(s, 4.9f, ytop + 2.55f);
                glm::vec3 td = glm::normalize(glm::vec3(P.at(s).t.x, 0, P.at(s).t.z));
                glm::vec3 xd = -sg * td;  // patrzac od toru
                for (float o : {-fw * 0.38f, fw * 0.38f}) post(bk, W, kLodMid, at(s, 4.9f, ytop) + xd * o, 2.85f, 0.04f);
                board(bk, W, kLodMid, c, xd, glm::vec3(0, 1, 0), fw, 0.55f, lin(0.06f, 0.18f, 0.42f),
                      glm::vec4(0.9f, 0.9f, 0.9f, 1.f), {st.name}, 0.26f, kWhite, false);
                board(bk, W, kLodMid, c - glm::cross(xd, glm::vec3(0, 1, 0)) * 0.012f, -xd, glm::vec3(0, 1, 0), fw, 0.55f,
                      lin(0.06f, 0.18f, 0.42f), glm::vec4(0.9f, 0.9f, 0.9f, 1.f), {st.name}, 0.26f, kWhite, false);
            }
        }
        // ---------------- W4 (miejsce zatrzymania czola)
        {
            float s = st.stopS;
            glm::vec3 td = glm::normalize(glm::vec3(P.at(s).t.x, 0, P.at(s).t.z));
            glm::vec3 b = at(s, 2.15f, ytop);
            post(bk, W, kLodMid, b, 1.9f);
            glm::vec3 xd = glm::normalize(glm::cross(td, glm::vec3(0, 1, 0)));  // prawo patrzac wzdluz +s
            board(bk, W, kLodMid, b + glm::vec3(0, 1.95f, 0) - td * 0.05f, xd, glm::vec3(0, 1, 0), 0.45f, 0.6f, kWhite, kBlack,
                  {"W4"}, 0.16f, kBlack);
        }
    }
    bk.flush(r, W, "perony", true);
}

// ================================================================ semafory, wskazniki, slupki
void buildSignals(WorldData& W, gfx::Renderer& r) {
    const TestTrack& T = W.track;
    const SampledPath& P = T.path;
    Buckets bk(200.f);
    W.sigVis.clear();
    for (size_t i = 0; i < T.sig.size(); ++i) {
        const Signal& g = T.sig[i];
        float s = g.s;
        PathSample q = P.at(s);
        glm::vec3 rh = P.rightH(s), td = P.dirH(s);
        glm::vec3 base = glm::vec3(q.pos.x, q.pos.y - 0.71f, q.pos.z) + rh * (2.95f * float(g.side));
        base.y = std::min(base.y, groundHeightAt(W, base.x, base.z) + 0.05f);
        int nl = g.type == kSigBlock ? 3 : 5;
        float lampDy = 0.36f;
        float headH = nl == 3 ? 1.25f : 2.25f;
        float headTop = q.pos.y + (nl == 3 ? 5.3f : 5.9f);
        float mastTop = headTop;
        MeshBuilder& st = bk.get(W.mat.paint, kLodMid, base, 5);
        MeshBuilder& co = bk.get(W.mat.concrete, kLodNear, base, 5);
        glm::vec4 grey(0.55f, 0.57f, 0.58f, 1.f), black(0.03f, 0.03f, 0.03f, 1.f);
        co.box(basis(rh, glm::vec3(0, 1, 0), -td, base), {-0.35f, -0.8f, -0.35f}, {0.35f, 0.2f, 0.35f}, kWhite, 1.f, false);
        st.cylinder(glm::translate(glm::mat4(1.f), base + glm::vec3(0, 0.2f, 0)), 0.1f, 0.085f, mastTop - base.y - 0.2f, 8, grey, true);
        // drabinka od strony pola
        glm::vec3 lb = base + rh * (0.25f * float(g.side));
        for (float o : {-0.18f, 0.18f}) st.rod(lb + td * o + glm::vec3(0, 0.3f, 0), lb + td * o + glm::vec3(0, mastTop - base.y - 0.6f, 0), 0.015f, 4, grey);
        for (float h = 0.6f; h < mastTop - base.y - 0.7f; h += 0.35f) st.rod(lb - td * 0.18f + glm::vec3(0, h, 0), lb + td * 0.18f + glm::vec3(0, h, 0), 0.01f, 4, grey);
        st.rod(lb + glm::vec3(0, 0.5f, 0), base + glm::vec3(0, 0.5f, 0), 0.015f, 4, grey);
        st.rod(lb + glm::vec3(0, mastTop - base.y - 0.8f, 0), base + glm::vec3(0, mastTop - base.y - 0.8f, 0), 0.015f, 4, grey);
        // tarcza tla (czarna z biala obwodka), lico zwrocone do nadjezdzajacego pociagu (-td)
        glm::vec3 hc = glm::vec3(base.x, headTop - headH * 0.5f, base.z) - td * 0.14f;
        glm::vec3 xd = rh;  // patrzac wzdluz +s
        glm::vec3 n = -td;
        MeshBuilder& hb = bk.get(W.mat.paint, kLodMid, base, 6);
        glm::mat4 HM = basis(xd, glm::vec3(0, 1, 0), n, hc);
        hb.box(HM, {-0.30f, -headH * 0.5f, -0.06f}, {0.30f, headH * 0.5f, 0.f}, black);
        hb.box(HM, {-0.33f, -headH * 0.5f - 0.03f, -0.065f}, {0.33f, headH * 0.5f + 0.03f, -0.01f}, kWhite);
        SignalVisual sv;
        sv.signal = int(i);
        sv.facing = n;
        for (int k = 0; k < 5; ++k) {
            int slot = k;
            if (nl == 3 && k > 2) break;
            float y = headH * 0.5f - 0.24f - lampDy * float(slot) - (k == 4 ? 0.12f : 0.f);
            glm::vec3 lp = hc + glm::vec3(0, y, 0) + n * 0.012f;
            sv.lampPos[k] = lp;
            sv.hasLamp[k] = true;
            // daszek
            hb.box(basis(xd, glm::vec3(0, 1, 0), n, lp + glm::vec3(0, 0.1f, 0)), {-0.12f, 0.f, 0.f}, {0.12f, 0.015f, 0.16f}, black);
            hb.cylinder(basis(xd, n, -glm::vec3(0, 1, 0), lp), 0.105f, 0.105f, 0.035f, 12, black, false);
        }
        W.sigVis.push_back(sv);
        // tabliczka z oznaczeniem
        glm::vec3 pc = glm::vec3(base.x, headTop - headH - 0.35f, base.z) - td * 0.12f;
        board(bk, W, kLodNear, pc, xd, glm::vec3(0, 1, 0), 0.42f, 0.34f, kWhite, kBlack, {g.plate}, 0.17f, kBlack);
    }

    // ---------------- wskazniki W8 (ograniczenie) i W9 (ostrzegawczy)
    auto signAt = [&](float s, int kind, int kmh) {
        PathSample q = P.at(s);
        glm::vec3 rh = P.rightH(s), td = P.dirH(s);
        glm::vec3 b = glm::vec3(q.pos.x, q.pos.y - 0.6f, q.pos.z) + rh * 2.75f;
        b.y = std::min(b.y, groundHeightAt(W, b.x, b.z) + 0.05f);
        float topY = q.pos.y + 2.6f;
        post(bk, W, kLodMid, b, topY - b.y, 0.04f);
        glm::vec3 c = glm::vec3(b.x, topY, b.z) - td * 0.05f;
        std::string num = std::to_string(kmh / 10);
        if (kind == 0) {
            board(bk, W, kLodMid, c, rh, glm::vec3(0, 1, 0), 0.65f, 0.65f, kWhite, kBlack, {num}, 0.34f, kBlack);
        } else {
            // trojkat wierzcholkiem w dol (zolty, czarna obwodka)
            MeshBuilder& f = bk.get(W.mat.signFace, kLodMid, c);
            glm::vec3 n = -td, x = rh, y(0, 1, 0);
            auto tri = [&](glm::vec3 o, float sz, glm::vec4 col) {
                glm::vec3 a = o + y * (sz * 0.5f) - x * (sz * 0.577f), bb = o + y * (sz * 0.5f) + x * (sz * 0.577f), cc = o - y * (sz * 0.5f);
                uint32_t i0 = f.vert(a, n, {0, 0}, col), i1 = f.vert(cc, n, {0, 0}, col), i2 = f.vert(bb, n, {0, 0}, col);
                f.tri(i0, i1, i2);
            };
            tri(c, 0.85f, kBlack);
            tri(c + n * 0.003f, 0.72f, lin(0.98f, 0.78f, 0.05f));
            MeshBuilder& t = bk.get(W.mat.text, kLodMid, c);
            emitText(t, W.font, num, c + n * 0.006f + y * 0.02f, x, y, 0.2f, kBlack, 1);
            MeshBuilder& bkf = bk.get(W.mat.signFace, kLodMid, c);
            glm::vec3 a = c - n * 0.004f + y * 0.425f + x * 0.49f, bb = c - n * 0.004f + y * 0.425f - x * 0.49f, cc = c - n * 0.004f - y * 0.425f;
            uint32_t i0 = bkf.vert(a, -n, {0, 0}, glm::vec4(0.45f, 0.46f, 0.47f, 1.f)), i1 = bkf.vert(cc, -n, {0, 0}, glm::vec4(0.45f, 0.46f, 0.47f, 1.f)),
                     i2 = bkf.vert(bb, -n, {0, 0}, glm::vec4(0.45f, 0.46f, 0.47f, 1.f));
            bkf.tri(i0, i1, i2);
        }
    };
    float prev = 160.f;
    for (size_t i = 0; i < T.lim.size(); ++i) {
        const SpeedLimit& l = T.lim[i];
        if (i == 0) {
            signAt(std::max(l.sStart, 140.f) + 3.f, 0, int(l.kmh));
            prev = l.kmh;
            continue;
        }
        if (l.kmh != prev) {
            signAt(l.sStart, 0, int(l.kmh));
            if (l.kmh < prev && l.sStart - 700.f > T.Ls) signAt(l.sStart - 700.f, 1, int(l.kmh));
        }
        prev = l.kmh;
    }

    // ---------------- slupki hektometrowe / kilometrowe (lewa strona)
    for (float s = 100.f; s < T.length() - 20.f; s += 100.f) {
        bool skip = false;
        for (const auto& st : T.st)
            if (s > st.sStart - 10.f && s < st.sEnd + 10.f && st.side < 0) skip = true;
        if (s < T.sHallEnd + 5.f || inBridge(W, s) || std::abs(s - T.sCrossing1) < 15.f || std::abs(s - T.sCrossing2) < 15.f) skip = true;
        if (skip) continue;
        PathSample q = P.at(s);
        glm::vec3 rh = P.rightH(s), td = P.dirH(s);
        glm::vec3 b = glm::vec3(q.pos.x, q.pos.y - 0.7f, q.pos.z) - rh * 3.1f;
        b.y = std::min(b.y, groundHeightAt(W, b.x, b.z) + 0.02f);
        int km = int(std::lround(s / 100.f));
        bool isKm = km % 10 == 0;
        MeshBuilder& c = bk.get(W.mat.concrete, kLodNear, b, 7);
        float ph = isKm ? 1.6f : 1.0f;
        c.box(basis(rh, glm::vec3(0, 1, 0), -td, b), {-0.08f, -0.4f, -0.08f}, {0.08f, ph, 0.08f}, glm::vec4(0.95f, 0.95f, 0.93f, 1.f), 0.5f, false);
        char a[16], bb[16];
        std::snprintf(a, sizeof(a), "%d", km / 10);
        std::snprintf(bb, sizeof(bb), "%d", km % 10);
        glm::vec3 pc = glm::vec3(b.x, b.y + ph - 0.18f, b.z);
        if (isKm) {
            board(bk, W, kLodNear, pc - td * 0.09f, rh, glm::vec3(0, 1, 0), 0.42f, 0.3f, kWhite, kBlack, {std::string(a)}, 0.17f, kBlack);
            board(bk, W, kLodNear, pc + td * 0.09f, -rh, glm::vec3(0, 1, 0), 0.42f, 0.3f, kWhite, kBlack, {std::string(a)}, 0.17f, kBlack);
        } else {
            board(bk, W, kLodClose, pc - td * 0.085f, rh, glm::vec3(0, 1, 0), 0.16f, 0.3f, kWhite, kWhite, {a, bb}, 0.08f, kBlack, false);
            board(bk, W, kLodClose, pc + td * 0.085f, -rh, glm::vec3(0, 1, 0), 0.16f, 0.3f, kWhite, kWhite, {a, bb}, 0.08f, kBlack, false);
        }
    }
    bk.flush(r, W, "semafory_wskazniki", true);
    LOGI("Semafory: %zu, latarnie: %zu", W.sigVis.size(), W.lamps.size());
}

}  // namespace world::detail
