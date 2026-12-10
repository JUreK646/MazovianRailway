# Eksport ER75 z Blendera → `er75.glb` (agent G4)

Pliki w tym katalogu:

| plik | co |
|---|---|
| `er75.glb` | pełny model 1:1 (nadwozie, wnętrze, kabiny ze sterownikami), ~1.25 mln trójkątów rysowanych |
| `er75_lod1.glb` | LOD do oddali: tylko nadwozie + wózki + pantografy (z animacją), ~0.28 mln trójkątów |
| `er75_manifest.json` | opis wszystkich węzłów funkcyjnych (pozycje, osie, zakresy, opisy PL, tabela pantografu) |

## Jak wyeksportować ponownie

Eksport robi się **zawsze w tle**, na kopii w pamięci. Skrypt nigdy nie zapisuje `ER75_FLIRT.blend`.

```bash
cd ER75_Sim
BL=$(realpath ../ER75_FLIRT.blend)
flatpak run --command=blender org.blender.Blender -b "$BL" \
    --python "$(realpath tools/blender_export_er75.py)" -- \
    --decimate 1 --lod1 "$(realpath assets/models/er75_lod1.glb)"
python3 -I tools/verify_er75_glb.py assets/models/er75.glb      # kontrola (-v = pełna lista CTL/IND)
```

Ścieżki muszą być **bezwzględne**, bo flatpak nie widzi katalogu bieżącego ani `/tmp`. Cały przebieg trwa ok. 10 s.

Opcje skryptu (po `--`):

- `--out`, `--manifest`: pliki wynikowe. Domyślnie `assets/models/er75.glb` i `er75_manifest.json`.
- `--save-blend PLIK`: zrestrukturyzowana scena do podglądu. Domyślnie `tools/ER75_eksport.blend`.
- `--decimate 1`: redukcja tam, gdzie jej nie widać:
  - wózki i zestawy kołowe 50%;
  - czoła `A2_Kabina_*` 50% (`--nose-ratio`).
- `--seat-mode none|dissolve|collapse`: fotele. Domyślnie `none`, bo decymacja psuje granice materiałów na tapicerce.
- `--lod1 PLIK`: dodatkowy plik LOD1. Proporcje decymacji ustawiają `--lod1-big/--lod1-mid/--lod1-small`.

Narzędzia pomocnicze:

- `tools/inspect_er75.py`: zrzut obiektów, kolekcji i tekstów sceny, tylko odczyt.
- `tools/verify_er75_glb.py`: parser GLB bez Blendera.

## Co robi skrypt (kolejność ma znaczenie)

1. **Zbiór eksportu.** Brane są kolekcje A1–A5, B2–B4, C1, C2. Pomijane są:
   - kamery, światła Blendera i kursory;
   - `BP_*`, `SC_Grunt` i `*BACKUP*`;
   - tor: `A3_Szyny`, `A3_Podklady`, `A3_Tluczen`.

   Następnie skrypt:
   - zamienia tekst `B3_WC_Napis` na siatkę;
   - stosuje modyfikatory, przy czym wspólne siatki zostają wspólne (instancjonowanie glTF).
2. **Materiały.**
   - `ER75_Lakier`, `W_Fotel_Tkanina` i `W_Podloga` dostają prosty Principled o tej samej nazwie. Silnik odtwarza je po nazwie.
   - Pozostałe materiały: niewspierane węzły są odłączane, a obraz jest podpinany bezpośrednio do Base Color lub Emission.
   - Szyby (`*Szyba*`, `*Szklo*`, `C1_Klosz`) mają `alphaMode = BLEND` i alfę 0.22–0.55.
3. **Livery.** Każda siatka, która ma ściany z `ER75_Lakier`, dostaje drugi kanał UV (`TEXCOORD_1`) = (X, Z) świata Blendera. Jest liczony **przed** zmianą rodziców. Jeśli brak `TEXCOORD_0`, tworzony jest taki sam kanał 0.
   - W praktyce dotyczy to `A1_Pudlo_C1..C4`. Okna i drzwi mają slot `ER75_Lakier`, ale nie mają ścian z tym materiałem.
4. **Pantografy.**
   - Klucz `podniesienie` 0→1 w klatkach 0..60 przy 30 fps, czyli 2.0 s.
   - Przekształcenia sterowane driverami są wypalane do klatek kluczowych ramion, a sterowniki usuwane.
   - Każde ramię dostaje ścieżkę NLA nazwaną `PANTO_n_Podnies`. Eksport w trybie `NLA_TRACKS` daje dokładnie 2 klipy.
5. **Drzwi.**
   - `A5_Drzwi_N_Ym|Yp` rozcinane po częściach luźnych na skrzydła `DOOR_C{człon}_{nr}_{Ym|Yp}_{a|b}`. Skrzydło `a` jest od strony −X.
   - Szyba z ramką jest dzieckiem `…_Szyba`.
   - Środkowa uszczelka jest dzielona po X.
   - Rama obwodowa zostaje jako `A5_DrzwiRama_N_Ym|Yp`.
6. **Światła.**
   - `A2_Swiatla_A/B` rozcinane na `LGT_Czolowe_*` (białe dolne), `LGT_Gorne_*` i `LGT_Koncowe_*` (matryce czerwone, ujednolicone do `ER75_Swiatlo_Czerwone`).
   - Oprawy, klosz i tło zostają w `A2_Swiatla_*`.
   - `C1_Wyswietlacz_*` → `LGT_Wyswietlacz_*`.
   - `B3_Linia_Swiatla_*` → `LGT_Wnetrze_C1..C4`.
