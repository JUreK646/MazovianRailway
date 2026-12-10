# Dźwięk ER75 (moduł `src/audio`, H3)

## Jak to działa
- **Silnik** (`audio.cpp`): wątek audio miksuje 16 źródeł 3D na pociągu — 5 wózków (1 i 5 napędne), 2 pantografy,
  sprężarka (pod członem 1), 4 klimatyzatory na dachach, syreny kabin A/B, drzwi najbliższego członu, przetwornica/WS
  (dach członu 2). Słuchacz = kamera. Każde źródło ma linię opóźniającą (czas przelotu dźwięku → **efekt Dopplera**),
  tłumienie z odległością (1/r od 5 m), filtr pochłaniania powietrza i panoramę.
- **Kabina vs zewnątrz**: w kabinie słychać magistralę wnętrza (szum toczenia ER75, falownik i przekładnia
  „przez podłogę”, wentylator, przetwornica, sygnały, przyciski) oraz zewnętrze przez ściany (filtr 750 Hz, −20 dB).
  Na zewnątrz — same źródła 3D (+6 dB). Przejście jest płynne (zmiana kamery).
- **Pogłos**: hala postojowa (s < 130 m, słuchacz przy pociągu) i lekko przy peronie.
- **Głośność**: Ustawienia → *Głośność* (główna), *Głośność: efekty* (pociąg, sygnały, powietrze),
  *Głośność: otoczenie* (toczenie, wiatr, klimatyzacja, pogłos).
- Brak karty dźwiękowej → gra działa po cichu. Brak próbki → **synteza** tej warstwy. Zero alokacji w wątku audio.
- Mostek `audio_bridge.cpp` co klatkę zbiera stan symulacji (prędkość, siła trakcyjna i ED, CH/PG, łuk, sprężarki,
  przetwornica, drzwi, syrena, czuwak) i pozycje z `TrainVisual`; zdarzenia `sim::Ev` zamienia na efekty w miejscu
  (np. WS na dachu, przedmuch osuszacza przy sprężarce, sprężyny hamulca postojowego przy wózkach).
- Styki szyn: złącza izolowane przy każdym semaforze, tor zajezdni na stykach co 25 m, rozjazdy (iglice,
  krzyżownica) — każda oś (2 na wózek, rozstaw 2,7 m) daje osobne uderzenie.

## Co jest prawdziwe, a co syntezowane
| Warstwa | Źródło |
|---|---|
| Szum toczenia w kabinie (40/75/130/150 km/h) | **prawdziwy ER75** (Commons, wnętrze, linia 2) — bez linii tonalnych |
| Syrena (ton wysoki 694 Hz) | **prawdziwy FLIRT** (Elron); ton niski = ta sama próbka ×0,794 (551 Hz, *przyjęte*) |
| Sygnał zamykania drzwi (1495 Hz + harmoniczne) | **prawdziwy FLIRT** (Elron) |
| Klimatyzacja/przetwornica na postoju (z zewnątrz) | **prawdziwy FLIRT** (Elron, peron) |
| Luzowanie hamulca, przedmuch, hamowanie nagłe | prawdziwe nagrania pneumatyki (inne pojazdy) |
| Uderzenie koła na styku | prawdziwe nagranie (inny pociąg) |
| Falownik IGBT, magnetyczny szum silników, przekładnia | **synteza wg pomiarów** (niżej) |
| Toczenie na zewnątrz, wiatr, piszczenie w łuku R300, hamulce cierne | synteza (widmo dopasowane do przejazdu FLIRT) |
| Sprężarka śrubowa i pomocnicza, pantograf, WS, styczniki, przekaźniki, nastawnik, kurek, brzęczyk CA/SHP | synteza |

**Model napędu (zmierzony na nagraniach):** obroty silnika fr ≈ 0,617·v [km/h] Hz (przekładnia ≈ 6, koło 860 mm),
zazębienie 21·fr (+2. harmoniczna, wstęgi od koła), stojan fs = 2·fr ± poślizg. Falownik: PWM asynchroniczne
z nośną **795 Hz** (linie fc, 2fc, 3fc i wstęgi 3fc±2fs, 3fc±4fs, 2fc±fs — jak w FLIRT 3 kV Elron), od fs ≈ 40 Hz
(~30 km/h) tryby synchroniczne N = 15 → 9 → 5 → 3 → 1 impuls (charakterystyczne „schodki”), z histerezą.
Przy wybiegu impulsy są zablokowane (słychać tylko przekładnię), przy hamowaniu ED — ten sam wzór. Dwa wózki
napędne są rozstrojone o 2,6% (zużycie kół — widać to na nagraniu ER75). Przetwornica: 97,5/195/292,5 Hz.

## Próbki — mapa nazw (podmiana na własne nagrania)
Wrzuć plik do `assets/audio/samples/` (WAV/OGG/FLAC/MP3, dowolna częstotliwość — gra przelicza na 48 kHz mono).
Nazwa pliku (bez rozszerzenia) decyduje o warstwie. Plik o tej nazwie **zastępuje syntezę 1:1**.

