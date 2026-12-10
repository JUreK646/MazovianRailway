# Renderer ER75 (G1): potok w stylu URP Forward+

OpenGL 4.6 core. Shadery GLSL 4.60 ładowane w czasie działania z `shaders/*.glsl`. Katalog jest szukany w `./shaders`, `../shaders` i obok pliku wykonywalnego. Shadery obsługują `#include "plik"` i definicje wariantów. **F5** (lub `Renderer::reloadShaders()`) przeładowuje wszystkie programy; jeśli kompilacja się nie uda, zostaje stary program.

## Pliki
| Plik | Zawartość |
|---|---|
| `src/gfx/renderer.h` | kontrakt API. Dodane: `RenderSettings`, `settings()`, `setRenderScale()`, `debugUi()`, `reloadShaders()`, `addAmbientVolume()`, `gpuPassTimings()` |
| `src/gfx/renderer.cpp` | zasoby: wspólne bufory VBO/IBO, tekstury, materiały w SSBO, instancje, presety, zrzut ekranu |
| `src/gfx/renderer_frame.cpp` | potok klatki: culling, CSM, klastry świateł, MultiDrawIndirect, wszystkie przebiegi |
| `src/gfx/renderer_env.cpp` | atmosfera, chmury, IBL (irradiancja i prefiltrowane odbicia), LUT BRDF, kolor słońca |
| `src/gfx/renderer_ui.cpp` | okno ImGui `debugUi()` |
| `src/gfx/mesh_opt.cpp` | kolejność trójkątów pod cache wierzchołków (Forsyth) i kolejność pobierania wierzchołków |
| `src/gfx/gl_util.*` | preprocesor shaderów, programy, tekstury, FBO |
| `src/assets/model.cpp` | dokładne sRGB, `KHR_materials_clearcoat` → `params[3]`, normalne liczone, gdy plik ich nie ma |

## Przebiegi (kolejność w `endFrame`)
1. **CPU**
   - Culling sferami (frustum) obiektów i kawałków instancji.
   - Culling małych obiektów (`smallObjectCull`).
   - Grupowanie w paczki `glMultiDrawElementsIndirect` (klucz: wariant shadera, dwustronność, zestaw tekstur). Dane rysowania (macierz, poprzednia macierz, podświetlenie, materiał) trafiają do SSBO; indeks przychodzi w `gl_BaseInstance`.
2. **Cienie słońca (CSM)**
   - 1–4 kaskady w `sampler2DArrayShadow` D32F.
   - Stabilne kaskady: sfera wokół wycinka frustum i przyciąganie do teksla.
   - Depth clamp (pancaking), slope bias i normal offset w shaderze.
   - Kaskady 3 i 4 są odświeżane na zmianę (`shadowStagger`).
   - Culling rzucających cień per kaskada:
     - pomijane obiekty mniejsze niż 1.5 / 4 / 8 teksli kaskady;
     - `Terrain` i `Ballast` nie rzucają cieni;
     - obiekty zamknięte w objętości wnętrza, w której nie ma kamery, rzucają cień tylko w kaskadzie 0.
3. **Cienie reflektorów** (Ultra): do 4 `SpotLight` z `castShadow`, mapy 1024², PCF.
4. **Prepass**
   - Odwrócone Z (nieskończone, D32F).
   - MRT: normalne widoku (oktaedryczne, RG16F) i wektory ruchu (RG16F).
   - Wektory ruchu biorą się z poprzedniej macierzy modelu. Renderer dopasowuje ją sam po kolejności wystąpień siatki w klatce.
