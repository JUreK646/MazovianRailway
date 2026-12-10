#include "game/hud.h"
#include "game/tutorial.h"
#include "ui/imgui_layer.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace game::hud {

namespace {
constexpr float PI = 3.14159265f;
const ImU32 cBg = IM_COL32(10, 14, 18, 205);
const ImU32 cBorder = IM_COL32(255, 255, 255, 30);
const ImU32 cText = IM_COL32(235, 238, 240, 255);
const ImU32 cDim = IM_COL32(150, 160, 172, 255);
const ImU32 cYellow = IM_COL32(240, 192, 0, 255);
const ImU32 cGreen = IM_COL32(60, 200, 100, 255);
const ImU32 cRed = IM_COL32(235, 60, 50, 255);
const ImU32 cOrange = IM_COL32(245, 150, 30, 255);
const ImU32 cBlue = IM_COL32(70, 150, 240, 255);

ImU32 alpha(ImU32 c, float a) {
    int al = int(((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(a, 0.f, 1.f));
    return (c & ~IM_COL32_A_MASK) | (ImU32(al) << IM_COL32_A_SHIFT);
}
std::string fmt(const char* f, double a) {
    char b[128];
    std::snprintf(b, sizeof(b), f, a);
    return b;
}
void panel(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    dl->AddRectFilled(a, b, cBg, 10.f);
    dl->AddRect(a, b, cBorder, 10.f, 0, 1.f);
}
void text(ImDrawList* dl, int font, float size, ImVec2 p, ImU32 col, const std::string& s) {
    dl->AddText(ui::font(font), size, p, col, s.c_str());
}
float textW(int font, float size, const std::string& s) { return ui::font(font)->CalcTextSizeA(size, 1e9f, 0.f, s.c_str()).x; }
void textC(ImDrawList* dl, int font, float size, ImVec2 c, ImU32 col, const std::string& s) {
    text(dl, font, size, ImVec2(c.x - textW(font, size, s) * 0.5f, c.y), col, s);
}
void textR(ImDrawList* dl, int font, float size, ImVec2 p, ImU32 col, const std::string& s) {
    text(dl, font, size, ImVec2(p.x - textW(font, size, s), p.y), col, s);
}
void lamp(ImDrawList* dl, ImVec2 c, bool on, ImU32 col, const char* label) {
    if (on) {
        dl->AddCircleFilled(c, 11.f, alpha(col, 0.25f));
        dl->AddCircleFilled(c, 7.5f, col);
        dl->AddCircleFilled(ImVec2(c.x - 2, c.y - 2), 2.5f, IM_COL32(255, 255, 255, 140));
    } else {
        dl->AddCircleFilled(c, 7.5f, IM_COL32(40, 44, 50, 255));
    }
    dl->AddCircle(c, 7.5f, IM_COL32(0, 0, 0, 160), 0, 1.f);
    textC(dl, 1, 12.f, ImVec2(c.x, c.y + 11.f), on ? cText : cDim, label);
}
// pasek cisnienia/napiecia
void gaugeBar(ImDrawList* dl, float x, float y, float w, const char* label, float v, float vmax, const char* unit, ImU32 col,
              float mark = -1.f, float mark2 = -1.f) {
    text(dl, 1, 14.f, ImVec2(x, y), cDim, label);
    std::string val = fmt("%.1f", double(v)) + " " + unit;
    textR(dl, 3, 16.f, ImVec2(x + w, y - 1), cText, val);
    float by = y + 19.f, bh = 7.f;
    dl->AddRectFilled(ImVec2(x, by), ImVec2(x + w, by + bh), IM_COL32(255, 255, 255, 22), 3.f);
    float f = std::clamp(v / vmax, 0.f, 1.f);
    if (f > 0.f) dl->AddRectFilled(ImVec2(x, by), ImVec2(x + w * f, by + bh), col, 3.f);
    for (float m : {mark, mark2})
        if (m >= 0.f) {
            float mx = x + w * std::clamp(m / vmax, 0.f, 1.f);
            dl->AddLine(ImVec2(mx, by - 3), ImVec2(mx, by + bh + 3), IM_COL32(255, 255, 255, 200), 1.5f);
        }
}
const char* aspectName(int a) {
    switch (a) {
        case 0: return "S1 «Stój»";
        case 1: return "S2 wolna droga";
        case 2: return "S5 następny «Stój»";
        case 3: return "S10 40/60 km/h";
        case 4: return "S13 40/60, nast. «Stój»";
        case 5: return "Sz zastępczy";
        default: return "sygnał";
    }
}
ImU32 aspectColor(int a) { return a == 0 || a == 5 ? cRed : a == 1 || a == 3 ? cGreen : cOrange; }

void speedDial(ImDrawList* dl, Context& c, ImVec2 o, float t) {
    const float spd = c.speedKmh(), lim = c.route.limitKmh;
    ImVec2 ctr(o.x + 150.f, o.y + 132.f);
    const float R = 108.f;
    auto th = [](float v) { return 0.75f * PI + 1.5f * PI * std::clamp(v, 0.f, 168.f) / 160.f; };
    auto pt = [&](float a, float r) { return ImVec2(ctr.x + std::cos(a) * r, ctr.y + std::sin(a) * r); };
    dl->PathArcTo(ctr, R, th(0), th(160), 64);
    dl->PathStroke(IM_COL32(255, 255, 255, 30), 0, 10.f);
    if (lim < 160.f) {
        dl->PathArcTo(ctr, R, th(lim), th(160), 32);
        dl->PathStroke(IM_COL32(235, 60, 50, 150), 0, 10.f);
    }
    if (spd > 0.3f) {
        dl->PathArcTo(ctr, R, th(0), th(spd), 64);
        dl->PathStroke(spd > lim + 2.f ? cRed : cYellow, 0, 5.f);
    }
    for (int v = 0; v <= 160; v += 5) {
        bool major = v % 20 == 0;
        float a = th(float(v));
        dl->AddLine(pt(a, R - 10.f), pt(a, R - (major ? 22.f : 15.f)), major ? IM_COL32(230, 230, 230, 230) : IM_COL32(170, 170, 170, 140),
                    major ? 2.f : 1.f);
        if (major) {
            std::string s = std::to_string(v);
            ImVec2 p = pt(a, R - 36.f);
            textC(dl, 0, 14.f, ImVec2(p.x, p.y - 8.f), cDim, s);
        }
    }
    // marker ograniczenia
    ImVec2 lp = pt(th(lim), R + 8.f);
    dl->AddCircleFilled(lp, 4.f, cRed);
    // wskazowka
    float a = th(spd);
    dl->AddLine(ctr, pt(a, R - 14.f), cYellow, 3.f);
    dl->AddCircleFilled(ctr, 9.f, IM_COL32(30, 34, 40, 255));
    dl->AddCircle(ctr, 9.f, cYellow, 0, 2.f);
    char b[16];
    std::snprintf(b, sizeof(b), "%.0f", double(spd));
    textC(dl, 2, 44.f, ImVec2(ctr.x, ctr.y + 20.f), spd > lim + 2.f ? cRed : cText, b);
    textC(dl, 0, 14.f, ImVec2(ctr.x, ctr.y + 66.f), cDim, "km/h");
    // znak ograniczenia
    ImVec2 sc(o.x + 266.f, o.y + 214.f);
    dl->AddCircleFilled(sc, 23.f, IM_COL32(250, 250, 250, 255));
    dl->AddCircle(sc, 20.f, cRed, 0, 5.f);
    std::snprintf(b, sizeof(b), "%.0f", double(lim));
    textC(dl, 1, 19.f, ImVec2(sc.x, sc.y - 11.f), IM_COL32(15, 15, 15, 255), b);
    // przyspieszenie
    float aF = c.dyn.accel * (c.sys.activeCab == sim::Cab::A ? 1.f : -1.f);
    text(dl, 3, 15.f, ImVec2(o.x + 14.f, o.y + 222.f), cDim, fmt("a %+.2f m/s²", double(aF)));
    if (spd > lim + 2.f) {
        float k = 0.5f + 0.5f * std::sin(t * 9.f);
        dl->AddRect(o, ImVec2(o.x + 300.f, o.y + 250.f), alpha(cRed, k), 10.f, 0, 3.f);
        textC(dl, 1, 14.f, ImVec2(ctr.x, o.y + 6.f), alpha(cRed, 0.6f + 0.4f * k), "PRZEKROCZENIE PRĘDKOŚCI");
    }
}
}  // namespace

void keyCap(const char* t) {
    ImFont* f = ui::font(1);
    ImVec2 ts = f->CalcTextSizeA(16.f, 1e9f, 0.f, t);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 sz(ts.x + 16.f, 26.f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(p.x, p.y + 2), ImVec2(p.x + sz.x, p.y + sz.y + 2), IM_COL32(0, 0, 0, 140), 5.f);
    dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), IM_COL32(58, 64, 72, 255), 5.f);
    dl->AddRect(p, ImVec2(p.x + sz.x, p.y + sz.y), IM_COL32(240, 192, 0, 200), 5.f, 0, 1.2f);
    dl->AddText(f, 16.f, ImVec2(p.x + 8.f, p.y + 4.f), cText, t);
    ImGui::Dummy(sz);
}

