#include "game/menu.h"
#include "audio/audio.h"
#include "core/input.h"
#include "core/platform.h"
#include "ui/imgui_layer.h"

#include <imgui.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// Menu "Mazovian Railway": malo tekstu, scena 3D w tle, jeden jezyk wizualny dla wszystkich ekranow
// (lista po lewej, wiersze "etykieta  <  wartosc  >", zielony akcent tylko dla fokusu i glownej akcji).
namespace game {

namespace {
int g_capAction = -1, g_capSlot = 0;
const char* kBindFile = "er75_klawisze.cfg";

constexpr ImU32 kAccent = IM_COL32(70, 168, 60, 255);
constexpr ImU32 kAccentHi = IM_COL32(98, 198, 84, 255);
constexpr ImU32 kWhite = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kSoft = IM_COL32(255, 255, 255, 165);
constexpr ImU32 kFaint = IM_COL32(255, 255, 255, 95);
constexpr ImU32 kShade = IM_COL32(6, 9, 12, 255);

int g_page = 0;  // 0 = menu glowne, 1 = nowa jazda
bool g_cfgTut = false;
int g_sel = 0;   // fokus: menu glowne
int g_row = 0;   // fokus: nowa jazda
int g_tab = 0;   // zakladka ustawien
int g_setHover = -1;
bool g_fullscreen = false;
float g_anim[32] = {};

ImU32 alpha(ImU32 c, float a) {
    return (c & 0x00FFFFFFu) | (ImU32(std::clamp(a, 0.f, 1.f) * float((c >> 24) & 0xFFu)) << 24);
}
ImVec2 tsize(int f, float sz, const char* t) { return ui::font(f)->CalcTextSizeA(sz, FLT_MAX, 0.f, t); }
// tekst z delikatnym cieniem - czytelny na jasnym niebie
void textS(ImDrawList* dl, int f, float sz, ImVec2 p, ImU32 col, const char* t) {
    dl->AddText(ui::font(f), sz, ImVec2(p.x + 1.f, p.y + 1.5f), IM_COL32(0, 0, 0, int(120.f * float((col >> 24) & 0xFFu) / 255.f)), t);
    dl->AddText(ui::font(f), sz, p, col, t);
}
float anim(int id, bool on, float dt) {
    float& a = g_anim[id & 31];
    a += ((on ? 1.f : 0.f) - a) * std::min(1.f, dt * 12.f);
    return a;
}
void chevron(ImDrawList* dl, ImVec2 c, float s, int dir, ImU32 col) {
    ImVec2 p[3] = {ImVec2(c.x - dir * s * 0.5f, c.y - s), ImVec2(c.x + dir * s * 0.5f, c.y), ImVec2(c.x - dir * s * 0.5f, c.y + s)};
    dl->AddPolyline(p, 3, col, 0, 2.f);
}
// przyciemnienie od lewej (miekkie, dwustopniowe) - pod lista
void leftShade(ImDrawList* dl, float w, float H, float a) {
    float m = w * 0.5f;
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(m, H), alpha(kShade, a), alpha(kShade, a * 0.7f), alpha(kShade, a * 0.7f), alpha(kShade, a));
    dl->AddRectFilledMultiColor(ImVec2(m, 0), ImVec2(w, H), alpha(kShade, a * 0.7f), alpha(kShade, 0.f), alpha(kShade, 0.f), alpha(kShade, a * 0.7f));
}
void vShade(ImDrawList* dl, float y0, float y1, float W, float aTop, float aBot) {
    dl->AddRectFilledMultiColor(ImVec2(0, y0), ImVec2(W, y1), alpha(kShade, aTop), alpha(kShade, aTop), alpha(kShade, aBot), alpha(kShade, aBot));
}

// Znak: dwie szyny zbiegajace sie w perspektywie + podklady.
void drawLogoMark(ImDrawList* dl, ImVec2 p, float s) {
    dl->AddRectFilled(p, ImVec2(p.x + s, p.y + s), kAccent, s * 0.2f);
    ImVec2 b1(p.x + s * 0.24f, p.y + s * 0.82f), b2(p.x + s * 0.76f, p.y + s * 0.82f), t(p.x + s * 0.5f, p.y + s * 0.2f);
    const float ks[3] = {0.12f, 0.38f, 0.6f};
    for (float k : ks) {
        float yy = b1.y + (t.y - b1.y) * k, xl = b1.x + (t.x - b1.x) * k, xr = b2.x + (t.x - b2.x) * k, e = (xr - xl) * 0.2f;
        dl->AddLine(ImVec2(xl - e, yy), ImVec2(xr + e, yy), IM_COL32(10, 30, 10, 200), 2.f);
    }
    dl->AddLine(b1, t, kWhite, 2.4f);
    dl->AddLine(b2, t, kWhite, 2.4f);
}
void drawLogo(ImDrawList* dl, float x, float y) {
    drawLogoMark(dl, ImVec2(x, y), 38.f);
    textS(dl, 2, 24.f, ImVec2(x + 52.f, y + 3.f), kWhite, "MAZOVIAN");
    float w = tsize(2, 24.f, "MAZOVIAN ").x;
    textS(dl, 2, 24.f, ImVec2(x + 52.f + w, y + 3.f), kSoft, "RAILWAY");
}

// Naglowek podstrony: "<  TYTUL" (klikniecie = wstecz).
bool backTitle(ImDrawList* dl, float x, float y, const char* title) {
    ImVec2 ts = tsize(2, 30.f, title);
    ImGui::SetCursorScreenPos(ImVec2(x - 10.f, y - 6.f));
    bool clicked = ImGui::InvisibleButton("##back", ImVec2(ts.x + 54.f, ts.y + 12.f));
    bool hov = ImGui::IsItemHovered();
    chevron(dl, ImVec2(x + 6.f, y + ts.y * 0.5f), 8.f, -1, hov ? kWhite : kSoft);
    textS(dl, 2, 30.f, ImVec2(x + 30.f, y), kWhite, title);
    return clicked;
}

// Pozycja menu glownego: duzy napis, pasek akcentu przy fokusie.
bool bigItem(ImDrawList* dl, ImVec2 p, float w, const char* label, bool focus, int id, float dt, bool& hovered) {
    const float h = 52.f;
    ImGui::SetCursorScreenPos(p);
    ImGui::PushID(id);
    bool clicked = ImGui::InvisibleButton("##i", ImVec2(w, h));
    hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    float a = anim(id, focus, dt);
    if (a > 0.01f) dl->AddRectFilled(ImVec2(p.x, p.y + 13.f), ImVec2(p.x + 3.f, p.y + h - 13.f), alpha(kAccent, a));
    ImU32 col = alpha(kWhite, 0.55f + 0.45f * a);
    textS(dl, 2, 30.f, ImVec2(p.x + 20.f + 8.f * a, p.y + (h - 41.f) * 0.5f), col, label);
    return clicked;
}

// Wiersz "ETYKIETA      <  wartosc  >". state: 0 = zablokowany, 1 = jedna opcja, 2 = wybor. Zwraca -1/0/+1.
int selector(ImDrawList* dl, ImVec2 p, float w, const char* label, const char* value, bool focus, int state, int id, float dt,
             bool& hovered) {
    const float h = 54.f, vw = 300.f, aw = 46.f;
    const float zx = p.x + w - vw;
    int d = 0;
    ImGui::PushID(id);
    ImGui::SetCursorScreenPos(p);
    ImGui::InvisibleButton("##r", ImVec2(w - vw, h));
    hovered = ImGui::IsItemHovered();
    ImGui::SetCursorScreenPos(ImVec2(zx, p.y));
    if (ImGui::InvisibleButton("##l", ImVec2(aw, h))) d = -1;
    bool hl = ImGui::IsItemHovered();
    ImGui::SetCursorScreenPos(ImVec2(zx + aw, p.y));
    if (ImGui::InvisibleButton("##v", ImVec2(vw - 2.f * aw, h))) d = 1;
    bool hv = ImGui::IsItemHovered();
    ImGui::SetCursorScreenPos(ImVec2(p.x + w - aw, p.y));
    if (ImGui::InvisibleButton("##n", ImVec2(aw, h))) d = 1;
    bool hn = ImGui::IsItemHovered();
    ImGui::PopID();
    hovered = hovered || hl || hv || hn;
    if (state < 2) d = 0;
    float a = anim(id, focus, dt);
    if (a > 0.01f) {
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(255, 255, 255, int(18.f * a)));
        dl->AddRectFilled(p, ImVec2(p.x + 3.f, p.y + h), alpha(kAccent, a));
    }
    dl->AddLine(ImVec2(p.x, p.y + h - 0.5f), ImVec2(p.x + w, p.y + h - 0.5f), IM_COL32(255, 255, 255, 20));
    ImVec2 ls = tsize(1, 14.f, label);
    textS(dl, 1, 14.f, ImVec2(p.x + 20.f, p.y + (h - ls.y) * 0.5f), state == 0 ? alpha(kFaint, 0.7f) : alpha(kSoft, 0.75f + 0.25f * a), label);
    ImVec2 vs = tsize(1, 17.f, value);
    textS(dl, 1, 17.f, ImVec2(zx + (vw - vs.x) * 0.5f, p.y + (h - vs.y) * 0.5f), state == 0 ? kFaint : kWhite, value);
    if (state > 0) {
        ImU32 cc = state == 1 ? alpha(kFaint, 0.5f) : focus ? kSoft : kFaint;
        chevron(dl, ImVec2(zx + aw * 0.5f, p.y + h * 0.5f), 5.f, -1, state == 2 && hl ? kWhite : cc);
        chevron(dl, ImVec2(p.x + w - aw * 0.5f, p.y + h * 0.5f), 5.f, 1, state == 2 && hn ? kWhite : cc);
    }
    return d;
}