5. **GTAO**: połowa rozdzielczości, 1–3 kierunki × 4–6 kroków, szum zmienny w czasie, separowalny filtr bilateralny. W oświetleniu AO jest upsamplowane bilateralnie (wg głębokości). Dodatkowo okluzja odbić i multi-bounce.
6. **Oświetlenie** (`depth EQUAL`, zero overdraw)
   - PBR: GGX, Smith skorelowany, Schlick, kompensacja energii z LUT.
   - Słońce: PCF dyskiem Vogela obracanym szumem, przejście między kaskadami ditherem, cienie chmur.
   - Światła punktowe i stożkowe: klastry 16×9×24 z maską bitową 64 świateł, przypisywane na CPU.
   - IBL: kostka irradiancji 32² i prefiltrowana kostka 128² z 6 mipami (split-sum).
   - Objętości wnętrz.
   - Mgła wysokościowa: kolor z kostki nieba przy horyzoncie (perspektywa powietrzna), więc mgła ma też poświatę od słońca.
7. **Niebo**
   - Atmosfera z pojedynczym rozpraszaniem (Rayleigh, Mie, ozon, zmętnienie) i przybliżeniem rozpraszania wielokrotnego, renderowana do kostki 128².
   - Tarcza słońca z pociemnieniem brzegowym.
   - Chmury fbm na sferze 1.8 km, liczone per piksel. Mają oświetlenie z transmitancji na swojej wysokości, więc zachód słońca je podświetla.
   - Gwiazdy w nocy.
   - Kostki nieba i IBL odświeżają się, gdy słońce przesunie się o >0.35°, zmienią się zmętnienie, zachmurzenie lub natężenia, albo co 6 s (dryf chmur). Koszt to ok. 1–2 ms jednorazowo.
8. **Przezroczyste**
   - Sortowane od tyłu.
   - Dual-source blending (`ONE, SRC1_COLOR`) daje kolorową transmitancję szyb.
9. **Linie debug.**
10. **TAA**
    - Jitter Halton(2,3) ×8.
    - Reprojekcja wektorami ruchu: najbliższa głębokość w sąsiedztwie, dla nieba sam obrót kamery.
    - Historia próbkowana Catmull-Romem.
    - Przycinanie wariancji w YCoCg i ważenie tonemapowane.
    - Na Low zamiast TAA działa FXAA 3.11.
11. **Bloom**
    - Łańcuch 13-tap w dół (średnia Karisa na 1. poziomie) i namiot w górę, od połowy rozdzielczości.
    - Mieszanie energooszczędne: `mix(scena, bloom, siła)`.
12. **Auto-ekspozycja**
    - Średnia log-luminancji przez mipmapy, adaptacja na GPU (1×1, bez stalli).
    - Łagodna: −2…+3 EV wokół `kBaseExposure·2^exposureEV`.
13. **Maska podświetleń** (poradnik)
    - Obiekty z `highlight.a > 0` w rozdzielczości wyjściowej, bez jittera.
    - Maska rozróżnia część widoczną (1.0) i zasłoniętą (0.45).
    - Rozmycie w ¼ rozdzielczości daje poświatę.
14. **Kompozycja → FB 0**
    - Upscaling Catmull-Rom i wyostrzanie w stylu RCAS przy `renderScale < 1` (oraz po TAA).
    - Bloom, ekspozycja, gradacja (kontrast w log, nasycenie), ACES (fit Hilla) lub AgX, winieta, opcjonalne ziarno.
    - Obrys podświetlenia: ostry 2–3 px, ciemna obwódka kontrastowa, pulsująca poświata. Część zasłonięta ma przerywany obrys i mocniejsze wypełnienie.
    - sRGB i dithering.

UI (ImGui) rysuje się po `endFrame()` do FB 0, a `saveScreenshot` czyta FB 0. Renderer przywraca na koniec `glClipControl(-1..1)`, VAO 0 i program 0.

