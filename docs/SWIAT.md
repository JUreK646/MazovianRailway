# Świat — „Tor próbny Siedlce” (G2)

Fikcyjny tor próbny obok zakładu Stadler Polska w Siedlcach. Kod: `src/world/**`, kontrakt `src/world/world.h`.
Cały świat jest proceduralny: nie wczytuje plików poza czcionką `assets/fonts/NotoSans-Bold.ttf` (napisy na tablicach).
Budowa trwa ok. 1.5 s (wątki dla terenu, lasu i mapy).

## Układ toru („lasso”)
Grywalna ścieżka to **jeden ciągły `Track`**:
- `s ∈ [0, 502.3)`: tor odstawczy (tor 1 zajezdni). Zaczyna się przy kozle oporowym w hali postojowej, prowadzi łukiem R 300 i rozjazdem Rz 60E1‑500‑1:12 na pętlę.
- `s ∈ [502.3, 12058.8)`: pętla o długości 11 556.5 m, jazda przeciwnie do ruchu wskazówek zegara.
- Po `length()` jazda trwa dalej od `loopStartS()` = 502.3.

`sample()`, `speedLimitKmh()` i `electrified()` same zawijają `s`. **Do porównań z pozycjami stacji i semaforów używaj `wrapS(s)`, nie `fmod(s, length())`.** Kilometraż na słupkach to po prostu `s/1000`.

| element | s początku [m] | opis |
|---|---|---|
| S1b | 502 | prosta płd. (Siedlce Zakład, przejazd 1) |
| C1 | 1252 | łuk SE R 1200, przechyłka 100 mm, klotoidy 130 m |
| S2 | 3267 | prosta wsch. (Mazowsze Test Wschód) |
| C2 | 3817 | łuk NE R 1300, 95 mm |
| S3a | 5979 | prosta płn. |
| łuk S | 6129–6730 | R 1400 w prawo / prosta 70 m (most 1) / R 1400 w lewo, 80 mm |
| S3b | 6730 | przejazd 2 |
| C3 | 6987 | łuk NW R 1200, 100 mm (most 2) |
| S4 | 9001 | prosta zach. (Mazowsze Test Zachód) |
| C4 | 9693 | łuk SW R 1200, 100 mm |
| S1a | 11708 | do rozjazdu (koniec pętli 12058.8 = s 502.3) |

- Pochylenia: profil wg terenu, wygładzony, maks. 2.5 ‰ (limit w kodzie 7.5 ‰). Perony i rozjazd leżą poziomo.
- Domknięcie pętli liczone numerycznie: błąd 0.0000 m, kąt 2π.
- Tablica próbek co 0.5 m po długości łuku **3D** (reparametryzacja). `pos` to środek toru na wysokości główki szyny.
- `up` uwzględnia przechyłkę (obrót wokół osi toru). `curvature` jest dodatnia w lewo, `grade` = dy/ds.
- Szyny 60E1 z pochyleniem 1:40. Oś szyny ±0.7575 m, rozstaw 1435 mm mierzony 14 mm pod główką.

### Start pociągu
- `World::trainStartS()` = **215.0**: czoło pociągu, tył na 140.7. Skład stoi tuż przed bramą hali (hala kończy się na s = 130).
- `World::trainStartDirection()` = **+1**: jazda w stronę rosnącego `s`, ku pętli.
- Kabina wiodąca patrzy na semafor **M** (s = 305), który pokazuje S10 (zielone + dolne pomarańczowe: 40/60 przez rozjazd, następny wolna droga).

## Stacje (`Track::stations()`)
| stacja | peron s | stopS (W4) | strona |
|---|---|---|---|
| Siedlce Zakład | 652–852 | 840 | +1 (prawa) |
| Mazowsze Test Wschód | 3442–3642 | 3630 | +1 |
| Mazowsze Test Zachód | 9242–9442 | 9430 | −1 (lewa) |

