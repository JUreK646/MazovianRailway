# H3 (dźwięk) — notatki postępu
- [x] przeczytane: README, ARCHITEKTURA, STEROWANIE, audio.*, sim/*.h, game.cpp (playEvents, audio::set na końcu update)
- Fakty: hala s∈[-8,130]; rozjazd 1:9 w torze odstawczym s≈200 (rozjazd), R1 = loopStartS() (strefa 70 m przed); łuk R300 po s=330.
  Wózki napędne = Bogie1 i Bogie5 (Ø860), Jacobs 2..4. Pantografy człon 2/3.
- Plan silnika: Params snapshot (mutex/try_lock), kolejka zdarzeń SPSC, źródła 3D z linią opóźniającą (doppler), tryb offline audio_render=plik.wav.
- [x] tools/audio_decode.cpp (miniaudio+stb_vorbis -> WAV f32; build: patrz nagłówek), tools/audio_demux.py (ogv->ogg vorbis, Commons *.mpeg4.mov -> mp3)
- Źródła wybrane (licencje sprawdzone): Commons "Linia kolejowa 2 - ER75.theora.ogv" (Mateusz Włodarczyk/Matek.w, CC BY-SA 3.0, wnętrze ER75 160 km/h + hamowanie);
  Freesound: 397067 Martineerok przejazd Elron FLIRT (CC BY 4.0), 397068 Martineerok FLIRT na stacji (CC BY 4.0),
  471063 Islabonita Elron przyjazd+syrena+odjazd (CC0), 828151 Mihacappy Elron hamowanie (CC0), 689535 dibko SŽ 510 FLIRT jazda (CC BY 4.0),
  141377 LG luzowanie hamulca (CC BY 4.0), 388568 totalcult hamulec (CC0), 769890 WeenyBeany stykówka (CC BY 4.0).
  Odrzucone: Commons Vesse (muzyka w tle), Elron 1309 (szum).
- ANALIZA (ważne dla syntezy):
  * ER75 wnętrze: linia fr (obroty silnika) 67->93 Hz przy 108->150 km/h => fr ≈ 0.617*v[km/h] (przekładnia ~6.0, koło Ø860);
    zazębienie = ~20.5*fr (zębnik 21 z) ≈ 1900 Hz przy 150 km/h, + 2. harmoniczna; dwa wózki napędne lekko rozstrojone (1863/1916).
    Przetwornica pomocnicza: buczenie 97.5/195/292 Hz.
  * Elron FLIRT (3 kV DC) ruszanie: PWM asynchroniczne fc≈795 Hz (linie fc, 2fc, 3fc stałe + wstęgi 3fc±2fs,±4fs, 2fc±fs) do ~30 km/h (8.5 s),
    potem tryby synchroniczne (linie ~16-18*fs rosnące 600->900 Hz), przy hamowaniu odwrotnie.
  * Syrena Elron FLIRT: ton 693 Hz z harmonicznymi 2..5 (1386, 2079, 2772, 3465), krótki sygnał @34.3 s w 471063.
- [x] KROK 1: próbki w assets/audio/samples (11 plików, 4.7 MB) + ZRODLA.md; skrypt tools/audio_process.py KAT_WAV assets/audio/samples
- [x] KROK 2: silnik (audio.cpp, audio_bridge.cpp, audio_internal.h), offline --set audio_render=plik.wav; game.cpp: playEvents->audio::onSimEvent, audio::frame; context.h: volFx/volEnv; menu.cpp: 2 suwaki. Kompiluje się bez ostrzeżeń.
- [x] KROK 3: synteza falownika (async 795 Hz + wstęgi, tryby sync N=15/9/5/3/1), przekładnia 21z, silnik 2fs/6fs; strojenie poziomów do nagrań ER75/Elron (oktawy).
- Dema: shots/demo_rozruch.wav, demo_przyspieszanie_kabina.wav, demo_przejazd_zewn.wav (+ .png). Polecenia w docs/DZWIEK.md.
- [x] KROK 4: docs/DZWIEK.md (mapa próbek, co prawdziwe, poradnik nagrań telefonem). Surowe pobrania usunięte.
- Do zrobienia (opcjonalnie): próbki roll_ext_* z przejazdu FLIRT (dziś synteza), osobny ton niski syreny, odsłuch na prawdziwym urządzeniu.