// Wiersz z suwakiem (glosnosc, czulosc).
bool sliderRow(ImDrawList* dl, ImVec2 p, float w, const char* label, float* v, float mn, float mx, const char* valText, int id,
               float dt, bool& hovered) {
    const float h = 54.f, tx0 = p.x + w - 300.f + 18.f, tx1 = p.x + w - 84.f;
    bool changed = false;
    ImGui::PushID(id);
    ImGui::SetCursorScreenPos(p);
    ImGui::InvisibleButton("##r", ImVec2(tx0 - 10.f - p.x, h));
    hovered = ImGui::IsItemHovered();
    ImGui::SetCursorScreenPos(ImVec2(tx0 - 10.f, p.y));
    ImGui::InvisibleButton("##s", ImVec2(tx1 - tx0 + 20.f, h));
    hovered = hovered || ImGui::IsItemHovered();
    if (ImGui::IsItemActive()) {
        float t = std::clamp((ImGui::GetIO().MousePos.x - tx0) / (tx1 - tx0), 0.f, 1.f);
        *v = mn + t * (mx - mn);
        changed = true;
    }
    ImGui::PopID();
    float a = anim(id, hovered, dt);
    if (a > 0.01f) {
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(255, 255, 255, int(18.f * a)));
        dl->AddRectFilled(p, ImVec2(p.x + 3.f, p.y + h), alpha(kAccent, a));
    }
    dl->AddLine(ImVec2(p.x, p.y + h - 0.5f), ImVec2(p.x + w, p.y + h - 0.5f), IM_COL32(255, 255, 255, 20));
    ImVec2 ls = tsize(1, 14.f, label);
    textS(dl, 1, 14.f, ImVec2(p.x + 20.f, p.y + (h - ls.y) * 0.5f), alpha(kSoft, 0.75f + 0.25f * a), label);
    float t = std::clamp((*v - mn) / (mx - mn), 0.f, 1.f), cy = p.y + h * 0.5f, kx = tx0 + t * (tx1 - tx0);
    dl->AddRectFilled(ImVec2(tx0, cy - 2.f), ImVec2(tx1, cy + 2.f), IM_COL32(255, 255, 255, 40), 2.f);
    dl->AddRectFilled(ImVec2(tx0, cy - 2.f), ImVec2(kx, cy + 2.f), kAccent, 2.f);
    dl->AddCircleFilled(ImVec2(kx, cy), 7.f + 1.5f * a, kWhite);
    ImVec2 vs = tsize(1, 16.f, valText);
    textS(dl, 1, 16.f, ImVec2(p.x + w - 20.f - vs.x, p.y + (h - vs.y) * 0.5f), kWhite, valText);
    return changed;
}

