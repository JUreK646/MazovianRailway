# Źródła nagrań (assets/audio/samples)

Wszystkie próbki powstały z nagrań na wolnych licencjach, obrobione skryptem `tools/audio_process.py`
(mono 48 kHz, filtr górnoprzepustowy, odszumianie widmowe, usunięcie linii tonalnych, pętle z przenikaniem,
normalizacja). Zmiany wprowadził zespół ER75 Symulator (agent H3). Próbki pochodne udostępniamy na tych
samych licencjach co oryginały (CC BY-SA 3.0 dla `roll_int_*`).

| Plik(i) | Oryginał | Autor | Licencja | Co zrobiono |
|---|---|---|---|---|
| `roll_int_40/75/130/150.wav` | Wikimedia Commons: [Linia kolejowa 2 - ER75.theora.ogv](https://commons.wikimedia.org/wiki/File:Linia_kolejowa_2_-_ER75.theora.ogv) (przejazd ER75 Siedlce Zach. – Kotuń) | Mateusz Włodarczyk (Matek.w) | [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/) | dźwięk wyciągnięty z wideo, wybrane odcinki o stałej prędkości (prędkość z linii zazębienia), usunięte linie tonalne (robi je synteza), wyrównana obwiednia, pętle |
| `hvac_ext_loop.wav`, `door_warning.wav` | Freesound [#397068 „Baltic Railway Station”](https://freesound.org/people/Martineerok/sounds/397068/) (Stadler FLIRT Elron na postoju) | Martineerok | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | pętla postoju (klimatyzacja/przetwornica); z sygnału drzwi zostawione tylko składowe 1495/2991/4487 Hz |
| `horn_hi_attack.wav`, `horn_hi_loop.wav` | Freesound [#471063 „Elron.wav”](https://freesound.org/people/Islabonita/sounds/471063/) (FLIRT Elron, syrena) | Islabonita | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | odszumienie, atak + pętla tonu 694 Hz (całkowita liczba okresów) |
| `air_release_long.wav` | Freesound [#141377 „Air pressure.wav”](https://freesound.org/people/LG/sounds/141377/) | LG | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | 7 s początku, filtr, wybrzmienie |
| `air_release_short.wav` | Freesound [#388568 „Train Air Brake 01.wav”](https://freesound.org/people/totalcult/sounds/388568/) | totalcult | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | filtr, wybrzmienie |
| `joint_hit.wav` | Freesound [#769890 „Fast Freight Train Clickety-Clack over Track Joint”](https://freesound.org/people/WeenyBeany/sounds/769890/) | WeenyBeany | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | jedno uderzenie koła (0,3 s) |

Nagrania użyte tylko do analizy (pomiar częstotliwości do syntezy, nie ma ich w grze):
Freesound #397067 (Martineerok, przejazd FLIRT Elron, CC BY 4.0), #828151 (Mihacappy, hamowanie FLIRT Elron, CC0),
#689535 (dibko, SŽ 510 FLIRT, CC BY 4.0). Odrzucone: Commons „Stadler FLIRT EMU 1323 and 1311 at Vesse station”
(muzyka w tle), „Stadler Flirt EMU 1309 departure from Balti Jaamas” (za dużo szumu).

Uznanie autorstwa (do napisów końcowych): „Dźwięki: Mateusz Włodarczyk (CC BY-SA 3.0), Martineerok, LG, WeenyBeany
(CC BY 4.0), Islabonita, totalcult (CC0) — via Wikimedia Commons i Freesound.org”.

## Efekty wygenerowane (2026-11-29)
Pliki `door_warning`, `door_chime`, `door_locked`, `panto_up`, `panto_contact`, `panto_down`, `ws_close`,
`converter_start`, `converter_loop`, `compressor_loop`, `hvac_ext_loop`, `cab_fan_loop`, `roll_int_40`, `roll_int_75`,
`click`, `relay`, `contactor`, `notch` wygenerowano modelem **ElevenLabs Sound Effects v3** na koncie użytkownika
(projekt „ER75 Symulator - dzwieki”), na podstawie opisów realnych dźwięków EZT typu FLIRT. Obróbka: mono 48 kHz,
przycięcie ciszy, wyrównanie głośności, pętle z przenikaniem 250 ms (`tools`, skrypt w historii sesji).
Licencja: wg warunków planu ElevenLabs użytkownika (plan darmowy: użytek niekomercyjny z podaniem „elevenlabs.io”).
Poprzednie próbki z rozmowami w tle są w `samples_wylaczone/`.

## Syrena ER75 (prawdziwa, sygnal Rp1) - 2026-11-29
`horn_hi_attack`, `horn_hi_loop`: syrena ER75 (ton niski 401 Hz + wysoki 739 Hz) z sygnalu Rp1 w filmie
"Flirt (ER75-004/007) +RP1 |Warszawa Rembertow|", autor: Kolejowy Piotrek, https://www.youtube.com/watch?v=rHpl2cS0VUQ.
Uzyte za zgoda autora uzyskana przez wlasciciela projektu. Fragment 20.69-21.20 s, filtr 150 Hz, korekcja barwy
(podbicie tonu niskiego, ktory mikrofon telefonu nagral slabiej), atak + petla. Poprzednie wersje syreny w samples_wylaczone/.
