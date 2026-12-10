# ER75 Symulator — architektura własnego silnika

C++20 · OpenGL 4.6 core · własna warstwa platformy (Linux: Xlib + EGL; Windows: do dopisania Win32+WGL z tym samym API)
Budowanie: `make -j8` (bez CMake, bez zależności systemowych poza libX11/libEGL/libOpenGL). Zależności w `third_party/`
(ImGui 1.91.9, cgltf 1.15, stb, glm 1.0.1, miniaudio 0.11.22).

## Moduły i właściciele

| Katalog | Co | Właściciel |
|---|---|---|
| `src/core/` | platforma (okno, EGL, wejście, czas), log | koordynator |
| `src/main.cpp`, `Makefile` | pętla główna, opcje CLI | koordynator |
| `src/gfx/`, `shaders/` | renderer (API: `gfx/renderer.h`) | **G1** |
| `src/assets/` | glTF → graf węzłów, animacje, picking (API: `assets/model.h`) | **G1** (rozbudowa) |
| `src/world/` | tor testowy, teren, sieć trakcyjna, perony, semafory, mapa (API: `world/world.h`) | **G2** |
| `src/sim/`, `src/game/`, `src/audio/` | symulacja ER75, kabina, poradnik, skróty, kamery, HUD, dźwięk (API: `game/game.h`) | **G3** |
| `assets/models/` (+ Blender) | eksport składu z Blendera: `er75.glb` + `er75_manifest.json` | **G4** |
| `src/ui/` | integracja ImGui (czcionki Noto z polskimi znakami) | koordynator |

Zasada: **nie zmieniaj sygnatur w nagłówkach‑kontraktach** (`renderer.h`, `model.h`, `world.h`, `game.h`, `platform.h`, `input.h`).
Dodawanie nowych metod/pól jest OK, jeśli nie psuje istniejących wywołań. Kod musi się kompilować `-Wall -Wextra` bez ostrzeżeń.

## Układ współrzędnych
- Świat: prawoskrętny, **Y w górę**, metry. Tor: parametr `s` [m] (długość łuku).
- Model `er75.glb` (glTF): Blender X → glTF X (oś pociągu, kabina A po −X), Blender Z → glTF Y, Blender Y → glTF −Z.
  Z = 0 w Blenderze (główka szyny) → Y = 0 w modelu.

## Konwencja nazw w `er75.glb` (eksport G4, używa G3)
```
ER75                         korzeń (początek układu = środek składu, wysokość główki szyny)
├─ Car1..Car4                pusty węzeł w połowie między czopami wózków członu (Y=0), bez obrotu
│   ├─ CarN_Ext              nadwozie, okna, drzwi, dach, (kabina z zewnątrz)
│   └─ CarN_Int              wnętrze (fotele, podłogi, sufity...) — do wyłączania z daleka
│   (Car1 i Car4 zawierają też CAB_A / CAB_B: pulpit, fotel, sterowniki)
├─ Bogie1..Bogie5            środek wózka na wys. główki szyny; dzieci: rama + BogieN_WS1/WS2 (zestawy kołowe, oś obrotu = lokalna Z)
│                            mieszki przejść (harmonijki) są dziećmi wózków Jacobsa (Bogie2..4)
```
Pozycje wózków w Blenderze (X): −32.185, −16.138, 0, 16.138, 32.185. Środki członów: −24.1615, −8.069, 8.069, 24.1615.
Długość między sprzęgami 74.278 m (sprzęg A: X −37.139, sprzęg B: X +37.139).

Węzły funkcyjne (dokładne nazwy; `_A` = kabina A po −X, `_B` = kabina B po +X):
- Pantografy: `PANTO_1` (człon 2), `PANTO_2` (człon 3); klipy animacji `PANTO_1_Podnies`, `PANTO_2_Podnies`
  (t=0 opuszczony, t=koniec maks. podniesiony do 6.16 m; gra próbkuje czas wg wysokości przewodu jezdnego).
- Drzwi: skrzydła `DOOR_C{człon}_{nr}_{Ym|Yp}_{a|b}` (a = skrzydło od strony −X). Otwieranie proceduralne w grze:
  odsunięcie na zewnątrz 0.04 m, przesuw 0.65 m wzdłuż X od osi drzwi.
- Światła: `LGT_Czolowe_A/B` (2 dolne białe), `LGT_Gorne_A/B` (górne), `LGT_Koncowe_A/B` (czerwone), `LGT_Wnetrze_C1..C4`,
  `LGT_Wyswietlacz_A/B` (tablica kierunkowa).
- Kamera maszynisty: `CAM_Maszynista_A/B` (pusty węzeł w punkcie oczu, patrzy w stronę −X dla A).
- Sterowniki w kabinie (węzeł = oś obrotu / kierunek wciśnięcia; extras JSON: `typ`, `os`, `kat_min`, `kat_max`, `skok`, `opis`):
  `CTL_KluczKabiny`, `CTL_Bateria`, `CTL_PantografGora`, `CTL_PantografDol`, `CTL_WSZal`, `CTL_WSWyl`,
  `CTL_Przetwornica`, `CTL_Sprezarka`, `CTL_Swiatla`, `CTL_Kierunek`, `CTL_HamPostojowy`, `CTL_Nastawnik`,
  `CTL_ZaworHamulca`, `CTL_Czuwak`, `CTL_Syrena`, `CTL_DrzwiL`, `CTL_DrzwiP`, `CTL_DrzwiZamknij`,
  `CTL_Wycieraczki`, `CTL_Oswietlenie` — każdy z sufiksem `_A` i `_B`.
- Wskaźniki: `IND_Predkosc`, `IND_PG` (przewód główny), `IND_CH` (cylinder hamulcowy), `IND_Napiecie`,
  ekrany `SCR_TFT1`, `SCR_TFT2` — z sufiksem `_A`/`_B`.
- `assets/models/er75_manifest.json` opisuje to wszystko (pozycje, osie, zakresy kątów, opisy PL).

Materiały specjalne (renderer rozpoznaje po nazwie, patrz `assets/model.cpp`):
`ER75_Lakier` → LiveryBody (uv1 = (X_blender, Z_blender) — G4 eksportuje drugi kanał UV),
`*Szyba*`/`*Szklo*` → Glass, `W_Fotel_Tkanina` → Fabric, `W_Podloga` → SpeckleFloor, `*Swiatlo*`/`*LED*` → emisja.

## Testy automatyczne (bez okna)
```
./build/er75sim --headless --width 1600 --height 900 --frames 90 --dt 0.0333 \
   --screenshot shots/test.png --set camera=ext34 --set time=14
```
Każdy agent pracuje w **swojej kopii** projektu (`../ER75_Sim_GX`, `third_party` i `assets` to dowiązania
do głównego projektu) i buduje `make -j6`. Koordynator scala moduły do głównego drzewa.