namespace {
void scaleVerts(ImDrawList* dl, int from, float k) {
    for (int i = from; i < dl->VtxBuffer.Size; ++i) {
        dl->VtxBuffer[i].pos.x *= k;
        dl->VtxBuffer[i].pos.y *= k;
    }
}
void drawImpl(Context& c, float dt, const float W, const float H);
}  // namespace

float hudScale() {
    ImGuiIO& io = ImGui::GetIO();
    return std::clamp(std::min(io.DisplaySize.x / 1600.f, io.DisplaySize.y / 900.f), 0.72f, 2.4f);
}

// HUD jest ukladany w wirtualnej rozdzielczosci (W/k, H/k), a potem skalowany o k - dziala od 1280x720 do 4K.
void draw(Context& c, float dt) {
    ImGuiIO& io = ImGui::GetIO();
    const float k = hudScale();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    const int b0 = bg->VtxBuffer.Size, f0 = fg->VtxBuffer.Size;
    ImVec2 clip(std::max(io.DisplaySize.x, io.DisplaySize.x / k), std::max(io.DisplaySize.y, io.DisplaySize.y / k));
    bg->PushClipRect(ImVec2(0, 0), clip, false);
    fg->PushClipRect(ImVec2(0, 0), clip, false);
    drawImpl(c, dt, io.DisplaySize.x / k, io.DisplaySize.y / k);
    bg->PopClipRect();
    fg->PopClipRect();
    if (std::abs(k - 1.f) > 1e-3f) {
        scaleVerts(bg, b0, k);
        scaleVerts(fg, f0, k);
    }
    // minimapa (G2) - w rzeczywistych wspolrzednych ekranu, po skalowaniu
    if (c.settings.minimap && !c.fullMap) {
        double head = sim::trackWrap(c.world.track(), c.dyn.cabS(c.sys.activeCab));
        bool tutOpen = c.showTutorial && c.tutorial && c.tutorial->active();
        float W = io.DisplaySize.x;
        if (tutOpen) c.world.drawMap(bg, 16.f * k, 186.f * k, 340.f * k, 170.f * k, float(head), sim::trainLength(), false);
        else c.world.drawMap(bg, W - 336.f * k, 16.f * k, 320.f * k, 200.f * k, float(head), sim::trainLength(), false);
    }
}