## Presety (`setQuality`, potem można zmieniać `settings()`)
| | Low | Medium | High | Ultra |
|---|---|---|---|---|
| Skala renderu | 0.75 | 0.85 | 1.0 | 1.0 |
| Cienie | 2 kask. ×1024², 160 m, PCF 4 | 3 ×1536², 260 m, PCF 6 | 4 ×2048², 400 m, PCF 8 | 4 ×4096², 400 m, PCF 12 |
| Cienie reflektorów | – | – | – | tak (4 × 1024²) |
| SSAO | – | GTAO 1×4 | GTAO 2×4 | GTAO 3×6 |
| AA | FXAA | TAA | TAA | TAA |
| Bloom | 5 poz. | 6 | 6 | 6 |
| Cienie chmur | – | tak | tak | tak |
| Anizotropia | 4× | 8× | 8× | 16× |

`ssr` w `RenderSettings` jest **zarezerwowane** (SSR nie zostało zaimplementowane). Szyby i lakier odbijają IBL z chmurami.

## Wydajność (Intel ADL GT2, Mesa 25.2, 1600×900, czas GPU w ms)
Scena testowa:
- pełny skład `er75.glb`, 1.25 mln trójkątów i 948 węzłów;
- teren 2.4 km z 115 tys. trójkątów;
- 3800 instancji podkładów i 42 słupy;
- 20 świateł wnętrza.

Zmierzono przy obciążonej maszynie (inni agenci), GPU maks. 1.1 GHz. Na każdy wynik wzięto lepszą z 2 serii po 120 klatek; CPU renderera to 1–2.5 ms.

| Preset | widok zewn. 3/4 | kabina | wnętrze członu |
|---|---|---|---|
| Low | 11.8 (≈85 fps) | 9.9 | 12.7 |
| Medium | 15.2 | 13.5 | 17.4 |
| **High** | **18.3 (≈55 fps)** | **17.8** | **22.6 (≈44 fps)** |
| Ultra | 22.1 | 21.8 | 28.5 (≈35 fps) |
| High, skala 0.67 | – | 11.4 | 15.4 |

Typowy podział dla High (kabina):

| Przebieg | ms |
|---|---|
| cienie | 2.7 |
| prepass | 2.5 |
| GTAO | 1.3 |
| oświetlenie | 5.1 |
| przezroczyste | 1.8 |
| TAA | 1.6 |
| bloom | 0.7 |
| kompozycja | 1.4 |

Koszt geometrii dominuje: GT2 przetwarza ok. 1 mld trójkątów/s, a skład rysowany jest ~4–5 razy na klatkę. `stats()` podaje `drawCalls` (polecenia MDI we wszystkich przebiegach), `triangles`, `cpuMs` i `gpuMs` (znaczniki `GL_TIMESTAMP`, opóźnione o 4 klatki).

## Tryby `Shading` i parametry (`MaterialDesc::params[]`)
Kolory w `MaterialDesc` są w sRGB; renderer je liniaryzuje (dokładna krzywa). Emisja daje radiancję `emissive·emissiveStrength·3`.

W nocy emisja jest częściowo kompensowana: ×2^(−0.6·EV) dla EV>0, żeby wyświetlacze się nie przepalały.

- **Standard**: glTF metal/roughness. Obsługuje tekstury base, normal, MR, emissive i occlusion, tryby alfa Mask/Blend oraz dwustronność.
  - `params[3].x` = siła lakieru (clear coat), `params[3].y` = szorstkość lakieru.
  - Loader wypełnia je z `KHR_materials_clearcoat`.
- **Unlit**: kolor (× tekstura) + emisja, bez oświetlenia.
- **Glass**: cienka szyba.
  - Fresnel dla dwóch powierzchni, odbicie IBL i odblask słońca.
  - Przepuszczanie z zabarwieniem `baseColor` (45%).
  - Przy `AlphaMode::Blend` alfa = zmlecznienie lub przyciemnienie: `ER75_Szyba` z α 0.22 daje ok. 45% transmisji.
  - Zawsze rysowana dwustronnie, w przebiegu przezroczystym (wnętrze widać przez okna).
