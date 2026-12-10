# ER75 Symulator — sterowanie i procedura uruchomienia

Elektryczny zespół trakcyjny **ER75 (Stadler FLIRT, Koleje Mazowieckie)**: 4 człony, układ osi Bo'2'2'2'Bo',
74,278 m, 118 t, zasilanie 3 kV DC, 4 × 500 kW (2000 kW ciągłej, 2600 kW maks.), siła rozruchu 200 kN do 47 km/h,
przyspieszenie 1,2 m/s², prędkość maks. 160 km/h.

Gra startuje w **menu** (przelot kamery nad składem). Do wyboru:
- **Tor próbny Siedlce — jazda swobodna** — zespół jest „zimny” (wszystko wyłączone), uruchamiasz go sam.
- **Poradnik: uruchomienie ER75** — 17 kroków; aktualny sterownik w kabinie świeci **na żółto**
  i jest oznaczony pulsującym pierścieniem z klawiszem.
- **Ustawienia** — jakość grafiki, VSync, pora dnia, czułość myszy, głośność, obciążenie pasażerami, minimapa,
  **zmiana przypisań klawiszy** (zapis do `er75_klawisze.cfg`).

Każdy sterownik w kabinie można też **kliknąć lewym przyciskiem myszy** (kółko myszy nad sterownikiem zmienia
pozycję dźwigni/przełącznika). Po najechaniu kursorem pojawia się podpowiedź z nazwą i skrótem.

---

## Skróty klawiszowe

### Układy zespołu
| Klawisz | Działanie |
|---|---|
| **B** | bateria 110 V — załącz / wyłącz |
| **K** | klucz kabiny — aktywacja pulpitu |
| **P** | pantograf — podnieś (tylny względem kabiny; drugie naciśnięcie: oba) |
| **Shift+P** | pantografy — opuść |
| **W** | wyłącznik szybki (WS) — załącz |
| **Shift+W** | wyłącznik szybki — wyłącz |
| **O** | przetwornica statyczna — załącz / wyłącz |
| **C** | sprężarka główna — praca automatyczna / wyłącz |
| **L** | światła czołowe: wył. → Pc1 dzienne → Pc1 drogowe (z tyłu automatycznie Pc5 czerwone) |
| **Shift+L** | oświetlenie przedziałów |
| **R** | nastawnik kierunkowy o pozycję w stronę PRZÓD (tył → 0 → przód) |
| **Shift+R** | nastawnik kierunkowy o pozycję w stronę TYŁ |
| **N** | hamulec postojowy — zahamuj / odhamuj |
| **[** | drzwi lewe — odblokuj (otwarcie) |
| **]** | drzwi prawe — odblokuj |
| **Shift+[** (lub Shift+]) | drzwi — zamknij wszystkie |
| **H** | syrena (przytrzymaj) |
| **Spacja** | czuwak / SHP — potwierdzenie (na postoju: test czuwaka) |
| **X** | piasecznica (przytrzymaj) |
| **Y** | wycieraczki: wył. → przerywana → wolno → szybko |

### Jazda
| Klawisz | Działanie |
|---|---|
| **Strzałka w górę** lub **A** | nastawnik + (jazda J1…J8 / mniej hamowania); przytrzymanie = kolejne pozycje |
| **Strzałka w dół** lub **D** | nastawnik − (mniej jazdy / hamowanie H1…H8: ED + EP) |
| **Num 0** lub **0** | nastawnik na 0 |
| **Num +** lub **=** | kurek hamulca zespolonego w stronę hamowania |
| **Num −** lub **-** | kurek hamulca w stronę luzowania / jazdy |
| **Backspace** | hamowanie nagłe |
| **Ctrl+Shift+S** | szybki rozruch — cała procedura automatycznie, z animacjami |