// Glowny przycisk akcji (zielony).
bool primaryButton(ImDrawList* dl, ImVec2 p, ImVec2 sz, const char* label, float dt) {
    ImGui::SetCursorScreenPos(p);
    bool clicked = ImGui::InvisibleButton("##go", sz);
    float a = anim(31, ImGui::IsItemHovered(), dt);
    dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), a > 0.5f ? kAccentHi : kAccent, 4.f);
    ImVec2 ts = tsize(2, 21.f, label);
    float ax = p.x + sz.x - 34.f + 4.f * a;
    dl->AddText(ui::font(2), 21.f, ImVec2(p.x + 28.f, p.y + (sz.y - ts.y) * 0.5f), IM_COL32(8, 18, 8, 255), label);
    chevron(dl, ImVec2(ax, p.y + sz.y * 0.5f), 6.f, 1, IM_COL32(8, 18, 8, 255));
    return clicked;
}

// Schemat trasy (bez opisow): petla, perony, pulsujacy punkt startu.
void drawRouteOverview(Context& c, ImDrawList* dl, ImVec2 o, ImVec2 sz) {
    const world::Track& tr = c.world.track();
    const float L = tr.length();
    const int N = 360;
    std::vector<ImVec2> pts(N + 1);
    float mnx = 1e9f, mxx = -1e9f, mnz = 1e9f, mxz = -1e9f;
    for (int i = 0; i <= N; ++i) {
        glm::vec3 q = tr.sample(L * float(i) / N).pos;
        pts[size_t(i)] = ImVec2(q.x, q.z);
        mnx = std::min(mnx, q.x), mxx = std::max(mxx, q.x), mnz = std::min(mnz, q.z), mxz = std::max(mxz, q.z);
    }
    const float sc = std::min(sz.x / std::max(mxx - mnx, 1.f), sz.y / std::max(mxz - mnz, 1.f));
    const float ox = o.x + (sz.x - (mxx - mnx) * sc) * 0.5f, oy = o.y + (sz.y - (mxz - mnz) * sc) * 0.5f;
    auto map = [&](float s) {
        glm::vec3 q = tr.sample(s).pos;
        return ImVec2(ox + (q.x - mnx) * sc, oy + (q.z - mnz) * sc);
    };
    for (auto& q : pts) q = ImVec2(ox + (q.x - mnx) * sc, oy + (q.y - mnz) * sc);
    const int depotN = std::max(1, int(float(N) * tr.loopStartS() / L));
    dl->AddPolyline(pts.data(), depotN + 1, IM_COL32(255, 255, 255, 70), 0, 2.f);
    dl->AddPolyline(pts.data() + depotN, N - depotN + 1, IM_COL32(255, 255, 255, 150), 0, 2.f);
    for (const auto& s : tr.stations()) {
        ImVec2 q[12];
        for (int i = 0; i < 12; ++i) q[i] = map(s.sStart + (s.sEnd - s.sStart) * float(i) / 11.f);
        dl->AddPolyline(q, 12, IM_COL32(255, 255, 255, 230), 0, 5.f);
    }
    ImVec2 hp = map(float(c.dyn.sA));
    float pulse = 0.5f + 0.5f * std::sin(float(ImGui::GetTime()) * 4.f);
    dl->AddCircle(hp, 6.f + 6.f * pulse, alpha(kAccent, 1.f - pulse), 0, 2.f);
    dl->AddCircleFilled(hp, 5.f, kAccent);
}