7. **Sterowniki kabiny.** Części luźne siatek `C2_Sterowniki_A` i `C2_Przyrzady_A` są dopasowywane do pozycji zapisanych w `C2_sterowniki.py`/`C2_przyrzady.py`. Dopuszczalny błąd to 6 mm. Dopasowane części są wycinane do węzłów `CTL_*`, `IND_*` i `SCR_*`:
   - początek węzła = oś obrotu albo środek przycisku;
   - dla kabiny B: ta sama siatka, macierz = (B·A⁻¹)·M_A;
   - wskazówki manometrów są obrócone do pozycji 0 (spoczynek = wartość minimalna);
   - nadrukowane słupki w teksturze `C2_wskazniki_slupkowe` są zamalowane. Zamiast nich są paski LED `IND_Napiecie`/`IND_Prad` skalowane w osi Y.
8. **Wózki.**
   - `BogieN` bez obrotu, na wysokości główki szyny.
   - `BogieN_Rama` i `BogieN_WS1/WS2` z początkiem w środku osi i bez obrotu. Obrót wózka 5 jest wypalony w kopii siatki zestawu.
   - Mieszki `A1_Mieszek_P1..3` i osłony dachowe `A1_Oslona_Dachowa_P1..3` są dziećmi `Bogie2..4`.
9. **Hierarchia.**
   - `ER75 → Car1..4 → CarN_Ext / CarN_Int`; `CAB_A` jest w `Car1_Int`, `CAB_B` w `Car4_Int`.
   - Przydział obiektów do członu odbywa się według środka bbox w X; granice członów to ±16.138 i 0.
   - Do `CAB_*` trafiają C2/B2: pulpit, fotel, ściany kabiny, sterowniki i kamera.
   - Skrypt sprawdza, że transformacje światowe po zmianie rodziców się nie zmieniły (0 błędów).
10. **Eksport glTF.** Ustawienia:
    - GLB, +Y w górę, apply modifiers;
    - extras (właściwości obiektów);
    - tangenty, bez kolorów wierzchołków, bez kamer i świateł, bez Draco;
    - obrazy JPEG q90, a PNG tam, gdzie potrzebna alfa.

## Uwagi dla programisty gry (G3)

- **Układ.** glTF Y w górę. `(x, y, z)_gl = (X, Z, −Y)_blender`. Strona `Ym` to +Z glTF, `Yp` to −Z glTF.
- **Sterowniki `CTL_*_A/B`.**
  - Extras węzła: `typ`, `os` (oś w lokalnej przestrzeni węzła glTF), `kat_min`/`kat_max` (stopnie, kąt względem pozy spoczynkowej), `skok` (m, przyciski: przesuw wzdłuż `os`), `opis`, `pozycje` (nazwane kąty), `tryb`, `kabina`, `zrodlo`.
  - Dodatni kąt wokół `os` to obrót zgodny z ruchem wskazówek zegara **patrząc od maszynisty**. Dla pokręteł na półkach: patrząc z góry.
  - `CTL_Nastawnik` ma `os = [0,0,1]`: dodatni kąt to dźwignia od siebie, czyli jazda; ujemny to do siebie, czyli hamowanie.
  - Pivot obrotu = początek węzła, więc wystarczy `setRotation(rest * angleAxis(kąt, os))`.
- **Wskaźniki.**
  - `IND_Predkosc/PG/ZG/CH`: `tryb = "wskazowka"`. W pliku spoczynek = 0. Kąt = (w − wartosc_min)/(wartosc_max − wartosc_min) · 270° wokół `os`.
    - zakresy: 0–160 km/h, 0–10 bar;
    - PG – czerwona, ZG – biała wskazówka na tym samym manometrze.
  - `IND_Napiecie` i `IND_Prad`: `tryb = "slupek"`. Skaluj lokalną oś Y:
    - `s = U/4 kV` (0..1);
    - `s = I/1000 A` (−1..1).

    W pliku skala Y = 0.001, czyli pusty słupek.
  - `SCR_TFT1/2`: osobne siatki ekranów, np. do podmiany tekstury lub emisji.
- **Pantograf.** Klip `PANTO_n_Podnies`: t=0 opuszczony (głowica 4.150 m), t=2.0 s maksymalnie podniesiony (6.158 m). Zależność jest prawie liniowa, ale **interpoluj tabelę** `pantografy[].tabela_t_wysokosc`. Przewód 5.60 m odpowiada t ≈ 1.401 s.
- **Drzwi.** Skrzydła mają początek w środku skrzydła. Otwieranie zgodnie z ARCHITEKTURA.md, wartości są w extras:
  - `odsuniecie` 0.04 m na zewnątrz (+Z dla Ym, −Z dla Yp);
  - potem `przesuw` ±0.65 m w X: `a` → −X, `b` → +X.

  Węzły `…_Szyba` są dziećmi i poruszają się same.
- **Światła `LGT_*`.** To siatki **świecących** elementów: emisyjne materiały `*Swiatlo*`/`*LED*`. Zgaszenie = `setVisible(węzeł, false)`, wtedy oprawa zostaje. W extras: `kierunek`, `kolor` i pozycje `lampy` (lokalnie). W manifeście pozycje są w modelu.
- **Kamera.** `CAM_Maszynista_A/B`: pusty węzeł na wysokości oczu (Y = 2.35 m). Patrzy wzdłuż **lokalnego −X**, dla B obrócony o 180°. Sugerowane pochylenie −22.8°, FOV poziomy z Blendera 96.7°.
- **Wózki.** Zestaw kołowy obraca się wokół lokalnej osi Z (glTF), kąt = droga / promień. Promień: napędowe 0.43 m, Jakobsa 0.375 m.
- **Kamera startowa.** W startowym `game.cpp` kamera swobodna (−30, 3, 18) z yaw −0.5 patrzy w +Z, czyli **od** pociągu. Yaw ≈ 3.64 pokazuje skład.