namespace {
void drawImpl(Context& c, float dt, const float W, const float H) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float t = c.time;
    const auto& s = c.sys;
    const bool blink = std::fmod(t, 0.8f) < 0.45f;

    // --- predkosciomierz (lewy dol) ---
    ImVec2 o(16.f, H - 266.f);
    panel(dl, o, ImVec2(o.x + 300.f, o.y + 250.f));
    speedDial(dl, c, o, t);

    // --- srodek: nastawnik, kierunek, zawor, sila, lampki ---
    const float cw = std::min(620.f, W - 660.f), ch = 150.f;
    ImVec2 m(W * 0.5f - cw * 0.5f, H - 16.f - ch);
    if (cw > 380.f) {
        panel(dl, m, ImVec2(m.x + cw, m.y + ch));
        auto field = [&](float x, const char* lab, const std::string& val, ImU32 col) {
            text(dl, 1, 12.f, ImVec2(x, m.y + 10.f), cDim, lab);
            text(dl, 1, 20.f, ImVec2(x, m.y + 25.f), col, val);
        };
        std::string ctl = s.controller > 0 ? "J" + std::to_string(s.controller) : s.controller < 0 ? "H" + std::to_string(-s.controller) : "0";
        float q = cw / 4.f;
        field(m.x + 16.f, "NASTAWNIK", ctl, s.controller > 0 ? cGreen : s.controller < 0 ? cBlue : cText);
        field(m.x + 16.f + q, "KIERUNEK", s.direction > 0 ? "PRZÓD" : s.direction < 0 ? "TYŁ" : "0", s.direction ? cText : cDim);
        field(m.x + 16.f + 2 * q, "ZAWÓR", sim::valveName(s.valve), s.valve == sim::VP_Nagle ? cRed : s.valve >= sim::VP_Ham1 ? cOrange : cText);
        field(m.x + 16.f + 3 * q, "KABINA", s.activeCab == sim::Cab::A ? (s.cabActive() ? "A (aktywna)" : "A") : (s.cabActive() ? "B (aktywna)" : "B"),
              s.cabActive() ? cGreen : cDim);
        // pasek sily
        float bx = m.x + 16.f, bw = cw - 32.f, by = m.y + 66.f, bh = 12.f, mid = bx + bw * 0.5f;
        const float Fmax = 200000.f;
        float trac = std::abs(c.dyn.Ftrac) / Fmax, ed = c.dyn.Fed / Fmax, pn = std::min(c.dyn.Fpn + c.dyn.Fpark, 2.5e5f) / Fmax;
        dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), IM_COL32(255, 255, 255, 20), 4.f);
        if (trac > 0.002f) dl->AddRectFilled(ImVec2(mid, by), ImVec2(mid + bw * 0.5f * std::min(trac, 1.f), by + bh), cGreen, 3.f);
        float le = std::min(ed, 1.f), lp = std::min(pn, 1.f - le);
        if (le > 0.002f) dl->AddRectFilled(ImVec2(mid - bw * 0.5f * le, by), ImVec2(mid, by + bh), cBlue, 3.f);
        if (lp > 0.002f) dl->AddRectFilled(ImVec2(mid - bw * 0.5f * (le + lp), by), ImVec2(mid - bw * 0.5f * le, by + bh), cOrange, 3.f);
        dl->AddLine(ImVec2(mid, by - 4), ImVec2(mid, by + bh + 4), IM_COL32(255, 255, 255, 200), 2.f);
        float dem = float(s.controller) / sim::kCtrlNotches;
        float dx = mid + bw * 0.5f * dem;
        dl->AddTriangleFilled(ImVec2(dx - 5, by - 7), ImVec2(dx + 5, by - 7), ImVec2(dx, by - 1), IM_COL32(255, 255, 255, 230));
        text(dl, 0, 13.f, ImVec2(bx, by + bh + 2.f), cDim, "hamowanie ED / EP");
        textR(dl, 0, 13.f, ImVec2(bx + bw, by + bh + 2.f), cDim, "jazda");
        float Fk = (c.dyn.Ftrac * (s.activeCab == sim::Cab::A ? 1.f : -1.f) - c.dyn.Fed) / 1000.f;
        textC(dl, 3, 15.f, ImVec2(mid, by + bh + 2.f), cText, fmt("%+.0f kN", double(Fk)));
        // lampki
        struct L {
            bool on;
            ImU32 col;
            const char* lab;
        };
        bool pantoUp = s.pantoContact() || (s.anyPantoUp() && blink);
        bool alarm = s.caStage() > 0 || s.testT >= 0.f;
        L lamps[] = {
            {s.battery, cGreen, "BAT"},
            {s.cabActive(), cGreen, "KABINA"},
            {pantoUp, cBlue, "PANT."},
            {s.ws, cGreen, "WS"},
            {s.converterOn || (s.converterCmd && s.ws && blink), cGreen, "PRZETW."},
            {s.compressorRunning || (s.auxCompressor && blink), cYellow, "SPRĘŻ."},
            {!s.doorsClosedLocked(), cRed, "DRZWI"},
            {s.parkingAnim > 0.5f, cRed, "HAM.P."},
            {s.cylAuto > 0.3f, cOrange, "HAM.Z."},
            {alarm && !s.alarmShp && blink, cYellow, "CA"},
            {alarm && s.alarmShp && blink, cYellow, "SHP"},
            {c.dyn.slipShow > 0.f, cOrange, "POŚL."},
            {s.sanding, cYellow, "PIASEK"},
        };
        int n = int(sizeof(lamps) / sizeof(lamps[0]));
        float step = (cw - 32.f) / float(n);
        for (int i = 0; i < n; ++i) lamp(dl, ImVec2(m.x + 16.f + step * (float(i) + 0.5f), m.y + 112.f), lamps[i].on, lamps[i].col, lamps[i].lab);
        // blokada jazdy
        if (s.controller > 0) {
            if (const char* why = s.tractionBlock())
                textC(dl, 1, 17.f, ImVec2(W * 0.5f, m.y - 26.f), alpha(cOrange, blink ? 1.f : 0.7f), std::string("Brak jazdy: ") + why);
        }
    }

    // --- prawy dol: pneumatyka i zasilanie ---
    ImVec2 r(W - 316.f, H - 266.f);
    panel(dl, r, ImVec2(r.x + 300.f, r.y + 250.f));
    text(dl, 1, 13.f, ImVec2(r.x + 14.f, r.y + 10.f), cYellow, "POWIETRZE");
    gaugeBar(dl, r.x + 14.f, r.y + 30.f, 272.f, "ZG zbiornik główny", s.mainRes, 10.f, "bar", IM_COL32(200, 200, 210, 255), 8.5f);
    gaugeBar(dl, r.x + 14.f, r.y + 62.f, 272.f, "PG przewód główny", s.brakePipe, 6.f, "bar", cRed, 5.f);
    gaugeBar(dl, r.x + 14.f, r.y + 94.f, 272.f, "CH cylindry hamulcowe", s.brakeCyl, 5.f, "bar", cOrange);
    gaugeBar(dl, r.x + 14.f, r.y + 126.f, 272.f, "Zbiornik pantografu", s.panAir, 10.f, "bar", cBlue, 4.f);
    text(dl, 1, 13.f, ImVec2(r.x + 14.f, r.y + 164.f), cYellow, "ZASILANIE");
    auto row = [&](float y, const char* lab, const std::string& v, ImU32 col) {
        text(dl, 0, 15.f, ImVec2(r.x + 14.f, y), cDim, lab);
        textR(dl, 3, 16.f, ImVec2(r.x + 286.f, y), col, v);
    };
    row(r.y + 184.f, "Sieć trakcyjna", fmt("%.2f kV", s.lineVoltage / 1000.0), s.lineVoltage > 2200.f ? cText : cDim);
    row(r.y + 203.f, "Prąd / moc", fmt("%.0f A", double(c.dyn.lineCurrent)) + fmt("  %.0f kW", double(c.dyn.powerKW)), cText);
    row(r.y + 222.f, "Bateria", fmt("%.0f V", double(s.batteryV)), s.battery ? (s.batteryV < 100.f ? cOrange : cText) : cDim);

    // --- lewa gora: trasa ---
    ImVec2 g(16.f, 16.f);
    panel(dl, g, ImVec2(g.x + 340.f, g.y + 160.f));
    const world::Track& tr = c.world.track();
    float y = g.y + 10.f;
    text(dl, 1, 12.f, ImVec2(g.x + 14.f, y), cDim, "NASTĘPNA STACJA");
    if (c.route.station >= 0) {
        const auto& st = tr.stations()[size_t(c.route.station)];
        text(dl, 1, 18.f, ImVec2(g.x + 14.f, y + 14.f), cText, st.name);
        std::string d = c.route.stationDist > 1.f ? "W4 za " + fmt("%.0f m", c.route.stationDist)
                        : c.route.stationDist > -15.f ? "przy W4" : "minięto W4";
        textR(dl, 3, 16.f, ImVec2(g.x + 326.f, y + 16.f), std::abs(c.route.stationDist) < 15.f ? cGreen : cYellow, d);
    } else {
        text(dl, 0, 16.f, ImVec2(g.x + 14.f, y + 14.f), cDim, "-");
    }
    y += 44.f;
    text(dl, 1, 12.f, ImVec2(g.x + 14.f, y), cDim, "NASTĘPNY SEMAFOR");
    if (c.route.signal >= 0) {
        const auto& sg = tr.signals()[size_t(c.route.signal)];
        ImU32 col = aspectColor(sg.aspect);
        bool bl = true;
        dl->AddCircleFilled(ImVec2(g.x + 22.f, y + 25.f), 7.f, bl ? col : IM_COL32(40, 40, 40, 255));
        text(dl, 1, 16.f, ImVec2(g.x + 36.f, y + 15.f), cText, sg.name + "  " + aspectName(sg.aspect));
        textR(dl, 3, 16.f, ImVec2(g.x + 326.f, y + 16.f), cText, fmt("%.0f m", c.route.signalDist));
    } else {
        text(dl, 0, 16.f, ImVec2(g.x + 14.f, y + 14.f), cDim, "-");
    }
    y += 44.f;
    text(dl, 1, 12.f, ImVec2(g.x + 14.f, y), cDim, "OGRANICZENIE");
    text(dl, 1, 16.f, ImVec2(g.x + 14.f, y + 14.f), cText, fmt("%.0f km/h", c.route.limitKmh));
    if (c.route.nextLimitKmh > 0.f)
        textR(dl, 3, 15.f, ImVec2(g.x + 326.f, y + 16.f), c.route.nextLimitKmh < c.route.limitKmh ? cOrange : cDim,
              "dalej " + fmt("%.0f km/h", c.route.nextLimitKmh) + fmt(" za %.0f m", c.route.nextLimitDist));
    y += 40.f;
    float tod = c.world.timeOfDay();
    text(dl, 0, 13.f, ImVec2(g.x + 14.f, y), cDim,
         fmt("Przebieg %.2f km", c.dyn.odometer / 1000.0) + fmt("   ·   %02.0f:", std::floor(tod)) +
             fmt("%02.0f", std::fmod(tod, 1.f) * 60.0) + "   ·   kamera: " + camModeName(c.cam.mode));

    // --- minimapa ---

    // --- znacznik sterownika poradnika (niezalezny od renderera) ---
    if (int hn = c.vis.highlightNode(); hn >= 0) {
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        glm::vec3 p = c.vis.nodeCenter(hn);
        const gfx::Camera& cm = c.cam.camera();
        glm::vec4 cp = cm.proj * cm.view * glm::vec4(p, 1.f);
        float pulse = 0.5f + 0.5f * std::sin(t * 6.f);
        bool front = cp.w > 0.05f;
        glm::vec2 nd = front ? glm::vec2(cp) / cp.w : glm::vec2(cp.x, cp.y) * (cp.w < 0.f ? -1.f : 1.f);
        ImVec2 sp(W * (0.5f + 0.5f * nd.x), H * (0.5f - 0.5f * nd.y));
        bool inside = front && sp.x > 20.f && sp.x < W - 20.f && sp.y > 20.f && sp.y < H - 20.f;
        if (inside) {
            float rr = 16.f + 6.f * pulse;
            fg->AddCircle(sp, rr + 4.f, alpha(cYellow, 0.25f + 0.25f * pulse), 0, 6.f);
            fg->AddCircle(sp, rr, cYellow, 0, 2.5f);
            if (!c.targetKey.empty()) {
                float tw = textW(1, 15.f, c.targetKey) + 14.f;
                ImVec2 a(sp.x + rr + 6.f, sp.y - 12.f), b(a.x + tw, a.y + 24.f);
                fg->AddRectFilled(a, b, IM_COL32(20, 22, 26, 230), 5.f);
                fg->AddRect(a, b, cYellow, 5.f, 0, 1.5f);
                text(fg, 1, 15.f, ImVec2(a.x + 7.f, a.y + 3.f), cText, c.targetKey);
            }
        } else if (c.cabView()) {
            glm::vec2 d = glm::length(nd) > 1e-4f ? glm::normalize(nd) : glm::vec2(0.f, -1.f);
            ImVec2 cc(W * 0.5f + d.x * (W * 0.5f - 60.f), H * 0.5f - d.y * (H * 0.5f - 60.f));
            ImVec2 dir(d.x, -d.y), nrm(-dir.y, dir.x);
            ImVec2 tip(cc.x + dir.x * 18.f, cc.y + dir.y * 18.f);
            fg->AddTriangleFilled(tip, ImVec2(cc.x - dir.x * 8.f + nrm.x * 12.f, cc.y - dir.y * 8.f + nrm.y * 12.f),
                                  ImVec2(cc.x - dir.x * 8.f - nrm.x * 12.f, cc.y - dir.y * 8.f - nrm.y * 12.f), alpha(cYellow, 0.6f + 0.4f * pulse));
        }
    }

    // --- alarmy ---
    int st = s.caStage();
    if (st > 0) {
        float k = blink ? 1.f : 0.55f;
        ImU32 col = st >= 2 ? cRed : cYellow;
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        ImVec2 a(W * 0.5f - 230.f, H * 0.24f), b(W * 0.5f + 230.f, H * 0.24f + 84.f);
        fg->AddRectFilled(a, b, IM_COL32(15, 10, 5, 230), 12.f);
        fg->AddRect(a, b, alpha(col, k), 12.f, 0, 3.f);
        textC(fg, 2, 30.f, ImVec2(W * 0.5f, a.y + 10.f), alpha(col, k), s.alarmShp ? "SHP - CZUWAJ!" : "CZUWAK - CZUWAJ!");
        textC(fg, 1, 16.f, ImVec2(W * 0.5f, a.y + 46.f), cText, "Naciśnij SPACJĘ (przycisk czuwaka)");
        float left = std::clamp(1.f - s.alarmT / 5.f, 0.f, 1.f);
        fg->AddRectFilled(ImVec2(a.x + 14, b.y - 10), ImVec2(a.x + 14 + (b.x - a.x - 28) * left, b.y - 6), col, 2.f);
    }
    if (s.emergencyVent || s.valve == sim::VP_Nagle) {
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        float yy = st > 0 ? H * 0.24f + 96.f : H * 0.24f;
        ImVec2 a(W * 0.5f - 260.f, yy), b(W * 0.5f + 260.f, yy + 62.f);
        fg->AddRectFilled(a, b, IM_COL32(90, 10, 8, 225), 10.f);
        textC(fg, 1, 22.f, ImVec2(W * 0.5f, a.y + 8.f), IM_COL32(255, 230, 220, 255), "HAMOWANIE NAGŁE");
        textC(fg, 0, 14.f, ImVec2(W * 0.5f, a.y + 36.f), IM_COL32(255, 210, 200, 255),
              s.valve == sim::VP_Nagle ? "Po zatrzymaniu: kurek w pozycję Jazda (Num -)"
                                       : "Zatrzymaj pociąg, potwierdź czuwak, kurek w pozycję Jazda");
    }

    // --- komunikaty (toasty) ---
    float ty = (cw > 380.f ? m.y : H - 16.f) - 52.f;
    for (int i = int(c.toasts.size()) - 1; i >= 0; --i) {
        Toast& to = c.toasts[size_t(i)];
        to.age += dt;
        float life = to.level == sim::MsgLevel::Alarm ? 7.f : 4.5f;
        float a = std::clamp((life - to.age) / 0.6f, 0.f, 1.f) * std::clamp(to.age / 0.15f, 0.f, 1.f);
        if (a <= 0.f) continue;
        ImU32 col = to.level == sim::MsgLevel::Ok ? cGreen : to.level == sim::MsgLevel::Warn ? cOrange : to.level == sim::MsgLevel::Alarm ? cRed : cBlue;
        float w = std::min(textW(0, 16.f, to.text) + 34.f, W - 40.f);
        ImVec2 a0(W * 0.5f - w * 0.5f, ty), a1(W * 0.5f + w * 0.5f, ty + 32.f);
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        fg->AddRectFilled(a0, a1, alpha(IM_COL32(12, 16, 20, 235), a), 8.f);
        fg->AddRectFilled(a0, ImVec2(a0.x + 5.f, a1.y), alpha(col, a), 8.f, ImDrawFlags_RoundCornersLeft);
        text(fg, 0, 16.f, ImVec2(a0.x + 18.f, a0.y + 6.f), alpha(cText, a), to.text);
        ty -= 38.f;
    }
    c.toasts.erase(std::remove_if(c.toasts.begin(), c.toasts.end(),
                                  [](const Toast& x) { return x.age > (x.level == sim::MsgLevel::Alarm ? 7.f : 4.5f); }),
                   c.toasts.end());
}
}  // namespace