// ---------------------------------------------------------------------------
// Ekran "Nowa jazda": lista wyborow po lewej, podglad 3D skladu na reszcie ekranu.
struct Preset {
    const char* name;
    float v;
};
const Preset kTimes[] = {{"Świt", 5.5f}, {"Ranek", 8.f}, {"Południe", 13.f}, {"Popołudnie", 16.5f}, {"Zmierzch", 19.6f}, {"Noc", 22.5f}};
const Preset kWeather[] = {{"Pogodnie", 0.08f}, {"Zachmurzenie", 0.45f}, {"Pochmurno", 0.9f}};
const Preset kLoad[] = {{"Pusto", 0.f}, {"Mało", 0.15f}, {"Średnio", 0.5f}, {"Tłok", 1.f}};
template <size_t N>
int nearest(const Preset (&p)[N], float v) {
    int best = 0;
    for (size_t i = 1; i < N; ++i)
        if (std::abs(p[i].v - v) < std::abs(p[size_t(best)].v - v)) best = int(i);
    return best;
}
template <size_t N>
int step(const Preset (&)[N], int i, int d) {
    return (i + d + int(N)) % int(N);
}

MenuResult drawConfig(Context& c) {
    ImGuiIO& io = ImGui::GetIO();
    const float W = io.DisplaySize.x, H = io.DisplaySize.y, dt = io.DeltaTime;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float x = std::max(48.f, W * 0.045f);
    const float listW = std::min(600.f, W - 2.f * x);
    leftShade(dl, std::max(listW + x + 260.f, W * 0.5f), H, 0.86f);
    vShade(dl, H - 150.f, H, W, 0.f, 0.6f);

    const ImGuiWindowFlags wf = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                                ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(x + listW + 20.f, H));
    ImGui::Begin("##cfgL", nullptr, wf);
    bool back = backTitle(dl, x, 52.f, g_cfgTut ? "PORADNIK" : "NOWA JAZDA");

    const auto& st = c.world.track().stations();
    const int nPts = int(st.size()) + 1;
    const char* startName = c.start.point == 0 || c.start.point >= nPts ? "Zajezdnia" : st[size_t(c.start.point - 1)].name.c_str();
    int ti = nearest(kTimes, c.settings.timeOfDay);
    int wi = c.settings.clouds < 0.f ? 1 : nearest(kWeather, c.settings.clouds);
    int li = nearest(kLoad, c.settings.load);
    const bool lock = g_cfgTut;
    struct Row {
        const char* label;
        const char* value;
        int state;
    };
    const bool loco = sim::vehicleSpec(c.start.vehicle).loco;
    static char wagBuf[40];
    {
        const int n = c.start.coaches;
        if (!loco) std::snprintf(wagBuf, sizeof(wagBuf), "—");
        else if (n == 0) std::snprintf(wagBuf, sizeof(wagBuf), "Brak (luzem)");
        else std::snprintf(wagBuf, sizeof(wagBuf), "%d %s PKP IC", n, n == 1 ? "wagon" : n < 5 ? "wagony" : "wagonów");
    }
    const Row rows[] = {
        {"SCENERIA", "Tor próbny Siedlce", 1},
        {"POJAZD", sim::vehicleSpec(c.start.vehicle).name, lock ? 0 : 2},
        {"WAGONY", wagBuf, (lock || !loco) ? 0 : 2},
        {"START", startName, lock ? 0 : 2},
        {"STAN", c.start.ready ? "Gotowy do jazdy" : "Zimny", lock ? 0 : 2},
        {"PORA DNIA", kTimes[ti].name, 2},
        {"POGODA", kWeather[wi].name, 2},
        {"PASAŻEROWIE", (loco && c.start.coaches == 0) ? "—" : kLoad[li].name, (loco && c.start.coaches == 0) ? 0 : 2},
    };
    const int nRows = int(sizeof(rows) / sizeof(rows[0]));
    const bool keys = !c.showHelp;
    if (keys && core::keyPressed(core::Key::Down)) g_row = (g_row + 1) % nRows;
    if (keys && core::keyPressed(core::Key::Up)) g_row = (g_row + nRows - 1) % nRows;
    g_row = std::clamp(g_row, 0, nRows - 1);
    int kd = 0;
    if (keys && core::keyPressed(core::Key::Left)) kd = -1;
    if (keys && core::keyPressed(core::Key::Right)) kd = 1;

    float y = std::max(150.f, H * 0.5f - float(nRows) * 54.f * 0.5f);
    for (int i = 0; i < nRows; ++i) {
        bool hov = false;
        int d = selector(dl, ImVec2(x - 20.f, y), listW, rows[i].label, rows[i].value, g_row == i, rows[i].state, 8 + i, dt, hov);
        if (hov) g_row = i;
        if (g_row == i && kd != 0 && rows[i].state == 2) d = kd;
        if (d != 0) {
            switch (i) {
                case 1: c.start.vehicle = (c.start.vehicle + d + sim::kVehicleCount) % sim::kVehicleCount; break;
                case 2: c.start.coaches = (c.start.coaches + d + sim::kMaxCoaches + 1) % (sim::kMaxCoaches + 1); break;
                case 3: c.start.point = (c.start.point + d + nPts) % nPts; break;
                case 4: c.start.ready = !c.start.ready; break;
                case 5:
                    c.settings.timeOfDay = kTimes[step(kTimes, ti, d)].v;
                    c.world.setTimeOfDay(c.settings.timeOfDay);
                    break;
                case 6: c.settings.clouds = kWeather[step(kWeather, wi, d)].v; break;
                case 7:
                    c.settings.load = kLoad[step(kLoad, li, d)].v;
                    c.dyn.loadFrac = c.settings.load;
                    break;
                default: break;
            }
        }
        y += 54.f;
    }
    ImGui::End();

    // schemat trasy (prawy gorny rog)
    {
        const ImVec2 ms(220.f, 150.f), mp(W - x - ms.x, 44.f);
        dl->AddRectFilled(mp, ImVec2(mp.x + ms.x, mp.y + ms.y), IM_COL32(6, 9, 12, 150), 8.f);
        drawRouteOverview(c, dl, ImVec2(mp.x + 18.f, mp.y + 18.f), ImVec2(ms.x - 36.f, ms.y - 36.f));
    }

    // glowna akcja
    const char* go = g_cfgTut ? "ROZPOCZNIJ PORADNIK" : "ROZPOCZNIJ JAZDĘ";
    ImVec2 gs(tsize(2, 21.f, go).x + 96.f, 58.f), gp(W - x - gs.x, H - 58.f - 48.f);
    ImGui::SetNextWindowPos(gp);
    ImGui::SetNextWindowSize(gs);
    ImGui::Begin("##cfgGo", nullptr, wf | ImGuiWindowFlags_NoScrollbar);
    bool start = primaryButton(dl, gp, gs, go, dt);
    ImGui::End();

    MenuResult res = MenuResult::None;
    if (back || (keys && core::keyPressed(core::Key::Escape))) {
        g_page = 0;
        c.cam.preview = false;
    } else if (start || (keys && (core::keyPressed(core::Key::Enter) || core::keyPressed(core::Key::KPEnter)))) {
        g_page = 0;
        c.cam.preview = false;
        res = g_cfgTut ? MenuResult::Tutorial : MenuResult::FreeDrive;
    }
    return res;
}
}  // namespace

