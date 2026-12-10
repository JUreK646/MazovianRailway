# Mazovian Railway — wersja Windows

Symulator kolejowy: **EZT ER75 FLIRT** (Koleje Mazowieckie) oraz **Siemens Vectron X4E** z wagonami **PKP Intercity 158A / 159A**
na torze próbnym pod Siedlcami. Własny silnik (C++20, OpenGL 4.6).

## Uruchomienie
1. **Code → Download ZIP** (albo `git clone`), rozpakuj w dowolnym folderze.
2. Uruchom **`MazovianRailway.exe`** (katalogi `assets` i `shaders` muszą leżeć obok).
3. Wymagana karta graficzna z **OpenGL 4.3+** (zalecany 4.6) i aktualny sterownik. Dziennik błędów: `log.txt` obok gry.

## Najważniejsze klawisze
| Klawisz | Działanie |
|---|---|
| **B / K** | bateria / klucz kabiny |
| **P / Shift+P** | pantograf góra / dół |
| **W / Shift+W** | wyłącznik szybki załącz / wyłącz |
| **O** | ER75: przetwornica · Vectron: wybór systemu DC 3 kV |
| **R / Shift+R** | kierunek przód / tył |
| **N** | hamulec postojowy |
| **↑ ↓ (A / D)** | nastawnik: jazda / hamowanie |
| **Num − / Num +** | zawór hamulca zespolonego |
| **[ / ]** | drzwi lewe / prawe, **\\** zamknij |
| **H / G** | syrena ton wysoki / niski |
| **Spacja** | czuwak / SHP |
| **1–6** | kamery: kabina, orbita, pościgowa, przy torze, swobodna, **pieszo** |
| **F1** | pełna lista skrótów |

**Pieszo (6):** WSAD, Shift – bieg, Spacja – skok, PPM – rozglądanie. Najedź na drzwi wagonu lub kabiny i kliknij LPM –
menu *Otwórz / Zamknij / Wejdź do kabiny / Anuluj*.

## Źródła
Kod źródłowy: gałąź **`linux`** tego repozytorium. Ta gałąź (`windows`) jest budowana automatycznie.
Autorzy nagrań dźwięków (CC BY): `assets/audio/samples/x4e/ZRODLA.txt`.