void drawTooltip(Context& c) {
    if (c.hoverNode < 0 || c.hoverName.empty()) return;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
    ImGui::BeginTooltip();
    ImGui::PushFont(ui::font(1));
    ImGui::TextUnformatted(c.hoverName.c_str());
    ImGui::PopFont();
    if (!c.hoverKey.empty()) {
        ImGui::TextDisabled("Skrót:");
        ImGui::SameLine();
        keyCap(c.hoverKey.c_str());
    }
    ImGui::TextDisabled("LPM - przełącz, kółko - zmień pozycję");
    ImGui::EndTooltip();
    ImGui::PopStyleVar();
}

void drawHelp(Context& c) {
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 sz(std::min(1180.f, io.DisplaySize.x - 40.f), std::min(720.f, io.DisplaySize.y - 40.f));
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(sz, ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.04f, 0.05f, 0.06f, 0.96f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22, 16));
    if (ImGui::Begin("##pomoc", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav)) {
        ImGui::PushFont(ui::font(2));
        ImGui::TextUnformatted("Pomoc - sterowanie ER75");
        ImGui::PopFont();
        ImGui::SameLine(sz.x - 220.f);
        ImGui::TextDisabled("F1 / Esc - zamknij");
        ImGui::Separator();
        const char* groups[] = {"Układy", "Jazda", "Kamery i interfejs", "Poradnik"};
        if (ImGui::BeginTable("##cols", 3, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();
            for (int col = 0; col < 3; ++col) {
                ImGui::TableSetColumnIndex(col);
                for (int gi = 0; gi < 4; ++gi) {
                    int gcol = gi == 0 ? 0 : gi == 1 ? 1 : 2;
                    if (gi == 3) gcol = 1;
                    if (gcol != col) continue;
                    ImGui::PushFont(ui::font(1));
                    ImGui::TextColored(ImVec4(0.94f, 0.75f, 0.f, 1.f), "%s", groups[gi]);
                    ImGui::PopFont();
                    for (int a = 0; a < kActionCount; ++a) {
                        const ActionInfo& ai = actionInfo(Action(a));
                        if (std::string(ai.group) != groups[gi]) continue;
                        std::string k = keyHint(Action(a));
                        ImGui::PushFont(ui::font(3));
                        ImGui::TextColored(ImVec4(1.f, 0.86f, 0.35f, 1.f), "%-12s", k.c_str());
                        ImGui::PopFont();
                        ImGui::SameLine(150.f + ImGui::GetColumnOffset() * 0.f);
                        ImGui::TextWrapped("%s", ai.name);
                    }
                    ImGui::Spacing();
                }
                if (col == 2) {
                    ImGui::PushFont(ui::font(1));
                    ImGui::TextColored(ImVec4(0.94f, 0.75f, 0.f, 1.f), "Mysz");
                    ImGui::PopFont();
                    ImGui::TextWrapped("PPM (przytrzymaj) - rozglądanie się / obrót kamery");
                    ImGui::TextWrapped("LPM na sterowniku w kabinie - przełącz");
                    ImGui::TextWrapped("Kółko na sterowniku - zmiana pozycji; poza nim - zoom");
                }
            }
            ImGui::EndTable();
        }
        ImGui::Separator();
        ImGui::TextWrapped("Kolejność uruchomienia: B > K > P (czekaj na styk) > W > O > C (czekaj 8,5 bar) > L > R > N > "
                           "Num - (jazda, PG 5 bar) > Shift+[ (drzwi) > Spacja (test czuwaka) > nastawnik w górę. "
                           "Ctrl+Shift+S wykonuje to automatycznie.");
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    (void)c;
}

void drawStats(Context& c) {
    ImGui::SetNextWindowPos(ImVec2(16.f, 190.f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.85f);
    if (ImGui::Begin("##stat", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoInputs)) {
        gfx::FrameStats fs = c.renderer->stats();
        const auto& d = c.dyn;
        ImGui::PushFont(ui::font(3));
        ImGui::Text("FPS %.0f  (%.1f ms)  CPU %.1f ms  GPU %.1f ms", double(c.fps), double(c.frameMs), double(fs.cpuMs), double(fs.gpuMs));
        ImGui::Text("draw calls %d   trójkąty %.2f M", fs.drawCalls, fs.triangles / 1e6);
        ImGui::Separator();
        ImGui::Text("s(A) %.1f m  v %.2f m/s  a %+.2f  jerk %+.2f", d.sA, d.v, double(d.accel), double(d.jerk));
        ImGui::Text("masa %.1f t  F_trak %.0f kN  F_ED %.0f kN", double(d.massKg() / 1000.f), double(d.Ftrac / 1000.f), double(d.Fed / 1000.f));
        ImGui::Text("F_ham %.0f kN  F_post %.0f kN  opory %.1f kN", double(d.Fpn / 1000.f), double(d.Fpark / 1000.f), double(d.Fres / 1000.f));
        ImGui::Text("nachylenie %+.1f ‰  łuk R %.0f m  a_pop %+.2f", double(d.gradeAvg * 1000.f), double(d.curveRadius), double(d.latAccel));
        ImGui::Text("moc %.0f kW (limit %.0f)  silniki %.0f °C", double(d.powerKW), double(d.powerLimitKW), double(c.sys.motorTempC));
        ImGui::Text("ZP %.2f  CH_auto %.2f  EP %.2f  trzym. %.1f", double(c.sys.auxRes), double(c.sys.cylAuto), double(d.epCylTarget),
                    double(d.holdCylTarget));
        ImGui::Text("CA %.0f s  pantografy %.2f / %.2f  wys. %.2f m", double(c.sys.caTimer), double(c.sys.panto[0].travel),
                    double(c.sys.panto[1].travel), double(c.vis.pantoHeight(c.sys.activeCab == sim::Cab::A ? 1 : 0)));
        ImGui::PopFont();
    }
    ImGui::End();
}

void drawFullMap(Context& c) {
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float W = io.DisplaySize.x, H = io.DisplaySize.y;
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(4, 6, 8, 215));
    double head = sim::trackWrap(c.world.track(), c.dyn.cabS(c.sys.activeCab));
    c.world.drawMap(dl, 60.f, 70.f, W - 120.f, H - 130.f, float(head), sim::trainLength(), true);
    text(dl, 2, 30.f, ImVec2(64.f, 24.f), cText, "Mapa toru próbnego");
    textR(dl, 1, 16.f, ImVec2(W - 64.f, 34.f), cDim, "M - zamknij");
}

}  // namespace game::hud