bool settingsCapturing() { return g_capAction >= 0; }

void menuOpenConfig(Context& c, bool tutorial) {
    g_page = 1;
    g_cfgTut = tutorial;
    g_row = tutorial ? 5 : 3;
    if (tutorial) c.start.point = 0, c.start.ready = false, c.start.vehicle = 0;
    c.cam.preview = true;
}

MenuResult drawMenu(Context& c, bool paused) {
    if (c.showSettings) return MenuResult::None;  // ustawienia zaslaniaja menu
    if (!paused && g_page == 1) return drawConfig(c);
    ImGuiIO& io = ImGui::GetIO();
    const float W = io.DisplaySize.x, H = io.DisplaySize.y, dt = io.DeltaTime;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (paused) dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 120));
    leftShade(dl, std::max(640.f, W * 0.46f), H, paused ? 0.9f : 0.8f);
    vShade(dl, 0.f, 140.f, W, 0.45f, 0.f);
    const float x = std::max(48.f, W * 0.045f);
    drawLogo(dl, x, 48.f);

    struct Item {
        const char* label;
        MenuResult res;
        int kind;  // 0 = wynik, 1 = ustawienia, 2 = nowa jazda, 3 = poradnik
    };
    std::vector<Item> items;
    if (paused) {
        items = {{"KONTYNUUJ", MenuResult::Resume, 0}, {"USTAWIENIA", MenuResult::None, 1}, {"MENU GŁÓWNE", MenuResult::MainMenu, 0},
                 {"WYJŚCIE", MenuResult::Quit, 0}};
    } else {
        items = {{"NOWA JAZDA", MenuResult::None, 2}, {"PORADNIK", MenuResult::None, 3}, {"USTAWIENIA", MenuResult::None, 1},
                 {"WYJŚCIE", MenuResult::Quit, 0}};
    }
    const int n = int(items.size());
    g_sel = std::clamp(g_sel, 0, n - 1);
    const bool keys = !c.showHelp;
    if (keys && core::keyPressed(core::Key::Down)) g_sel = (g_sel + 1) % n;
    if (keys && core::keyPressed(core::Key::Up)) g_sel = (g_sel + n - 1) % n;
    const bool enter = keys && (core::keyPressed(core::Key::Enter) || core::keyPressed(core::Key::KPEnter));

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoMove);
    MenuResult res = MenuResult::None;
    float y = std::max(220.f, H * 0.5f - float(n) * 56.f * 0.5f + 30.f);
    for (int i = 0; i < n; ++i) {
        bool hov = false;
        bool clicked = bigItem(dl, ImVec2(x - 20.f, y), 420.f, items[size_t(i)].label, g_sel == i, i, dt, hov);
        if (hov) g_sel = i;
        if (clicked || (enter && g_sel == i)) {
            switch (items[size_t(i)].kind) {
                case 1: c.showSettings = true; break;
                case 2: menuOpenConfig(c, false); break;
                case 3: menuOpenConfig(c, true); break;
                default: res = items[size_t(i)].res; break;
            }
        }
        y += 56.f;
    }
    ImGui::End();
    textS(dl, 0, 13.f, ImVec2(x, H - 42.f), kFaint, paused ? "PAUZA" : "v0.3");
    return res;
}