Każdy peron ma:
- 200 m długości, 0.76 m nad główką szyny, krawędź 1.725 m od osi;
- płyty chodnikowe, jasną krawędź i żółtą linię bezpieczeństwa;
- wiatę 36 m (szklana ściana tylna), ławki, kosze i balustradę;
- latarnie co 24 m (`PointLight` nocą, najbliższe 24);
- tablice z nazwą (granat, białe litery, obustronne) i wskaźnik W4 na `stopS`.

Za peronem teren jest podsypany, więc peron nie stoi na murze.

## Semafory (`Track::signals()`, posortowane po s)
`type`: 0 SBL, 1 wjazdowy, 2 wyjazdowy, 3 wyjazdowy z zajezdni. `plate` = napis na tabliczce. Wszystkie stoją po prawej stronie.

| s | nazwa | typ |
|---|---|---|
| 305 | Siedlce Zakład M | 3 (5 komór) |
| 887 | Siedlce Zakład F | 2 |
| 1940 | SBL 19 | 0 (3 komory) |
| 2992 | Mazowsze Test Wschód A | 1 |
| 3677 | Mazowsze Test Wschód F | 2 |
| 5382 | SBL 55 | 0 |
| 7087 | SBL 71 | 0 |
| 8792 | Mazowsze Test Zachód A | 1 |
| 9477 | Mazowsze Test Zachód F | 2 |
| 10558 | SBL 107 | 0 |
| 11639 | Siedlce Zakład A | 1 |

Kody `aspect`: 0 S1 (czerwone), 1 S2 (zielone), 2 S5 (pomarańczowe), 3 S10 (zielone + dolne pomarańczowe), 4 S13 (2× pomarańczowe), 5 Sz (czerwone + migające białe).

**Samoczynna blokada liniowa.** `World::setTrainPosition(frontS, rearS)` wołaj co klatkę, a `World::update(dt)` przelicza stan:
- odstęp za semaforem zajęty przez pociąg (punkty co 4 m od tyłu do czoła) → S1;
- semafor przed semaforem wskazującym S1 → S5;
- w pozostałych przypadkach → S2.

M ma przebieg tylko wtedy, gdy pociąg stoi przed nim na torze odstawczym. Po wyjeździe pokazuje S1.

`setStopAtStations(true)` (domyślnie wyłączone): semafor wyjazdowy pokazuje S1, aż pociąg postoi 20 s przy peronie.

Lampy rysuje dynamicznie `World::draw`: tarcza emisyjna plus poświata skalowana z odległością (min. kilka pikseli).

## Ograniczenia prędkości (`Track::speedLimits()`)
| s | km/h | powód |
|---|---|---|
| 0–427 | 40 | zajezdnia (łuk R 300) |
| 427–502 | 60 | rozjazd 1:12 |
| 502–912 | 100 | stacja Siedlce Zakład |
| 912–3297 | 120 | łuk C1 R 1200 |
| 3297–3787 | 160 | prosta wschodnia |
| 3787–6089 | 140 | łuk C2 R 1300 |
| 6089–6770 | 100 | łuk S + most nad Muchawką |
| 6770–9032 | 120 | łuk C3 R 1200 + most 2 |
| 9032–9664 | 160 | prosta zachodnia |
| 9664–12059 | 140 | łuk C4 R 1200 |

Odcinki 160 km/h krótsze niż 450 m są scalane z sąsiednimi.

Oznakowanie:
- **W8** (biała tablica, czarna liczba = v/10) na początku każdej zmiany;
- **W9** (żółty trójkąt) 700 m przed każdym obniżeniem;
- słupki hektometrowe co 100 m po lewej, kilometrowe co 1 km.

## Sieć trakcyjna
`electrified()` zwraca **true** na całym torze. `contactWireHeight()` = **5.60 m**, mierzone wzdłuż przechylonego `up`, czyli tak samo jak pantograf.
- 207 słupów z dwuteownika na fundamentach. Rozstaw ≤ 60 m, a w łukach `√(3.2R)`.
- Słupy stoją po prawej; przy peronach i w rejonie rozjazdu po lewej. Omijają mosty, przejazdy i semafory.
- Wysięgnik rurowy: izolatory kołpakowe, zastrzał, rura odciągowa i ramię odciągowe.
- Zygzak przewodu jezdnego: ±0.25 m na prostych, w łukach na zewnątrz.
- Lina nośna 1.4 m wyżej, ze zwisem; wieszaki co ~9 m.
- Ciężary naprężające co 24 słup. Tabliczki z numerami słupów.
- W hali przewód jest podwieszony do kratownic na 5.6 m. Tor 2 w hali też ma sieć.