| Nazwa | Rodzaj | Gdzie gra | Uwagi |
|---|---|---|---|
| `roll_int_<v>` (np. `roll_int_130`) | pętla wg prędkości | kabina | dowolnie wiele prędkości; przenikanie i lekka zmiana tempa między nimi |
| `roll_ext_<v>` | pętla wg prędkości | 5 wózków (3D) | toczenie z zewnątrz (dziś synteza) |
| `traction_<v>` lub `traction_<v>kmh` | pętla wg prędkości | wózki napędne + kabina | zastępuje CAŁĄ syntezę napędu; głośność rośnie z siłą trakcyjną/ED |
| `hvac_ext_loop` | pętla | dachy 4 członów | gra przy pracującej przetwornicy |
| `cab_fan_loop` | pętla | kabina | wentylacja kabiny |
| `converter_loop` | pętla | przetwornica (dach) | buczenie przetwornicy |
| `compressor_loop` | pętla | sprężarka | tempo rośnie przy rozruchu i spada przy wybiegu |
| `flange_squeal_loop` | pętla | wózki | piszczenie obrzeży w łukach R < 700 m |
| `horn_hi_attack` + `horn_hi_loop` | atak + pętla | syrena kabiny | `horn_lo_attack` + `horn_lo_loop` — osobny ton niski |
| `click`, `relay`, `contactor`, `notch`, `valve` | jednorazowe | kabina | przycisk, przekaźnik, stycznik, nastawnik, kurek hamulca |
| `panto_up`, `panto_contact`, `panto_down` | jednorazowe | pantograf | |
| `ws_close`, `ws_trip`, `converter_start` | jednorazowe | dach członu 2 | |
| `door_chime`, `door_warning`, `door_locked` | jednorazowe | drzwi | odblokowanie, sygnał zamykania, blokada |
| `air_release_short`, `air_release_long`, `emergency` | jednorazowe | wózki / sprężarka / kabina | luzowanie, osuszacz, hamowanie nagłe |
| `beep`, `joint_hit`, `parking_release`, `parking_apply`, `mg_brake` | jednorazowe | kabina / wózki | test czuwaka, styk szyn, hamulec postojowy, szynowy |

Wskazówki: pętle tnij przy stałej prędkości i stałym obciążeniu, 5–15 s, z przenikaniem końca w początek
(`tools/audio_process.py` → funkcje `loop`, `flatten`, `detransient`); poziom ok. −20 dBFS RMS. Przy `roll_int_*`
zachowaj **wspólne** wzmocnienie dla całego zestawu (różnice głośności między prędkościami są informacją).
Źródła i licencje: `assets/audio/ZRODLA.md`.

## Narzędzia
```
g++ -O2 -std=c++17 -Ithird_party/miniaudio -Ithird_party/stb tools/audio_decode.cpp -o build/audio_decode -ldl -lpthread -lm
build/audio_decode nagranie.mp3 nagranie.wav            # MP3/FLAC/WAV/OGG -> WAV 48 kHz
python3 -I tools/audio_demux.py film.ogv dzwiek.ogg     # ścieżka Vorbis z .ogv; .mov (Commons) -> .mp3
python3 -I tools/audio_process.py KATALOG_WAV assets/audio/samples   # obróbka (wycięcia w skrypcie)
python3 -I tools/audio_spec.py plik.wav plik.png [t0 t1 fmax]       # spektrogram do oceny
```
**Render offline** (bez karty dźwiękowej, deterministycznie): `--set audio_render=plik.wav`, np.
```
R="./build/er75sim --headless --width 320 --height 180 --quality low --dt 0.0333"
$R --frames 2400 --set quickstart=1 --set camera=cab --set audio_render=shots/demo_rozruch.wav
$R --frames 2250 --set autostart=1 --set autopilot=1 --set camera=cab --set s=3800 --set audio_render=shots/demo_przyspieszanie_kabina.wav
$R --frames 540 --set autostart=1 --set autopilot=1 --set camera=trackside --set s=3800 --set speed=125 --set audio_render=shots/demo_przejazd_zewn.wav
```

## Jak nagrać prawdziwy ER75 telefonem (żeby podmienić syntezę)
Sprzęt: telefon w trybie dyktafonu **bez redukcji szumów** (np. aplikacja z zapisem WAV/FLAC, wyłączona
„poprawa mowy”), osłona od wiatru (skarpetka/gąbka), tryb samolotowy (brak brzęczenia GSM). Nie dotykaj telefonu
w trakcie, opisz każde nagranie (godzina, prędkość z GPS, miejsce). Nagrywaj tylko tam, gdzie wolno; bez rozmów ludzi.
1. **W kabinie / tuż za kabiną (przedział nad wózkiem napędnym)**, telefon na podłodze lub przy ścianie:
   - ruszanie pełną siłą 0 → 100 km/h (cała sekwencja, 60–90 s) — to da wzór falownika i „schodki”;
   - jazda ze **stałą prędkością** 40, 60, 80, 100, 120, 140, 160 km/h — po 20–30 s każda, raz z napędem, raz na wybiegu;
   - hamowanie ED 120 → 0 (30–60 s) i dohamowanie EP z piskiem przy zatrzymaniu;
   - postój: przetwornica + wentylacja (30 s), praca sprężarki od włączenia do wyłączenia i przedmuch osuszacza.
2. **W przedziale pasażerskim nad wózkiem tocznym (Jacobsa)**: 30 s przy 60 i 120 km/h — czyste toczenie.
3. **Na peronie, 3–5 m od krawędzi** (statyw/ławka): przyjazd, postój z klimatyzacją (60 s), sygnał zamykania drzwi
   i praca drzwi (blisko drzwi), odjazd do zniknięcia. Osobno: **przejazd bez zatrzymania** 100–160 km/h.
4. **Syrena**: z peronu, 20–50 m od czoła, kilka sygnałów długich (≥ 2 s) — ton wysoki i niski osobno, jeśli się da.
5. **Kabina, czynności**: bateria, podniesienie pantografu (słychać sprężarkę pomocniczą i stuk ślizgacza), WS,
   rozruch przetwornicy, przełączniki, nastawnik po pozycjach, kurek hamulca, brzęczyk CA/SHP — po 2–3 powtórzenia
   z ciszą 2 s między nimi.
Dalej: `audio_decode` → wycięcie w `audio_process.py` → plik o nazwie z tabeli w `assets/audio/samples/`.