### Kamery i interfejs
| Klawisz | Działanie |
|---|---|
| **1** | kabina maszynisty |
| **2** | zewnętrzna orbita (PPM — obrót, kółko — zoom) |
| **3** | pościgowa (kółko — odległość) |
| **4** | przy torze (kamera czeka przed pociągiem i odprowadza go wzrokiem) |
| **5** | swobodna (przytrzymaj PPM + **W S A D**, **Q/E** w dół/górę, **Shift** szybciej) |
| **Tab** | przejście do drugiej kabiny (A/B) — tylko na postoju; pulpit trzeba aktywować ponownie |
| **F1** | pomoc — lista skrótów |
| **F2** | poradnik — pokaż / ukryj (uruchamia go, jeśli nieaktywny) |
| **F3** | statystyki (FPS, siły, moc, pochylenie, łuk…) |
| **M** | pełna mapa toru |
| **F11** | pełny ekran |
| **F12** | zrzut ekranu (bez interfejsu) do `shots/` |
| **Esc** | menu / pauza (najpierw zwalnia mysz i zamyka okna) |

### Poradnik
| Klawisz | Działanie |
|---|---|
| **Enter** | potwierdź krok obserwacyjny / dalej |
| **PgDn** | pomiń krok (wykonuje go automatycznie) |
| **PgUp** | poprzedni krok |

### Mysz
- **PPM (przytrzymaj)** — rozglądanie się w kabinie / obrót kamery.
- **LPM na sterowniku** — przełączenie (przycisk, przełącznik, klucz).
- **Kółko na sterowniku** — zmiana pozycji (nastawnik, kurek hamulca, kierunek); poza sterownikiem — zoom.

---

## Uruchomienie ER75 krok po kroku

Zespół stoi zimny **przed bramą hali postojowej** zakładu w Siedlcach (czoło na s = 215 m, kabina A patrzy na
semafor wyjazdowy **M**, który pokazuje **S10** — 40/60 km/h przez rozjazd). Bateria jest wyłączona, pantografy
opuszczone. W zbiorniku głównym jest ok. 2,4 bar, w układzie pantografu ok. 2 bar, przewód główny pusty, hamulec
postojowy (sprężynowy) zahamowany, a drzwi po prawej otwarte.