## Świat
- **Teren**: 6×6 km, siatka 8 m, kafle 400 m z 4 LOD (8/16/40/80 m) i spódnicami.
  - Wokół jest pierścień horyzontu do 16 km.
  - Teren naturalny to łagodny szum (Mazowsze). W pasie 220 m przy torze jest wyrównany, z nasypem ok. 0.6 m.
  - Torowisko ±30 m to osobna siatka wzdłuż toru: ławeczka żwirowa, skarpy 1:1.5, rowy odwadniające, pas kolejowy 14 m.
  - Pod torowiskiem teren ma wycięte otwory, żeby nie było z-fightingu.
- **Powierzchnie**: 13 materiałów `Shading::Terrain`, po jednym na klasę:
  - pobocze, łąka, łąka wilgotna;
  - pszenica, jęczmień, podorywka, kukurydza, ziemniaki, odłóg, buraki, talerzowane;
  - las, plac zakładu.
  - Shader G1 nie używa koloru wierzchołka, więc pola to pasy 16–56 m w blokach 480 m, wyrównane do siatki 8 m. Granice pól pokrywają się z krawędziami trójkątów.
  - `uv1.x` = waga żwiru (ławeczka), `uv1.y` = błoto w rowie.
- **Rzeka Muchawka** z doliną, wodą (materiał gładki) i dwoma mostami blachownicowymi: s 6412–6448 i 7747–7777. Mosty mają przyczółki, skrzydła, koryto tłuczniowe, dźwigary, chodniki i bariery.
- **Drogi** (wstęgi):
  - asfaltowa ul. Fabryczna od bramy zakładu na południe;
  - gruntowa przez przejazd 1 (s 1122: rogatki, sygnalizatory, krzyże św. Andrzeja, płyty) i wieś do przejazdu 2 (s 6859: sygnalizacja bez rogatek);
  - ul. Kolejowa we wsi.
  - Rogatki opadają, a światła migają, gdy pociąg jest < 1.3 km przed przejazdem.
- **Zakład**:
  - hala postojowa 138×18 m (2 tory, kanał rewizyjny, kratownice, lampy, brama rolowana, napis);
  - hale produkcyjne 250 m z napisem „STADLER POLSKA · ZAKŁAD SIEDLCE”, biurowiec, komin;
  - ogrodzenie panelowe;
  - tor 2 hali łączy się rozjazdem 1:9 z podrozjazdnicami.
- **Wieś**: 125 budynków. Domy „kostki” z dachem czterospadowym, domy z dachem dwuspadowym (dachówka), stodoły. Część okien świeci nocą.
- **Drzewa**: 120 tys., instancjonowane. Sosna, świerk, brzoza i dąb/olcha, proceduralnie: pień, gałęzie, kępy kart z maską alfa i sferycznymi normalnymi korony.
  - LOD0 do 150 m. Dalej sprite'y krzyżowe w komórkach 100 m (do 1 km) i 400 m (do 4.2 km).
  - Lasy mają gęsty skraj i rzadsze wnętrze. Są też szpalery przy drogach, olsy nad rzeką, samotne dęby i drzewa w ogrodach.
  - Na ścierniskach leżą baloty słomy.
- **Środowisko**: `environment()` liczy pozycję słońca dla 52.17° N, 22.29° E, 25 sierpnia, CEST.
  - O 13:30 słońce stoi na ~46.6°.
  - `sunColor` jest prawie biały, natężenie 6 aż do horyzontu, wygaszane do −3° (czerwienienie robi renderer G1).
  - Noc: księżyc jako słabe chłodne światło kierunkowe, `exposureEV` +3.5, `skyIntensity` 0.12.
  - Mgła rano (5–9), lekka wieczorem; `turbidity` 2.8, `cloudCover` 0.32.
  - Domyślna pora to 13:30 (`setTimeOfDay`).

