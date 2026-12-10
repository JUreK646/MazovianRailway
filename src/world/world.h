#pragma once
// ============================================================================
//  KONTRAKT SWIATA / TORU TESTOWEGO
//  Wlasciciel implementacji: agent G2 (src/world/*). Gra (G3) uzywa tylko tego API.
//  Uklad: Y w gore, metry. Tor parametryzowany dlugoscia luku s [m] od poczatku.
// ============================================================================
#include "gfx/renderer.h"
#include <cmath>
#include <memory>
#include <string>
#include <vector>

struct ImDrawList;

namespace world {

struct TrackSample {
    glm::vec3 pos{0.f};       // srodek toru na wysokosci glowki szyny
    glm::vec3 tangent{1, 0, 0};  // kierunek rosnacego s
    glm::vec3 up{0, 1, 0};    // uwzglednia przechylke
    glm::vec3 right{0, 0, 1};
    float curvature = 0.f;    // 1/R (znak: + w lewo)
    float grade = 0.f;        // pochylenie (dz/ds), + pod gore
};

struct Station {
    std::string name;
    float sStart = 0.f, sEnd = 0.f;  // zakres peronu wzdluz toru
    int side = 1;                    // +1 peron po prawej (w kierunku rosnacego s), -1 po lewej
    float stopS = 0.f;               // gdzie zatrzymac czolo pociagu (W4 "stop")
};

struct SpeedLimit {
    float sStart = 0.f, sEnd = 0.f;
    float kmh = 160.f;
};

struct Signal {
    std::string name;   // np. "S1"
    float s = 0.f;
    int side = 1;
    int aspect = 0;     // 0 = S1 stoj (czerwone), 1 = S2 wolna droga (zielone), 2 = S5 (pomaranczowe)...
    // --- dodane przez G2 ---
    // Kody aspect: 0 S1 (czerwone - stoj), 1 S2 (zielone), 2 S5 (pomaranczowe: nastepny "stoj"),
    //              3 S10 (zielone + dolne pomaranczowe: tu 40/60 km/h, nastepny wolna droga),
    //              4 S13 (pomaranczowe + dolne pomaranczowe: tu 40/60 km/h, nastepny "stoj"),
    //              5 Sz (czerwone + migajace biale - sygnal zastepczy).
    std::string plate;    // napis na tabliczce masztu ("A", "F", "M", "15"...)
    std::string station;  // stacja (pusty dla SBL)
    int type = 0;         // 0 SBL (odstepowy), 1 wjazdowy, 2 wyjazdowy, 3 wyjazdowy z zajezdni
};

class Track {
public:
    virtual ~Track() = default;
    virtual float length() const = 0;
    virtual bool isLoop() const = 0;
    virtual TrackSample sample(float s) const = 0;
    virtual float speedLimitKmh(float s) const = 0;
    virtual bool electrified(float s) const = 0;          // czy jest siec trakcyjna nad torem
    virtual float contactWireHeight(float s) const = 0;   // wysokosc przewodu jezdnego nad glowka szyny [m]
    virtual const std::vector<Station>& stations() const = 0;
    virtual const std::vector<Signal>& signals() const = 0;
    virtual const std::vector<SpeedLimit>& speedLimits() const = 0;
    // --- dodane przez G2 ---
    // Uklad "lasso": [0, loopStartS) = tor odstawczy z hali zajezdni, [loopStartS, length) = petla.
    // Po przekroczeniu length() jazda trwa dalej od loopStartS(). sample()/speedLimitKmh() same zawijaja s,
    // ale do porownan z pozycjami stacji/semaforow uzywaj wrapS(s) - NIE fmod(s, length()).
    virtual float loopStartS() const { return 0.f; }
    virtual float wrapS(float s) const {
        float L = length(), a = loopStartS();
        if (s < 0.f) return isLoop() ? s + L : 0.f;
        if (s <= L) return s;
        return isLoop() ? a + std::fmod(s - a, L - a) : L;
    }
};

class World {
public:
    World();
    ~World();
    bool build(gfx::Renderer& r, const std::string& assetsDir);
    void update(float dt);
    void draw(gfx::Renderer& r, const gfx::Camera& cam);
    const Track& track() const;

    gfx::Environment environment() const;  // slonce wg pory dnia, mgla, chmury
    void setTimeOfDay(float hours);
    float timeOfDay() const;
    float groundHeight(float x, float z) const;

    // Mapa toru (minimapa w rogu + pelna mapa pod klawiszem M): rysowana przez ImGui DrawList.
    // trainS = pozycja czola pociagu na torze, headingSign = +1/-1 kierunek jazdy.
    void drawMap(ImDrawList* dl, float x, float y, float w, float h, float trainS, float trainLength, bool full) const;
    // Sygnalizacja reaguje na pozycje pociagu (zajetosc odcinkow).
    void setTrainPosition(float frontS, float rearS);

    // --- dodane przez G2 ---
    float trainStartS() const;       // pozycja czola pociagu na starcie (przed hala zajezdni), kierunek +s
    int trainStartDirection() const; // +1 (jazda w strone rosnacego s, ku petli)
    // Indeks nastepnego semafora / stacji przed pozycja s przy jezdzie w kierunku dir (+1/-1), -1 = brak.
    int nextSignalIndex(float s, int dir = 1) const;
    int nextStationIndex(float s, int dir = 1) const;
    // Odleglosc po torze od a do b w kierunku +s (uwzglednia petle). b < a -> przez zawiniecie.
    float distanceAlong(float a, float b) const;
    // Gdy true: semafor wyjazdowy stacji pokazuje S1, az pociag postoi 20 s przy peronie (domyslnie false).
    void setStopAtStations(bool on);
    // Statystyki budowy (trojkaty statyczne) i ostatniej klatki (widoczne obiekty swiata).
    int builtTriangles() const;
    int visibleTriangles() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

}  // namespace world
