#pragma once
// Dzwiek ER75 (H3): warstwowy silnik probek + synteza (falownik IGBT, silniki, przekladnia, toczenie, powietrze...),
// zrodla 3D na pociagu (doppler, tlumienie odlegloscia), miks kabina / zewnatrz, poglos hali.
// Probki: assets/audio/samples/*.wav|ogg|flac|mp3 - brak pliku = synteza. Mapa nazw: docs/DZWIEK.md.
// Brak urzadzenia audio -> wszystkie funkcje sa bezpiecznymi no-op.
#include <cstdint>

namespace game { struct Context; }
namespace sim { enum class Ev : uint8_t; }

namespace audio {

enum class Sfx : uint8_t {
    Click, PantoUp, PantoThunk, PantoDown, WsClose, WsTrip, DoorChime, DoorOpen, DoorLocked, AirRelease,
    ParkingRelease, ParkingApply, ConverterStart, Beep, Emergency, Count
};

// Rodzaj elementu sterowania w kabinie - kazdy ma wlasny dzwiek (nagrania z kabiny Vectrona).
enum class Btn : uint8_t { Push, Push2, Key, Battery, Toggle, Rotary, Ack };
void button(Btn b);  // wywolac po akcji maszynisty; zastepuje zwykly klik tej akcji
// Drzwi otwierane przez pieszego: 0 otwarcie (wagon), 1 sygnal zamykania, 2 dociśniecie/zamkniecie,
// 3 otwarcie drzwi kabiny (klamka, zawias), 4 zamkniecie drzwi kabiny. Pozycja w swiecie.
void doorSound(int what, float x, float y, float z);

bool init(const char* assetsDir = "assets");
// Tryb offline (testy bez karty dzwiekowej): kazde frame() renderuje dt sekund miksu; shutdown() zapisuje WAV.
bool initOffline(const char* wavPath, const char* assetsDir = "assets");
void shutdown();
bool active();
void play(Sfx s);                                      // pojedynczy efekt (w kabinie)
void onSimEvent(const game::Context& c, sim::Ev e);    // zdarzenia symulacji -> efekty 3D
void frame(const game::Context& c, float dt);          // co klatke: stan pociagu, kamera, glosnosci
// Test bez urzadzenia: syntezuje kilka sekund do pliku WAV (sprawdza NaN/przesterowanie).
bool renderTest(const char* path, float seconds);

}  // namespace audio