## Mapa (`World::drawMap`)
- Podkład: tekstura 1024² (6×6 km) generowana przy budowie. Pastelowe pola, lasy, rzeka, drogi, zabudowa, cieniowanie rzeźby.
- Na podkładzie wektorowo:
  - tor z kreskowaniem kolejowym;
  - perony (granat), semafory w kolorze aspektu;
  - pociąg (żółto‑zielony odcinek od tyłu do czoła ze strzałką kierunku);
  - etykiety stacji i zakładu.
- Kierunek pociągu bierze się z `setTrainPosition` (front/rear), jeśli `trainS` pasuje do zapamiętanego czoła. W przeciwnym razie tył = `trainS − trainLength`.
- **Minimapa** (`full=false`): ~1.7 km szerokości, północ u góry, środek w czole pociągu. Pokazuje kompas, km, znak W8 z bieżącym limitem, najbliższy semafor (aspekt i odległość) oraz najbliższą stację.
- **Pełna mapa** (`full=true`): cały układ, tytuł, legenda, panel „Pociąg”, podziałka 1 km, kompas, znaczniki km. Napisy po polsku.
- Tekstura GL powstaje leniwie przy pierwszym `drawMap` (w wątku renderującym).

## API — dodane metody (bez zmian istniejących sygnatur)
- `Track::loopStartS()`, `Track::wrapS(s)`.
- `Signal::plate`, `Signal::station`, `Signal::type`.
- `World::trainStartS()`, `trainStartDirection()`.
- `nextSignalIndex(s, dir)`, `nextStationIndex(s, dir)`.
- `distanceAlong(a, b)`: z pętli do zajezdni zwraca −1.
- `setStopAtStations(bool)`.
- `builtTriangles()`, `visibleTriangles()`.
- `groundHeight(x, z)`: teren końcowy (z nasypami, rzeką, drogami), np. dla kamery swobodnej.

## Wydajność
- Wszystko jest pocięte na kawałki (tor 250 m, instancje podkładów 50 m, przytwierdzenia 25 m, drzewa 100/400 m, teren 400 m).
- `World::draw` odrzuca kawałki poza ostrosłupem widzenia (test AABB) i wybiera LOD wg odległości do AABB.
- Zakresy LOD:
  - szyny: profil 60E1 do 450 m, uproszczone 450–2600 m;
  - przytwierdzenia do 60 m, podkładki do 150 m, podkłady do 450 m;
  - tłuczeń i torowisko do 3.8 km.
- Pomiar z rendererem G1 (Intel ADL GT2, maszyna współdzielona, 1600×900, High):
  - widoczna geometria świata 0.52–0.67 mln trójkątów w głównym widoku;
  - wszystkie przebiegi łącznie z cieniami i składem ER75: 1.1–1.6 mln;
  - GPU 14–20 ms (ze składem).

## Testy (tylko w kopii G2, `src/game/game.cpp` — nie scalać)
```
./build/er75sim --headless --width 1600 --height 900 --frames 40 --dt 0.0333 --screenshot shots/x.png \
   --set view=driver|side|top|wide|chase|along|cam --set s=1200 [--set dist=30 --set h=6 --set rside=-1 \
   --set dir=-1 --set train=215 --set time=22.5 --set map=mini|full|both|none --set fov=60]
```
- `train` = pozycja czoła modelu ER75 i pozycja przekazywana blokadzie.
- `view=cam` przyjmuje `pos=x,y,z` i `look=x,y,z`.
- Co 30 klatek w logu pojawia się `STAT`.
- Zrzuty w `shots/`: `depot_start`, `platform`, `station`, `night`, `curve_cant`, `curve`, `signal`, `crossing`, `crossing_closed`, `bridge`, `g1_wide`, `fullmap`.