- **LiveryBody**: malowanie KM z `uv1 = (X_blender, Z_blender)`.
  - Pasy: żółty <0.92, biały <1.95, zielony <3.21, szary powyżej.
  - Przy przegubach (|X|≈16.138): strefa biała i szary łuk 0.25 m wg specyfikacji.
  - Krawędzie są antyaliasowane przez `fwidth`.
  - Lakier: szorstkość 0.34 + clear coat 0.07.
- **Fabric**: moquette #1D5747 z kropkami #E3C83A / #8FBF4A.
  - Voronoi w przestrzeni obiektu, 55 komórek/m (`params[0].a` nadpisuje gęstość).
  - Lobe sheen (Charlie), wygaszanie wzoru z odległością (bez migotania).
- **SpeckleFloor**: #8C9DA3 z trzema warstwami plamek (`params[0].rgb`, gdy `params[0].a > 0`).
- **Terrain** (dla G2): wszystkie parametry opcjonalne, 0 = domyślne.
  - `params[0].rgb` trawa (sRGB), `.a` skala szumu makro [1/m] (0.015).
  - `params[1].rgb` ziemia, `.a` nachylenie (1−N.y), od którego pojawia się ziemia (0.22).
  - `params[2].rgb` żwir, `.a` gęstość detalu [1/m] (1.0).
  - `params[3].x` siła normalnych detalu (0.6), `.y` zmienność trawy (0.5), `.z` suche łaty (0.35), `.w` wilgoć 0..1 (ciemniej i gładziej).
  - **`uv1.x`** = waga żwiru (pobocze, ścieżki), **`uv1.y`** = waga ziemi lub błota. To wagi malowane w wierzchołkach; domyślnie 0.
  - Mapowanie w przestrzeni świata (XZ), więc UV nie są potrzebne. Teren **nie rzuca** cieni słońca.
- **Ballast**: tłuczeń.
  - Dwie warstwy Voronoi z kamieniami o losowo nachylonych ściankach, ziarno granitu i ciemne szczeliny (AO).
  - `params[0].rgb` kolor (sRGB, domyślnie szary granit), `.a` rozmiar kamienia [m] (0.05).
  - `params[1].x` udział rdzawych kamieni (0.12), `.y` siła wypukłości (1.0), `.z` jasność szczelin (0.35), `.w` zabrudzenie 0..1.
  - Rzut wg dominującej osi normalnej (korona i skarpy pryzmy). Nie rzuca cieni.
- **Emissive**: tylko emisja (bloom). Gdy `emissive = 0`, użyty jest `baseColor·3`.

## Jednostki i środowisko
- `Environment.sunIntensity` = natężenie słońca nad atmosferą (~6 w dzień).
  - Renderer sam dodaje ekstynkcję atmosfery: czerwienienie i ściemnianie przy horyzoncie (`autoSunColor`).
  - **G2: podawaj `sunColor` prawie biały i nie ściemniaj słońca przy horyzoncie.** Wygaś je dopiero ok. 3° pod horyzontem.
- `turbidity` 2..6 steruje mgiełką Mie, `cloudCover` 0..1 zachmurzeniem.
  - `fogDensity` to gęstość mgły przy ziemi [1/m]; spadek wysokościowy to 1/285 m.
  - `skyIntensity` mnoży tylko niebo i IBL.
- Ekspozycja: `kBaseExposure (0.42)·2^exposureEV` + łagodna automatyka. **W nocy podawaj `exposureEV` ≈ +3…+4.**
- Światła:
  - `PointLight.intensity` / `SpotLight.intensity` to natężenie (cd-podobne): oświetlenie = `I/d²` z miękkim oknem do `range`.
  - Przykłady ze sceny testowej: lampa wnętrza `2.5` przy `range 4.5`; reflektor `400` przy `range 200`, kąty 0.12/0.28 rad.
  - Do 64 świateł na klatkę: najbliższe po culling frustum.

