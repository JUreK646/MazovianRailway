// ============================================================================
//  SWIAT - mapa toru: tekstura podkladu (pola, lasy, rzeka, drogi, zabudowa, cieniowanie rzezby) +
//  wektorowy tor, semafory, perony i pociag rysowane ImDrawList. Minimapa (polnoc u gory, sledzi pociag)
//  i pelna mapa z legenda i podzialka.
// ============================================================================
#include "world/world.h"
#include "world/world_internal.h"
#include "gfx/gl.h"
#include "ui/imgui_layer.h"
#include "core/log.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <thread>

namespace world {
using namespace detail;

namespace detail {

static glm::vec3 mapFieldTint(const WorldData& W, float x, float z) {
    NearTrack nt = nearestTrack(W, x, z, 60.f);
    glm::vec3 g = groundColor(W, x, z, 0.f, nt);
    float l = glm::dot(g, glm::vec3(0.33f));
    glm::vec3 pastel = glm::mix(glm::vec3(l), g, 0.55f);
    return glm::mix(pastel, glm::vec3(0.95f, 0.94f, 0.88f), 0.45f);
}

void buildMapTexture(WorldData& W) {
    const int N = 1024;
    W.mapTexSize = N;
    W.mapPixels.assign(size_t(N) * N * 4, 255);
    const float half = W.terrainHalf;
    const float px = 2.f * half / float(N);
    int nt = int(std::max(1u, std::min(8u, std::thread::hardware_concurrency())));
    std::vector<std::thread> th;
    for (int t = 0; t < nt; ++t)
        th.emplace_back([&, t]() {
            for (int j = t; j < N; j += nt)
                for (int i = 0; i < N; ++i) {
                    float x = -half + (i + 0.5f) * px, z = -half + (j + 0.5f) * px;
                    glm::vec3 c = mapFieldTint(W, x, z);
                    float fm = forestMask(W, x, z);
                    c = glm::mix(c, glm::vec3(0.56f, 0.71f, 0.50f) * (0.95f + 0.05f * valueNoise(x / 30.f, z / 30.f, 5)), sat(fm * 1.3f));
                    if (inPlant(W, x, z, 0.f)) c = glm::vec3(0.84f, 0.84f, 0.82f);
                    float rd = distToRoad(W, x, z);
                    if (rd < 5.5f) c = glm::mix(glm::vec3(0.55f, 0.55f, 0.55f), c, sstep(4.5f, 5.5f, rd));
                    if (rd < 3.5f) c = glm::vec3(1.f, 0.98f, 0.9f);
                    float dr = distToRiver(W, x, z);
                    if (dr < W.riverHalfWidth + 4.f) c = glm::mix(glm::vec3(0.50f, 0.70f, 0.88f), c, sstep(W.riverHalfWidth + 2.f, W.riverHalfWidth + 4.f, dr));
                    // cieniowanie rzezby (swiatlo z NW)
                    if (W.hgN > 0) {
                        float gx = (x + half) / W.hgCell, gz = (z + half) / W.hgCell;
                        int ix = std::clamp(int(gx), 1, W.hgN - 2), iz = std::clamp(int(gz), 1, W.hgN - 2);
                        auto H = [&](int a, int b) { return W.hgH[size_t(b) * W.hgN + a]; };
                        float dx = H(ix + 1, iz) - H(ix - 1, iz), dz = H(ix, iz + 1) - H(ix, iz - 1);
                        glm::vec3 n = glm::normalize(glm::vec3(-dx, 2.f * W.hgCell * 0.35f, -dz));
                        float sh = glm::dot(n, glm::normalize(glm::vec3(-1.f, 1.2f, -1.f)));
                        c *= 0.86f + 0.22f * sh;
                    }
                    uint8_t* p = &W.mapPixels[(size_t(j) * N + i) * 4];
                    p[0] = uint8_t(std::clamp(c.r, 0.f, 1.f) * 255.f);
                    p[1] = uint8_t(std::clamp(c.g, 0.f, 1.f) * 255.f);
                    p[2] = uint8_t(std::clamp(c.b, 0.f, 1.f) * 255.f);
                    p[3] = 255;
                }
        });
    for (auto& x : th) x.join();
    // zabudowa
    for (const auto& q : W.buildings2d) {
        glm::vec2 mn(1e9f), mx(-1e9f);
        for (auto& p : q) { mn = glm::min(mn, p); mx = glm::max(mx, p); }
        for (int j = int((mn.y + half) / px); j <= int((mx.y + half) / px); ++j)
            for (int i = int((mn.x + half) / px); i <= int((mx.x + half) / px); ++i) {
                if (i < 0 || j < 0 || i >= N || j >= N) continue;
                glm::vec2 pt(-half + (i + 0.5f) * px, -half + (j + 0.5f) * px);
                bool in = true;
                for (int k = 0; k < 4; ++k) {
                    glm::vec2 a = q[size_t(k)], b = q[size_t((k + 1) % 4)];
                    float cr = (b.x - a.x) * (pt.y - a.y) - (b.y - a.y) * (pt.x - a.x);
                    if (cr < 0.f) { in = false; break; }
                }
                if (!in) {
                    in = true;
                    for (int k = 0; k < 4; ++k) {
                        glm::vec2 a = q[size_t(k)], b = q[size_t((k + 1) % 4)];
                        float cr = (b.x - a.x) * (pt.y - a.y) - (b.y - a.y) * (pt.x - a.x);
                        if (cr > 0.f) { in = false; break; }
                    }
                }
                if (in) {
                    uint8_t* p = &W.mapPixels[(size_t(j) * N + i) * 4];
                    p[0] = 150; p[1] = 146; p[2] = 142;
                }
            }
    }
    // polilinie toru
    W.mapTrack.clear();
    for (float s = 0.f; s <= W.track.length(); s += W.mapStep) {
        glm::vec3 p = W.track.path.at(s).pos;
        W.mapTrack.push_back({p.x, p.z});
    }
    W.mapExtra.clear();
    for (const auto& e : W.extra) {
        std::vector<glm::vec2> v;
        for (float s = 0.f; s <= e.len; s += 5.f) v.push_back({e.at(s).pos.x, e.at(s).pos.z});
        W.mapExtra.push_back(v);
    }
}

}  // namespace detail

namespace {
ImU32 aspectColor(int a, float alpha = 1.f) {
    int A = int(alpha * 255.f);
    switch (a) {
        case 0: return IM_COL32(235, 40, 35, A);
        case 1: return IM_COL32(40, 215, 90, A);
        case 2: return IM_COL32(255, 160, 20, A);
        case 3: return IM_COL32(40, 215, 90, A);
        case 4: return IM_COL32(255, 160, 20, A);
        case 5: return IM_COL32(235, 40, 35, A);
    }
    return IM_COL32(200, 200, 200, A);
}
const char* aspectName(int a) {
    static const char* n[] = {"S1 Stój", "S2 Jazda", "S5 Ostrożnie", "S10 Jazda 40/60", "S13 40/60, stój", "Sz Zastępczy"};
    return (a >= 0 && a < 6) ? n[a] : "?";
}
ImFont* F(int i) {
    ImFont* f = ui::font(i);
    return f ? f : ImGui::GetFont();
}
void text(ImDrawList* dl, int font, float size, ImVec2 p, ImU32 col, const char* s, bool shadow = true) {
    if (shadow) dl->AddText(F(font), size, ImVec2(p.x + 1, p.y + 1), IM_COL32(0, 0, 0, 160), s);
    dl->AddText(F(font), size, p, col, s);
}
ImVec2 textSize(int font, float size, const char* s) { return F(font)->CalcTextSizeA(size, 1e9f, 0.f, s); }
void pill(ImDrawList* dl, ImVec2 c, const char* s, int font, float size, ImU32 bg, ImU32 fg) {
    ImVec2 ts = textSize(font, size, s);
    ImVec2 a(c.x - ts.x * 0.5f - 6, c.y - ts.y * 0.5f - 2), b(c.x + ts.x * 0.5f + 6, c.y + ts.y * 0.5f + 2);
    dl->AddRectFilled(ImVec2(a.x + 1, a.y + 2), ImVec2(b.x + 1, b.y + 2), IM_COL32(0, 0, 0, 70), 6.f);
    dl->AddRectFilled(a, b, bg, 6.f);
    dl->AddText(F(font), size, ImVec2(a.x + 6, a.y + 2), fg, s);
}
void panelShadow(ImDrawList* dl, ImVec2 a, ImVec2 b, float r) {
    for (int i = 6; i >= 1; --i)
        dl->AddRectFilled(ImVec2(a.x - i + 2, a.y - i + 4), ImVec2(b.x + i + 2, b.y + i + 4), IM_COL32(0, 0, 0, 14), r + i);
}
}  // namespace

void World::drawMap(ImDrawList* dl, float x, float y, float w, float h, float trainS, float trainLength, bool full) const {
    WorldData& W = *m;
    const TestTrack& T = W.track;
    if (!dl || W.mapTrack.empty()) return;
    // tekstura GL (leniwie, w watku renderujacym)
    if (W.mapTex == 0 && !W.mapPixels.empty()) {
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W.mapTexSize, W.mapTexSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, W.mapPixels.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        W.mapTex = t;
    }
    // pozycja pociagu
    float front = T.wrapS(trainS);
    float rear;
    if (W.trainSet && std::abs(T.wrapS(W.trainFront) - front) < 2.f) rear = W.trainRear;
    else rear = trainS - trainLength;
    int dir = (trainS >= rear) ? 1 : -1;
    glm::vec3 fp = T.path.at(front).pos;
    const float half = W.terrainHalf;

    ImVec2 a(x, y), b(x + w, y + h);
    const float R = full ? 14.f : 12.f;
    panelShadow(dl, a, b, R);
    // ---- uklad: srodek i skala
    glm::vec2 c;
    float sc;
    if (full) {
        glm::vec2 mn(1e9f), mx(-1e9f);
        for (auto& p : W.mapTrack) { mn = glm::min(mn, p); mx = glm::max(mx, p); }
        mn -= glm::vec2(420.f);
        mx += glm::vec2(420.f);
        c = 0.5f * (mn + mx);
        sc = std::min((w - 270.f) / (mx.x - mn.x), (h - 70.f) / (mx.y - mn.y));
    } else {
        c = {fp.x, fp.z};
        sc = w / 1700.f;
    }
    ImVec2 ctr(full ? x + (w - 250.f) * 0.5f : x + w * 0.5f, full ? y + 30.f + (h - 40.f) * 0.5f : y + h * 0.5f);
    auto S = [&](glm::vec2 p) { return ImVec2(ctr.x + (p.x - c.x) * sc, ctr.y + (p.y - c.y) * sc); };
    // ---- podklad
    {
        ImVec2 ia = full ? ImVec2(x, y) : a, ib = b;
        glm::vec2 wa((ia.x - ctr.x) / sc + c.x, (ia.y - ctr.y) / sc + c.y), wb((ib.x - ctr.x) / sc + c.x, (ib.y - ctr.y) / sc + c.y);
        ImVec2 uva((wa.x + half) / (2 * half), (wa.y + half) / (2 * half)), uvb((wb.x + half) / (2 * half), (wb.y + half) / (2 * half));
        dl->AddRectFilled(a, b, IM_COL32(205, 215, 190, 255), R);
        dl->AddImageRounded((ImTextureID)(intptr_t)W.mapTex, ia, ib, uva, uvb, IM_COL32(255, 255, 255, 255), R);
    }
    dl->PushClipRect(ImVec2(a.x + 2, a.y + 2), ImVec2(b.x - 2, b.y - 2), true);
    // ---- tor
    std::vector<ImVec2> pts;
    pts.reserve(W.mapTrack.size());
    for (auto& p : W.mapTrack) pts.push_back(S(p));
    size_t iLs = size_t(T.Ls / W.mapStep);
    float lw = full ? 1.f : 1.25f;
    dl->AddPolyline(pts.data(), int(pts.size()), IM_COL32(30, 32, 36, 255), 0, 5.5f * lw);
    for (auto& e : W.mapExtra) {
        std::vector<ImVec2> q;
        for (auto& p : e) q.push_back(S(p));
        dl->AddPolyline(q.data(), int(q.size()), IM_COL32(30, 32, 36, 255), 0, 4.f * lw);
        dl->AddPolyline(q.data(), int(q.size()), IM_COL32(175, 178, 182, 255), 0, 2.f * lw);
    }
    dl->AddPolyline(pts.data(), int(pts.size()), IM_COL32(245, 245, 240, 255), 0, 2.6f * lw);
    // podzial "kolejowy": czarne odcinki co 200 m na petli
    for (size_t i = iLs; i + 10 < pts.size(); i += 40) dl->AddPolyline(&pts[i], 11, IM_COL32(30, 32, 36, 255), 0, 2.6f * lw);
    // ---- perony
    for (const auto& st : T.st) {
        std::vector<ImVec2> q;
        for (float s = st.sStart; s <= st.sEnd; s += 10.f) {
            PathSample ps = T.path.at(s);
            glm::vec3 rh = T.path.rightH(s);
            q.push_back(S(glm::vec2(ps.pos.x, ps.pos.z) + glm::vec2(rh.x, rh.z) * (14.f * st.side / std::max(sc, 0.05f) * 0.25f)));
        }
        dl->AddPolyline(q.data(), int(q.size()), IM_COL32(25, 70, 150, 255), 0, full ? 6.f : 7.f);
    }
    // ---- znaczniki km (pelna mapa)
    if (full) {
        for (float s = 1000.f; s < T.length(); s += 1000.f) {
            PathSample ps = T.path.at(s);
            glm::vec3 rh = T.path.rightH(s);
            ImVec2 p0 = S({ps.pos.x, ps.pos.z});
            ImVec2 p1(p0.x - rh.x * 7.f, p0.y - rh.z * 7.f);
            dl->AddLine(p0, p1, IM_COL32(30, 32, 36, 255), 2.f);
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%d", int(s / 1000.f));
            ImVec2 ts = textSize(0, 13.f, buf);
            text(dl, 0, 13.f, ImVec2(p1.x - rh.x * 9.f - ts.x * 0.5f, p1.y - rh.z * 9.f - ts.y * 0.5f), IM_COL32(40, 40, 40, 255), buf, false);
        }
    }
    // ---- semafory
    for (const auto& g : T.sig) {
        PathSample ps = T.path.at(g.s);
        glm::vec3 rh = T.path.rightH(g.s);
        float off = full ? 8.f : 9.f;
        ImVec2 p0 = S({ps.pos.x, ps.pos.z});
        ImVec2 p = ImVec2(p0.x + rh.x * off, p0.y + rh.z * off);
        dl->AddLine(p0, p, IM_COL32(30, 32, 36, 255), 1.5f);
        dl->AddCircleFilled(p, full ? 4.8f : 5.5f, IM_COL32(20, 20, 20, 255), 12);
        dl->AddCircleFilled(p, full ? 3.4f : 4.f, aspectColor(g.aspect), 12);
        if (full) {
            ImVec2 ts = textSize(0, 12.f, g.plate.c_str());
            text(dl, 0, 12.f, ImVec2(p.x + rh.x * 7.f - ts.x * 0.5f, p.y + rh.z * 7.f - ts.y * 0.5f), IM_COL32(20, 20, 20, 255), g.plate.c_str(), false);
        }
    }
    // ---- pociag
    {
        std::vector<ImVec2> q;
        float lo = std::min(rear, trainS), hi = std::max(rear, trainS);
        for (float s = lo; s <= hi + 0.1f; s += 5.f) {
            glm::vec3 p = T.path.at(T.wrapS(s)).pos;
            q.push_back(S({p.x, p.z}));
        }
        float tw = full ? 7.f : 9.f;
        dl->AddPolyline(q.data(), int(q.size()), IM_COL32(20, 20, 20, 255), 0, tw + 3.f);
        dl->AddPolyline(q.data(), int(q.size()), IM_COL32(250, 196, 0, 255), 0, tw);
        if (q.size() > 2) dl->AddPolyline(q.data() + q.size() / 3, int(q.size() / 3) + 1, IM_COL32(80, 170, 60, 255), 0, tw * 0.45f);
        // strzalka kierunku
        glm::vec3 dv = T.path.at(front).t * float(dir);
        glm::vec2 d2 = glm::normalize(glm::vec2(dv.x, dv.z));
        ImVec2 tip = S(glm::vec2(fp.x, fp.z) + d2 * (full ? 9.f : 7.f) / sc * 2.2f);
        glm::vec2 nrm(-d2.y, d2.x);
        float as = full ? 9.f : 11.f;
        ImVec2 p1(tip.x - d2.x * as * 1.4f + nrm.x * as * 0.8f, tip.y - d2.y * as * 1.4f + nrm.y * as * 0.8f);
        ImVec2 p2(tip.x - d2.x * as * 1.4f - nrm.x * as * 0.8f, tip.y - d2.y * as * 1.4f - nrm.y * as * 0.8f);
        dl->AddTriangleFilled(tip, p1, p2, IM_COL32(20, 20, 20, 255));
        ImVec2 t2(tip.x - d2.x * 2.f, tip.y - d2.y * 2.f);
        ImVec2 q1(p1.x + (t2.x - p1.x) * 0.25f, p1.y + (t2.y - p1.y) * 0.25f), q2(p2.x + (t2.x - p2.x) * 0.25f, p2.y + (t2.y - p2.y) * 0.25f);
        dl->AddTriangleFilled(t2, q1, q2, IM_COL32(255, 255, 255, 255));
    }
    // ---- etykiety stacji
    for (const auto& st : T.st) {
        float sm = 0.5f * (st.sStart + st.sEnd);
        PathSample ps = T.path.at(sm);
        glm::vec3 rh = T.path.rightH(sm);
        float off = full ? 46.f : 40.f;
        ImVec2 p0 = S({ps.pos.x, ps.pos.z});
        // etykieta po stronie wewnetrznej petli (lewa), zeby nie nachodzila na zaklad
        ImVec2 p(p0.x - rh.x * off, p0.y - rh.z * off);
        pill(dl, p, st.name.c_str(), 1, full ? 15.f : 13.f, IM_COL32(25, 60, 130, 235), IM_COL32(255, 255, 255, 255));
    }
    // zajezdnia
    {
        ImVec2 p = S(W.hallCenter + glm::vec2(-W.hallDir.y, W.hallDir.x) * 0.f);
        glm::vec2 pp = plantPt(W, -60.f, full ? 330.f : 200.f);
        ImVec2 lp = S(pp);
        (void)p;
        pill(dl, lp, full ? "Zakład Stadler Polska · hala postojowa" : "Zajezdnia", 0, full ? 14.f : 12.f, IM_COL32(60, 60, 64, 220),
             IM_COL32(255, 255, 255, 255));
    }
    dl->PopClipRect();
    dl->AddRect(a, b, IM_COL32(255, 255, 255, 90), R, 0, 1.5f);

    // ---- informacje
    const Track& tr = T;
    int ns = nextSignalIndex(front, dir);
    int nst = nextStationIndex(front, dir);
    float vmax = tr.speedLimitKmh(front);
    if (!full) {
        // kompas
        ImVec2 cn(b.x - 22.f, a.y + 24.f);
        dl->AddCircleFilled(cn, 13.f, IM_COL32(255, 255, 255, 220), 20);
        dl->AddTriangleFilled(ImVec2(cn.x, cn.y - 10), ImVec2(cn.x - 5, cn.y + 2), ImVec2(cn.x + 5, cn.y + 2), IM_COL32(210, 40, 35, 255));
        text(dl, 1, 11.f, ImVec2(cn.x - 4, cn.y + 1), IM_COL32(30, 30, 30, 255), "N", false);
        // pasek informacji
        float bh = 58.f;
        ImVec2 ia(a.x + 8, b.y - bh - 8), ib(b.x - 8, b.y - 8);
        dl->AddRectFilled(ia, ib, IM_COL32(14, 18, 22, 215), 8.f);
        // W8-podobny znak predkosci
        ImVec2 sa(ia.x + 8, ia.y + 9), sb(ia.x + 48, ia.y + 49);
        dl->AddRectFilled(sa, sb, IM_COL32(255, 255, 255, 255), 3.f);
        dl->AddRect(sa, sb, IM_COL32(0, 0, 0, 255), 3.f, 0, 2.5f);
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%d", int(vmax) / 10);
        ImVec2 ts = textSize(1, 26.f, buf);
        dl->AddText(F(1), 26.f, ImVec2((sa.x + sb.x - ts.x) * 0.5f, (sa.y + sb.y - ts.y) * 0.5f), IM_COL32(0, 0, 0, 255), buf);
        float tx = sb.x + 10.f;
        if (ns >= 0) {
            const Signal& g = T.sig[size_t(ns)];
            float d = distanceAlong(front, g.s);
            dl->AddCircleFilled(ImVec2(tx + 6, ia.y + 17), 6.f, aspectColor(g.aspect), 12);
            std::snprintf(buf, sizeof(buf), "%s  %s  %.1f km", g.plate.c_str(), aspectName(g.aspect), d / 1000.f);
            text(dl, 0, 14.f, ImVec2(tx + 17, ia.y + 8), IM_COL32(235, 235, 235, 255), buf);
        }
        if (nst >= 0) {
            const Station& st = T.st[size_t(nst)];
            float d = std::max(0.f, distanceAlong(front, st.stopS));
            std::snprintf(buf, sizeof(buf), "%s  %.1f km", st.name.c_str(), d / 1000.f);
            dl->AddRectFilled(ImVec2(tx + 1, ia.y + 33), ImVec2(tx + 11, ia.y + 43), IM_COL32(40, 90, 190, 255), 2.f);
            text(dl, 0, 14.f, ImVec2(tx + 17, ia.y + 30), IM_COL32(235, 235, 235, 255), buf);
        }
        std::snprintf(buf, sizeof(buf), "km %.2f", front / 1000.f);
        ImVec2 kt = textSize(0, 12.f, buf);
        dl->AddRectFilled(ImVec2(b.x - kt.x - 50.f, a.y + 8.f), ImVec2(b.x - 42.f, a.y + 24.f), IM_COL32(255, 255, 255, 200), 4.f);
        text(dl, 0, 12.f, ImVec2(b.x - kt.x - 46.f, a.y + 9.f), IM_COL32(30, 30, 30, 255), buf, false);
        return;
    }
    // ---- pelna mapa: tytul, legenda, podzialka
    text(dl, 2, 22.f, ImVec2(a.x + 18, a.y + 12), IM_COL32(25, 30, 35, 255), "Tor próbny Siedlce", false);
    {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "pętla %.2f km · tor odstawczy %.2f km · 3 stacje · %zu semaforów", T.Lloop / 1000.f,
                      T.Ls / 1000.f, T.sig.size());
        text(dl, 0, 14.f, ImVec2(a.x + 20, a.y + 40), IM_COL32(45, 50, 55, 255), buf, false);
    }
    // legenda
    ImVec2 la(b.x - 250.f, a.y + 14.f), lb(b.x - 14.f, a.y + 330.f);
    dl->AddRectFilled(la, lb, IM_COL32(16, 20, 24, 225), 10.f);
    float ly = la.y + 12.f;
    text(dl, 1, 16.f, ImVec2(la.x + 14, ly), IM_COL32(255, 255, 255, 255), "Legenda");
    ly += 30.f;
    auto item = [&](auto drawIcon, const char* label) {
        drawIcon(ImVec2(la.x + 28, ly + 8));
        text(dl, 0, 14.f, ImVec2(la.x + 52, ly), IM_COL32(225, 225, 225, 255), label);
        ly += 24.f;
    };
    item([&](ImVec2 p) {
        dl->AddLine(ImVec2(p.x - 14, p.y), ImVec2(p.x + 14, p.y), IM_COL32(30, 32, 36, 255), 6.f);
        dl->AddLine(ImVec2(p.x - 13, p.y), ImVec2(p.x + 13, p.y), IM_COL32(245, 245, 240, 255), 3.f);
    }, "tor zelektryfikowany 3 kV");
    item([&](ImVec2 p) { dl->AddLine(ImVec2(p.x - 14, p.y), ImVec2(p.x + 14, p.y), IM_COL32(25, 70, 150, 255), 6.f); }, "peron (200 m)");
    item([&](ImVec2 p) { dl->AddLine(ImVec2(p.x - 14, p.y), ImVec2(p.x + 14, p.y), IM_COL32(250, 196, 0, 255), 8.f); }, "pociąg ER75");
    for (int k : {0, 2, 1}) {
        char lab[64];
        std::snprintf(lab, sizeof(lab), "semafor: %s", aspectName(k));
        item([&](ImVec2 p) {
            dl->AddCircleFilled(p, 5.f, IM_COL32(20, 20, 20, 255), 12);
            dl->AddCircleFilled(p, 3.6f, aspectColor(k), 12);
        }, lab);
    }
    item([&](ImVec2 p) { dl->AddRectFilled(ImVec2(p.x - 14, p.y - 6), ImVec2(p.x + 14, p.y + 6), IM_COL32(143, 181, 128, 255), 3.f); }, "las");
    item([&](ImVec2 p) { dl->AddLine(ImVec2(p.x - 14, p.y), ImVec2(p.x + 14, p.y), IM_COL32(128, 178, 224, 255), 5.f); }, "rzeka Muchawka");
    item([&](ImVec2 p) {
        dl->AddLine(ImVec2(p.x - 14, p.y), ImVec2(p.x + 14, p.y), IM_COL32(140, 140, 140, 255), 6.f);
        dl->AddLine(ImVec2(p.x - 13, p.y), ImVec2(p.x + 13, p.y), IM_COL32(255, 250, 230, 255), 3.5f);
    }, "droga, przejazd");
    item([&](ImVec2 p) { dl->AddRectFilled(ImVec2(p.x - 10, p.y - 7), ImVec2(p.x + 10, p.y + 7), IM_COL32(150, 146, 142, 255), 2.f); }, "zabudowa");
    // stan pociagu
    {
        ImVec2 ia(b.x - 250.f, a.y + 342.f), ib(b.x - 14.f, a.y + 470.f);
        dl->AddRectFilled(ia, ib, IM_COL32(16, 20, 24, 225), 10.f);
        char buf[128];
        float yy = ia.y + 10;
        text(dl, 1, 15.f, ImVec2(ia.x + 14, yy), IM_COL32(255, 255, 255, 255), "Pociąg");
        yy += 24;
        std::snprintf(buf, sizeof(buf), "położenie: km %.3f", front / 1000.f);
        text(dl, 0, 14.f, ImVec2(ia.x + 14, yy), IM_COL32(225, 225, 225, 255), buf);
        yy += 21;
        std::snprintf(buf, sizeof(buf), "prędkość dozwolona: %d km/h", int(vmax));
        text(dl, 0, 14.f, ImVec2(ia.x + 14, yy), IM_COL32(225, 225, 225, 255), buf);
        yy += 21;
        if (ns >= 0) {
            const Signal& g = T.sig[size_t(ns)];
            std::snprintf(buf, sizeof(buf), "semafor %s: %s (%.2f km)", g.plate.c_str(), aspectName(g.aspect), distanceAlong(front, g.s) / 1000.f);
            text(dl, 0, 14.f, ImVec2(ia.x + 14, yy), aspectColor(g.aspect), buf);
            yy += 21;
        }
        if (nst >= 0) {
            const Station& st = T.st[size_t(nst)];
            std::snprintf(buf, sizeof(buf), "%s (%.2f km)", st.name.c_str(), std::max(0.f, distanceAlong(front, st.stopS)) / 1000.f);
            text(dl, 0, 14.f, ImVec2(ia.x + 14, yy), IM_COL32(150, 190, 255, 255), buf);
        }
    }
    // podzialka 1 km
    {
        float L = 1000.f * sc;
        ImVec2 p(a.x + 24.f, b.y - 30.f);
        dl->AddRectFilled(ImVec2(p.x - 8, p.y - 22), ImVec2(p.x + L + 30, p.y + 14), IM_COL32(255, 255, 255, 200), 6.f);
        dl->AddRectFilled(ImVec2(p.x, p.y), ImVec2(p.x + L * 0.5f, p.y + 6), IM_COL32(30, 30, 30, 255));
        dl->AddRectFilled(ImVec2(p.x + L * 0.5f, p.y), ImVec2(p.x + L, p.y + 6), IM_COL32(255, 255, 255, 255));
        dl->AddRect(ImVec2(p.x, p.y), ImVec2(p.x + L, p.y + 6), IM_COL32(30, 30, 30, 255));
        text(dl, 0, 13.f, ImVec2(p.x - 2, p.y - 19), IM_COL32(30, 30, 30, 255), "0", false);
        text(dl, 0, 13.f, ImVec2(p.x + L * 0.5f - 12, p.y - 19), IM_COL32(30, 30, 30, 255), "500 m", false);
        text(dl, 0, 13.f, ImVec2(p.x + L - 10, p.y - 19), IM_COL32(30, 30, 30, 255), "1 km", false);
    }
    // kompas
    {
        ImVec2 cn(b.x - 290.f, a.y + 40.f);
        dl->AddCircleFilled(cn, 18.f, IM_COL32(255, 255, 255, 230), 24);
        dl->AddCircle(cn, 18.f, IM_COL32(30, 30, 30, 200), 24, 1.5f);
        dl->AddTriangleFilled(ImVec2(cn.x, cn.y - 14), ImVec2(cn.x - 6, cn.y + 2), ImVec2(cn.x + 6, cn.y + 2), IM_COL32(210, 40, 35, 255));
        dl->AddTriangleFilled(ImVec2(cn.x, cn.y + 14), ImVec2(cn.x - 6, cn.y + 2), ImVec2(cn.x + 6, cn.y + 2), IM_COL32(60, 60, 60, 255));
        text(dl, 1, 13.f, ImVec2(cn.x - 5, cn.y - 35), IM_COL32(30, 30, 30, 255), "N", false);
    }
}

}  // namespace world