// ---------------------------------------------------------------------------
// Ustawienia: pelny ekran, trzy zakladki, te same wiersze co "Nowa jazda".
void drawSettings(Context& c) {
    ImGuiIO& io = ImGui::GetIO();
    const float W = io.DisplaySize.x, H = io.DisplaySize.y, dt = io.DeltaTime;
    (void)W;
    const float x = std::max(48.f, W * 0.045f);
    const float cw = std::min(760.f, W - 2.f * x);
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.024f, 0.035f, 0.047f, 0.9f));
    ImGui::Begin("##ustawienia", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                              ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (backTitle(dl, x, 52.f, "USTAWIENIA") && g_capAction < 0) c.showSettings = false;

    // zakladki
    const char* tabs[3] = {"GRAFIKA", "DŹWIĘK", "STEROWANIE"};
    float tx = x, ty = 122.f;
    for (int i = 0; i < 3; ++i) {
        ImVec2 ts = tsize(1, 15.f, tabs[i]);
        ImGui::SetCursorScreenPos(ImVec2(tx, ty - 6.f));
        ImGui::PushID(100 + i);
        if (ImGui::InvisibleButton("##t", ImVec2(ts.x, ts.y + 16.f))) g_tab = i;
        bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        textS(dl, 1, 15.f, ImVec2(tx, ty), g_tab == i ? kWhite : hov ? kSoft : kFaint, tabs[i]);
        if (g_tab == i) dl->AddRectFilled(ImVec2(tx, ty + ts.y + 6.f), ImVec2(tx + ts.x, ty + ts.y + 9.f), kAccent);
        tx += ts.x + 40.f;
    }
    dl->AddLine(ImVec2(x, ty + 40.f), ImVec2(x + cw, ty + 40.f), IM_COL32(255, 255, 255, 25));

    float y = ty + 64.f;
    const float rx = x - 20.f, rw = cw + 20.f;
    int hoverNow = -1;
    bool h = false;
    if (g_tab == 0) {
        const char* q[] = {"Niska", "Średnia", "Wysoka", "Ultra"};
        int qi = std::clamp(int(c.settings.quality), 0, 3);
        int d = selector(dl, ImVec2(rx, y), rw, "JAKOŚĆ GRAFIKI", q[qi], g_setHover == 20, 2, 20, dt, h);
        if (h) hoverNow = 20;
        if (d != 0) {
            c.settings.quality = gfx::Quality((qi + d + 4) % 4);
            c.renderer->setQuality(c.settings.quality);
        }
        y += 54.f;
        d = selector(dl, ImVec2(rx, y), rw, "SYNCHRONIZACJA PIONOWA", c.settings.vsync ? "Włączona" : "Wyłączona", g_setHover == 21, 2, 21, dt, h);
        if (h) hoverNow = 21;
        if (d != 0) {
            c.settings.vsync = !c.settings.vsync;
            core::platformSetVsync(c.settings.vsync);
        }
        y += 54.f;
        d = selector(dl, ImVec2(rx, y), rw, "TRYB WYŚWIETLANIA", g_fullscreen ? "Pełny ekran" : "Okno", g_setHover == 22, 2, 22, dt, h);
        if (h) hoverNow = 22;
        if (d != 0) {
            g_fullscreen = !g_fullscreen;
            core::platformToggleFullscreen();
        }
        y += 54.f;
        d = selector(dl, ImVec2(rx, y), rw, "MINIMAPA", c.settings.minimap ? "Włączona" : "Wyłączona", g_setHover == 23, 2, 23, dt, h);
        if (h) hoverNow = 23;
        if (d != 0) c.settings.minimap = !c.settings.minimap;
    } else if (g_tab == 1) {
        struct S {
            const char* label;
            float* v;
        };
        const S s[] = {{"GŁOŚNOŚĆ", &c.settings.volume}, {"EFEKTY", &c.settings.volFx}, {"OTOCZENIE", &c.settings.volEnv}};
        for (int i = 0; i < 3; ++i) {
            char buf[16];
            std::snprintf(buf, sizeof buf, "%d%%", int(std::lround(*s[i].v * 100.f)));
            sliderRow(dl, ImVec2(rx, y), rw, s[i].label, s[i].v, 0.f, 1.f, buf, 24 + i, dt, h);
            y += 54.f;
        }
        if (!audio::active()) textS(dl, 0, 14.f, ImVec2(x, y + 16.f), kFaint, "Brak urządzenia audio");
    } else {
        char buf[16];
        std::snprintf(buf, sizeof buf, "%.1f", double(c.settings.mouseSens));
        sliderRow(dl, ImVec2(rx, y), rw, "CZUŁOŚĆ MYSZY", &c.settings.mouseSens, 0.3f, 3.f, buf, 27, dt, h);
        y += 70.f;
        if (g_capAction >= 0) {
            if (core::keyPressed(core::Key::Escape)) g_capAction = -1;
            else if (captureBinding(Action(g_capAction), g_capSlot)) {
                saveBindings(kBindFile);
                g_capAction = -1;
            }
        }
        // lista klawiszy
        ImGui::SetCursorScreenPos(ImVec2(x - 20.f, y));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1, 1, 1, 0.06f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.14f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.27f, 0.66f, 0.24f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_TableRowBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, ImVec4(1, 1, 1, 0.025f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.f, 6.f));
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(12.f, 4.f));
        ImGui::BeginChild("##klawisze", ImVec2(rw, std::max(160.f, H - y - 110.f)));
        if (ImGui::BeginTable("##kt", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("a", ImGuiTableColumnFlags_WidthStretch, 2.4f);
            ImGui::TableSetupColumn("k1", ImGuiTableColumnFlags_WidthStretch, 1.f);
            ImGui::TableSetupColumn("k2", ImGuiTableColumnFlags_WidthStretch, 1.f);
            for (int a = 0; a < kActionCount; ++a) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 0.72f));
                ImGui::TextUnformatted(actionInfo(Action(a)).name);
                ImGui::PopStyleColor();
                for (int sl = 0; sl < 2; ++sl) {
                    ImGui::TableSetColumnIndex(1 + sl);
                    ImGui::PushID(a * 2 + sl);
                    bool cap = g_capAction == a && g_capSlot == sl;
                    std::string lab = cap ? "naciśnij klawisz" : comboName(binding(Action(a), sl));
                    if (lab.empty()) lab = "–";
                    if (cap) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.27f, 0.66f, 0.24f, 1.f));
                    if (ImGui::Button(lab.c_str(), ImVec2(-1, 0))) {
                        g_capAction = a;
                        g_capSlot = sl;
                    }
                    if (cap) ImGui::PopStyleColor();
                    ImGui::PopID();
                }
            }
            ImGui::EndTable();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(7);
        // przywrocenie domyslnych
        const char* rs = "PRZYWRÓĆ DOMYŚLNE";
        ImVec2 rsz = tsize(1, 14.f, rs);
        ImVec2 rp(x, H - 70.f);
        ImGui::SetCursorScreenPos(ImVec2(rp.x - 6.f, rp.y - 6.f));
        if (ImGui::InvisibleButton("##rst", ImVec2(rsz.x + 12.f, rsz.y + 12.f))) {
            resetBindings();
            saveBindings(kBindFile);
        }
        textS(dl, 1, 14.f, rp, ImGui::IsItemHovered() ? kWhite : kFaint, rs);
    }
    g_setHover = hoverNow;
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    if (!c.showSettings) g_capAction = -1;
}

}  // namespace game
