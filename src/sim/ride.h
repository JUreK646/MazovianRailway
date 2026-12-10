#pragma once
// ============================================================================
//  Bieg pojazdu po torze (wizualnie + kamera kabiny): nierownosci toru, styki szyn, rozjazdy
//  (iglice = boczne szarpniecie, krzyzownica = podbicie w gore), wezykowanie rosnace z predkoscia,
//  zawieszenie pudla jako oscylatory tlumione: podskok, galopowanie, kolysanie boczne, przechyl.
// ============================================================================
#include "world/world.h"

#include <glm/glm.hpp>
#include <vector>

namespace sim {

struct TrackFeature {
    float s;      // polozenie na torze [m]
    float up;     // podbicie (+) / zapadniecie (-) [m]
    float lat;    // szarpniecie boczne [m]
    float width;  // szerokosc wplywu [m]
};

const std::vector<TrackFeature>& trackFeatures(const world::Track& tr);  // styki, rozjazdy (posortowane)
float trackVert(const world::Track& tr, double s);      // pionowa nierownosc toru + elementy [m]
float trackVertFeat(const world::Track& tr, double s);  // tylko elementy punktowe (krzyzownice, styki) [m]
float trackLat(const world::Track& tr, double s);       // boczna nierownosc + iglice [m]
float trackCross(const world::Track& tr, double s);     // wichrowatosc (roznica wysokosci szyn) [m]

struct BodyRide {
    float z = 0.f, zv = 0.f;    // podskok [m]
    float p = 0.f, pv = 0.f;    // galopowanie (obrot wokol osi poprzecznej) [rad]
    float r = 0.f, rv = 0.f;    // przechyl [rad]
    float y = 0.f, yv = 0.f;    // kolysanie boczne [m]
    float uz = 0.f, up = 0.f, ur = 0.f, uy = 0.f;  // poprzednie wymuszenia
    float kick = 0.f;           // twarde podbicie od krzyzownicy/styku (przenoszone przez usprezynowanie I st.)
    float huntPh = 0.f;
    bool init = false;
    // sFront/sRear: czopy wozkow (wspolrzedna toru, moze byc niezawinieta), halfWB: pol bazy wozka
    void update(float dt, const world::Track& tr, double sFront, double sRear, float halfWB, float speedMs, float seed);
    glm::mat4 local() const;  // w ukladzie pudla: X wzdluz, Y w gore, Z w bok
};

}  // namespace sim
