# Mazovian Railway — symulator EZT ER75

Symulator elektrycznego zespołu trakcyjnego **ER75 (Stadler FLIRT) Kolei Mazowieckich** na fikcyjnym
torze próbnym przy zakładzie Stadler w Siedlcach.

Gra działa na własnym silniku w C++20 i OpenGL 4.6. Ma:
- realistyczną procedurę uruchomienia (bateria, pantograf, wyłącznik szybki, przetwornica, sprężarka, hamulce);
- poradnik krok po kroku z podświetlaniem sterowników na żółto;
- skróty klawiszowe do wszystkich czynności.

## Pojazdy i nowości
- **ER75 FLIRT** (Koleje Mazowieckie) i **Siemens Vectron X4E** z własną procedurą rozruchu i prawdziwymi dźwiękami.
- **Wagony PKP Intercity 158A / 159A** (H. Cegielski – FPS) za Vectronem: 0–6 wagonów do wyboru w menu (wiersz *WAGONY*).
  Drzwi odskokowo-przesuwne z blokadą, hamulec zespolony każdego wagonu (fala hamowania, luzowanie ~17 s),
  dźwięki jazdy, hamowania i piszczenia tarcz z nagrań (CC BY – źródła w `assets/audio/samples/x4e/ZRODLA.txt`).
- **Tryb pieszy** (klawisz **6**): WSAD, Shift – bieg, Spacja – skok, PPM – rozglądanie. Najedź na drzwi i kliknij
  LPM – menu *Otwórz / Zamknij / Wejdź do kabiny / Anuluj*.

## Gałęzie repozytorium
- **`windows`** (domyślna) – gotowa gra dla Windows: `MazovianRailway.exe` + `assets` + `shaders`, budowana automatycznie.
- **`linux`** – kod źródłowy (ta gałąź). Każde wypchnięcie tutaj buduje nową wersję Windows i odświeża gałąź `windows`.

## Windows
Pobierz gałąź **`windows`** (Code → Download ZIP), rozpakuj i uruchom **`MazovianRailway.exe`**. Uruchom `MazovianRailway.exe` (wymagana karta z OpenGL 4.3+, zalecany 4.6). Dziennik: `log.txt` obok gry.

Budowanie na Windows (MSYS2, powłoka *MINGW64*):
```
pacman -S mingw-w64-x86_64-gcc make
make -j8          # -> build/MazovianRailway.exe (statycznie, bez dodatkowych DLL)
```

## Budowanie (Linux)
Potrzebne: `g++` z C++20 oraz biblioteki `libX11`, `libEGL` i `libOpenGL` (np. pakiety `libx11-dev` i `libegl-dev`).
```
make -j8          # wersja release  -> build/er75sim
make -j8 DEBUG=1  # wersja debug
```
Biblioteki zewnętrzne (ImGui, cgltf, stb, glm, miniaudio) są w `third_party/`. Dźwięk (ALSA/PulseAudio) jest
ładowany dynamicznie — bez karty dźwiękowej gra działa po cichu.

## Uruchomienie
```
./build/er75sim                    # okno 1600x900, ekran startowy
./build/er75sim --fullscreen       # pełny ekran
./build/er75sim --quality medium   # low | medium | high | ultra
./build/er75sim --help             # wszystkie opcje
```
Uruchamiaj z katalogu projektu, bo gra szuka katalogów `assets/` i `shaders/` obok siebie.

## Najważniejsze klawisze
| Klawisz | Działanie |
|---|---|
| **B / K** | bateria / klucz kabiny |
| **P / Shift+P** | pantograf góra / dół |
| **W / Shift+W** | wyłącznik szybki załącz / wyłącz |
| **O / C** | przetwornica / sprężarka |
| **L** | światła czołowe |
| **R / Shift+R** | kierunek przód / tył |
| **N** | hamulec postojowy |
| **Num − / Num +** | kurek hamulca: luzowanie (jazda) / hamowanie |
| **Strzałki ↑↓ lub A / D** | nastawnik: jazda / hamowanie |
| **Spacja** | czuwak (co ~60 s jazdy i przed semaforami — SHP) |
| **[ / ] / Shift+[** | drzwi lewe / prawe / zamknij |
| **H** | syrena |
| **Backspace** | hamowanie nagłe |
| **Ctrl+Shift+S** | szybki rozruch (wszystko automatycznie) |
| **1–5** | kamery: kabina, orbita, pościgowa, przy torze, swobodna |
| **Tab** | druga kabina |
| **F1 / F2 / F3** | pomoc / poradnik / statystyki |
| **M** | mapa |
| **F11 / F12** | pełny ekran / zrzut ekranu |
| **Esc** | pauza |

Myszą: **PPM** (przytrzymaj) — rozglądanie się, **LPM** — klikanie sterowników w kabinie, **kółko** — zmiana
pozycji dźwigni lub zoom. Klawisze zmienisz w *Ustawieniach* (zapis do `er75_klawisze.cfg`).

## Poradnik
W menu wybierz **„Poradnik: uruchomienie ER75”**. Poradnik ma 17 kroków:
1. wejście do kabiny;
2. bateria i klucz;
3. kontrola napięć;
4. pantograf, WS, przetwornica, sprężarka;
5. światła, kierunek, hamulec postojowy, PG 5 bar, drzwi, test czuwaka;
6. ruszenie i zatrzymanie przy wskaźniku **W4** na stacji *Siedlce Zakład*.

Kolejny sterownik **świeci na żółto**, a panel wyjaśnia, *dlaczego* go używamy. Krok zalicza się sam po
wykonaniu czynności. **PgDn** pomija krok, a **PgUp** cofa.

Pełny opis sterowania i procedury jest w [docs/STEROWANIE.md](docs/STEROWANIE.md). Architektura silnika:
[docs/ARCHITEKTURA.md](docs/ARCHITEKTURA.md), renderer: [docs/RENDERER.md](docs/RENDERER.md),
świat: [docs/SWIAT.md](docs/SWIAT.md).