## Objętości wnętrz (`addAmbientVolume`)
Wnętrze wagonu oświetlone IBL nieba wygląda jak plener. Rozwiązuje to `addAmbientVolume(boxToWorld, skyVisibility, fade)`: box to sześcian [−1,1]³ przekształcony macierzą.
- **Co robi:** wewnątrz mnoży IBL (dyfuzyjny i odbicia) przez `skyVisibility`. Przy 0.25–0.35 wnętrze wygląda dobrze.
- **Zysk wydajności:** obiekty całkowicie wewnątrz objętości, w której nie ma kamery, nie rzucają cieni do dalszych kaskad.
- **Dla G3:** w scenie testowej to 4 pudła na człony, środek Y 2.08, półwymiary (8.0 lub 9.6, 1.55, 1.42). Wołać co klatkę dla każdego członu, z macierzą pudła członu.

## Podświetlenie poradnika
`DrawFlags.highlight = {r,g,b, siła}` daje:
- ostry obrys;
- ciemną obwódkę kontrastową;
- pulsującą poświatę, normalizowaną tak, że małe przyciski też są wyraźne;
- emisyjny „rim” na obiekcie.

Część zasłonięta jest widoczna słabiej, z przerywanym obrysem. `ModelInstance::setHighlight(węzeł, …)` dziedziczy podświetlenie na dzieci. Koszt to ok. 0.4 ms, tylko gdy coś jest podświetlone.

## Instancje
`createInstanceSet` dzieli instancje na kawałki przestrzenne: siatka XZ ≥48 m, max 256 instancji. Każdy kawałek ma sferę i jest cullowany osobno w każdym przebiegu, także w kaskadach cieni. Normalne liczone są z macierzy kofaktorów, więc niejednorodna skala jest OK.

## Wskazówki dla G2 / G3
- Teren rysuj z `Shading::Terrain`. Duża płaska ziemia ze `Standard` rzucałaby cień na całą kaskadę (koszt ~1 ms na kaskadę).
- G3: ukrywaj `CarN_Int` z daleka (>40–60 m) i rozważ `er75_lod1.glb` dla dalszych składów. Wnętrze to 680 tys. trójkątów i jest rysowane w 4–5 przebiegach.
- Okno diagnostyczne: `renderer.debugUi(&open)` pod F3. Ma czasy GPU per przebieg, wszystkie przełączniki, widok kaskad, AO, normalnych, ruchu, głębokości i klastrów.

## Scena testowa (tylko w kopii G1, `src/game/game.cpp` – nie scalać)
Przykład: `./build/er75sim --headless --frames 60 --dt 0.0333 --screenshot shots/x.png --set cam=ext34|side|spheres|cab|interior|low|top --set time=14`.

Opcje `--set`:
- `look=desk`, `hlnode=CTL_…`;
- `move=25` (pociąg jedzie);
- `lights=1`, `ev=3.5`, `clouds=…`, `turb=…`, `fog=…`;
- `scale=0.67`, `taa=0`, `ssao=0`, `shadows=0`, `dbg=1..5`, `casc=1`;
- własna kamera: `cx/cy/cz/tx/ty/tz`.

W logu co 30 klatek pojawia się `STAT` (średni czas GPU) i `PASS` (czasy przebiegów).

## Znane ograniczenia
- SSR nie zostało zaimplementowane: pole `ssr` jest zarezerwowane.
- Brak LOD siatek w rendererze. Optymalizacja cache wierzchołków jest, ale to G3 przełącza LOD1 i ukrywa wnętrza.
- Wektory ruchu dopasowują poprzednią macierz po kolejności wystąpień tej samej siatki w klatce. Zmiana kolejności rysowania daje 1 klatkę błędnej reprojekcji, łagodzoną przez przycinanie TAA.
- Cienie chmur i chmury są 2D (bez wolumetrii). Brak wolumetrycznych snopów reflektorów.
- Czasy GPU są mierzone na współdzielonej maszynie. Na wolnym GPU powinny być nieco niższe.
