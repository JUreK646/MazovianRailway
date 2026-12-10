#pragma once
// ============================================================================
//  Tabor: parametry pojazdu wybranego na ekranie "Nowa jazda" (ER75 FLIRT / Vectron X4E).
//  Wozki sa opisane 5 "slotami" (od sprzegu A) - dzwiek i kamera uzywaja zawsze 5 pozycji;
//  w lokomotywie prawdziwe wozki to sloty 0 i 4, a sloty 1..3 to punkty posrednie.
// ============================================================================
#include <string>

namespace sim {

struct VehicleSpec {
    int id = 0;
    const char* name = "ER75 FLIRT";
    const char* model = "er75.glb";
    const char* lod = "er75_lod1.glb";
    const char* manifest = "er75_manifest.json";
    float length = 74.278f;
    float bogieDist[5] = {4.954f, 21.001f, 37.139f, 53.277f, 69.324f};  // od sprzegu A
    float wheelR[5] = {0.43f, 0.375f, 0.375f, 0.375f, 0.43f};
    bool realBogie[5] = {true, true, true, true, true};
    const char* bogieNode[5] = {"Bogie1", "Bogie2", "Bogie3", "Bogie4", "Bogie5"};
    int nCars = 4;
    int carBogie[4][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 4}};  // pudlo miedzy slotami
    float xA = -37.139f;          // wspolrzedna X modelu sprzegu A
    const char* pantoNode[2] = {"PANTO_1", "PANTO_2"};  // [0] blizej A
    int pantoCar[2] = {1, 2};
    const char* camNode[2] = {"CAM_Maszynista_A", "CAM_Maszynista_B"};
    bool loco = false;            // lokomotywa: drzwi kabin na zawiasach, swiatla *_1_/_2_
    float tareT = 118.f, fullLoadT = 37.5f;
    float maxTE = 200000.f, powerMaxKW = 2600.f, powerContKW = 2000.f, edMaxN = 150000.f;
};

inline const VehicleSpec& vehicleSpec(int id) {
    static const VehicleSpec er75{};
    static const VehicleSpec x4e = [] {
        VehicleSpec v;
        v.id = 1;
        v.name = "Vectron X4E";
        v.model = "x4e638.glb";
        v.lod = "x4e638_lod1.glb";
        v.manifest = "x4e638_manifest.json";
        v.length = 18.98f;
        // czopy: x = -4.75 (Bogie2, strona A = kabina 2) i +4.75 (Bogie1); sprzeg A x = -9.49
        const float a = 4.74f, b = 14.24f;
        for (int i = 0; i < 5; ++i) {
            v.bogieDist[i] = a + (b - a) * float(i) / 4.f;
            v.wheelR[i] = 0.625f;
            v.realBogie[i] = i == 0 || i == 4;
            v.bogieNode[i] = i == 0 ? "Bogie2" : i == 4 ? "Bogie1" : "";
        }
        v.nCars = 1;
        v.carBogie[0][0] = 0, v.carBogie[0][1] = 4;
        v.xA = -9.49f;
        v.pantoNode[0] = "PANTO_C", v.pantoNode[1] = "PANTO_B";  // DC 3 kV
        v.pantoCar[0] = v.pantoCar[1] = 0;
        v.camNode[0] = "CAM_Maszynista_2", v.camNode[1] = "CAM_Maszynista_1";
        v.loco = true;
        v.tareT = 87.f, v.fullLoadT = 0.f;
        v.maxTE = 300000.f, v.powerMaxKW = 6000.f, v.powerContKW = 5600.f, v.edMaxN = 150000.f;
        return v;
    }();
    return id == 1 ? x4e : er75;
}
constexpr int kVehicleCount = 2;

inline int& vehicleId() {
    static int id = 0;
    return id;
}
inline const VehicleSpec& veh() { return vehicleSpec(vehicleId()); }

// Sklad: wagony PKP IC (UIC-Z1, 26.4 m, 50 t) doczepione za koncem B lokomotywy.
constexpr float kCoachLen = 26.4f;
constexpr float kCoachMassT = 50.f, kCoachLoadT = 6.f;  // tara, komplet pasazerow (~72 x 80 kg)
constexpr int kMaxCoaches = 6;                           // 6 x 26.4 + 19 m = 177 m (perony 200 m)
inline int& coachCount() {
    static int n = 0;
    return n;
}
inline float trainLength() { return veh().length + float(coachCount()) * kCoachLen; }

}  // namespace sim