| # | Krok | Klawisz | Dlaczego |
|---|---|---|---|
| 1 | **Wejdź do kabiny** | 1 | Stąd obsługujesz układy i widzisz przyrządy. |
| 2 | **Załącz baterię** | B | Bateria 110 V zasila obwody sterowania, styczniki, oświetlenie awaryjne i sprężarkę pomocniczą. Bez niej pulpit jest martwy. |
| 3 | **Aktywuj pulpit kluczem** | K | Klucz wybiera kabinę sterowniczą; druga kabina jest zablokowana. |
| 4 | **Sprawdź napięcie baterii** | Enter | Poniżej ok. 100 V może nie wystarczyć do podniesienia pantografu i załączenia WS. Odczyt na ekranie TFT i w HUD (~110 V). |
| 5 | **Podnieś pantograf** | P | Pantograf odbiera 3 kV z sieci. Siłownik pneumatyczny potrzebuje min. **4 bar**; gdy powietrza brak, najpierw pracuje **sprężarka pomocnicza** z baterii. Podnoszenie trwa ok. 7 s — czekaj na styk ślizgacza z przewodem. |
| 6 | **Sprawdź napięcie sieci** | Enter | Woltomierz (słupek LED 0–4 kV) ma pokazać ok. 3,2 kV. Bez napięcia nie wolno załączać WS. |
| 7 | **Załącz wyłącznik szybki (WS)** | W | WS łączy pantograf z obwodami głównymi i chroni je przed zwarciem/przeciążeniem. Załączaj przy nastawniku na **0**. |
| 8 | **Uruchom przetwornicę** | O | Zamienia 3 kV DC na 3×400 V AC i 110 V DC: zasila sprężarkę, wentylatory, klimatyzację, ładuje baterię. Rozruch ~4 s. |
| 9 | **Sprężarka — napełnij ZG** | C | Powietrze zasila hamulce, zawieszenie i hamulec postojowy. Czekaj, aż zbiornik główny (ZG) przekroczy **8,5 bar** (regulator: 8,5–10 bar). |
| 10 | **Włącz światła czołowe** | L | Sygnał **Pc1** (3 białe z przodu) i **Pc5** (czerwone z tyłu) — wymagane w ruchu. Nocą: drugie naciśnięcie — drogowe. |
| 11 | **Kierunek jazdy: przód** | R | Ustala kierunek pracy falowników. W pozycji 0 jazda jest zablokowana. |
| 12 | **Odhamuj hamulec postojowy** | N | Sprężyny hamują zawsze; powietrze (min. **5 bar** w ZG) je luzuje. |
| 13 | **Kurek hamulca: Jazda, PG 5 bar** | Num − | Hamulec zespolony hamuje przy **spadku** ciśnienia w przewodzie głównym (PG). W pozycji Jazda kurek utrzymuje 5,0 bar, cylindry (CH) luzują. Pozycje kurka: Napełnianie, **Jazda**, Odcięcie, Hamowanie 1–3, pełne, Nagłe. |
| 14 | **Zamknij drzwi** | Shift+[ | Pętla bezpieczeństwa drzwi: z otwartymi drzwiami napęd jest odcięty. Sygnał ostrzegawczy, zamknięcie ~3 s. |
| 15 | **Test czuwaka** | Spacja | CA co ~60 s jazdy zapala lampkę, po 2,5 s włącza buczek, po 5 s — hamowanie nagłe. Przed jazdą sprawdzamy sygnalizację. |
| 16 | **Ruszaj** | Strzałka w górę / A | Nastawnik zadaje przyspieszenie (8 pozycji, maks. 1,2 m/s²). Ruszaj na 2–3 pozycji. |
| 17 | **Jedź i zatrzymaj się przy W4** | Strzałka w dół / D | Utrzymuj prędkość poniżej ograniczenia, potwierdzaj czuwak. Hamuj nastawnikiem i zatrzymaj czoło przy wskaźniku **W4** (±15 m). |

**Skrót:** B → K → (Enter) → P (czekaj na styk) → (Enter) → W → O → C (czekaj 8,5 bar) → L → R → N → Num − →
Shift+[ → Spacja → strzałka w górę. **Ctrl+Shift+S** robi to wszystko automatycznie (z animacjami, przyspieszonym
napełnianiem powietrza).

### Blokady jazdy (komunikat „Brak jazdy: …”)
Nastawnik w pozycji jazdy nic nie da, jeśli: pulpit nieaktywny, kierunek = 0, hamowanie nagłe, WS wyłączony,
brak napięcia w sieci, przetwornica nie pracuje, drzwi niezamknięte, hamulec postojowy zahamowany,
PG < 4,5 bar albo hamulec zespolony zahamowany.

### Zabezpieczenia i usterki
- **WS wybija się** przy przetężeniu (> 1500 A) i przy zaniku napięcia (np. opuszczenie pantografu pod obciążeniem,
  koniec sieci) — zabezpieczenie podnapięciowe. Przetwornica i sprężarka stają.
- **Za mało powietrza** w ZG (< 3,8 bar) — sprężyny hamulca postojowego same hamują.
- **Rozładowana bateria** — odłączenie sterowania (bez przetwornicy bateria powoli się rozładowuje).
- **Poślizg kół** — regulator ogranicza siłę (lampka POŚL.); pomaga piasecznica (X).

---

## Jazda i zatrzymanie

- **Nastawnik** (strzałki / A, D): J1…J8 — zadane przyspieszenie do 1,2 m/s², siła do 200 kN, powyżej ok. 47 km/h
  ograniczona mocą (2600 kW chwilowo, 2000 kW trwale — silniki się nagrzewają). Regulator łagodzi szarpnięcia
  i nie pozwala przekroczyć 160 km/h.
- **Hamowanie służbowe**: nastawnik na H1…H8 — opóźnienie do ok. **1,1 m/s²**. Najpierw działa hamulec
  **elektrodynamiczny (ED, z odzyskiem energii do sieci)**, brakującą część uzupełnia **hamulec EP** (cylindry CH).
  Poniżej ~6 km/h ED zanika i hamuje EP. Na postoju działa hamulec trzymający (CH ~1,5 bar).
- **Hamulec zespolony** (kurek, Num + / Num −): obniżenie PG hamuje cały skład; do jazdy zawsze **Jazda (5 bar)**.
- **Hamowanie nagłe** (Backspace albo brak reakcji na czuwak/SHP): ok. **1,4 m/s²** (hamulec pneumatyczny
  + szynowy magnetyczny). Po zatrzymaniu: potwierdź czuwak (Spacja), kurek w pozycję Jazda — PG się napełni.
- **Czuwak (CA)**: w czasie jazdy co ~60 s zapala się lampka (i komunikat na środku ekranu) — naciśnij **Spację**.
- **SHP**: 200 m przed każdym semaforem — również potwierdź **Spacją**.
- **Semafory** (HUD, minimapa): **S1** czerwone — stój; **S2** zielone — wolna droga; **S5** pomarańczowe — następny
  semafor „stój”; **S10** zielone + dolne pomarańczowe — 40/60 km/h przez rozjazd; **S13** dwa pomarańczowe —
  40/60 km/h, następny „stój”; **Sz** — sygnał zastępczy. Działa samoczynna blokada liniowa (odstęp zajęty → S1).
- **Trasa**: z zajezdni (40 km/h, łuk R 300) przez rozjazd 1:12 (60 km/h) na pętlę 11,6 km z trzema stacjami:
  **Siedlce Zakład** (W4 na s = 840 m), **Mazowsze Test Wschód**, **Mazowsze Test Zachód**. Na prostych 160 km/h.
- W **poradniku** semafory wyjazdowe stacji pokazują S1, dopóki pociąg nie postoi 20 s przy peronie (jak w
  prawdziwym ruchu z postojem handlowym).
- **Ograniczenia prędkości** widać w HUD (znak + czerwony łuk na prędkościomierzu, następne ograniczenie i odległość).
  Przekroczenie: czerwone obramowanie i sygnał dźwiękowy.
- **Zatrzymanie przy W4**: HUD pokazuje odległość czoła pociągu do W4. Droga hamowania ≈ v²/(2·a):
  z 100 km/h przy 1 m/s² — ok. **390 m**, z 60 km/h — ok. 140 m. Zacznij hamować H4–H6 wcześniej i dohamuj
  łagodniej na ostatnich metrach. Po zatrzymaniu odblokuj drzwi po stronie peronu (**[** lub **]**),
  przed odjazdem zamknij je (**Shift+[**).

## Parametry linii poleceń (testy, zrzuty)
`./build/er75sim --set klucz=wartość`:
`camera=cab|ext34|orbit|chase|trackside|free`, `menu=1|0`, `autostart=1` (zespół gotowy do jazdy),
`tutorial=1`, `tutorial_step=N`, `prep=N` (stan po krokach 1…N), `quickstart=1`, `speed=80`, `ctrl=±N`,
`valve=N`, `s=metry`, `cab=B`, `time=21.5`, `load=0..1`, `doors=open`, `alarm=1`, `help=1`, `map=1`,
`stats=1`, `settings=1`, `pause=1`, `audio=0`, `log=1` (stan symulacji co 1 s w logu),
`orbit_yaw/orbit_pitch/orbit_dist/focus`, `yaw/pitch` (kabina), `menu_t=s` (moment przelotu w menu),
`autopilot=1` (testowy maszynista: jazda wg ograniczeń, potwierdzanie czuwaka, zatrzymanie przy W4),
`perf=1` (rzeczywiste fps i czasy GPU co 60 klatek w logu).
