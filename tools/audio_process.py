#!/usr/bin/env python3
# audio_process.py - obrobka nagran zrodlowych (WAV z audio_decode) na probki gry (H3, ER75 Symulator).
# Uzycie: python3 -I tools/audio_process.py KATALOG_WAV assets/audio/samples
# Kroki: mono, filtr gornoprzepustowy, odszumianie widmowe (bramka), usuwanie linii tonalnych
# (gdy warstwe tonalna robi synteza), wyrownanie obwiedni, petle z przenikaniem, normalizacja glosnosci.
import sys, os, numpy as np, scipy.io.wavfile as wf, scipy.signal as ss
SR = 48000
src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)

def load(name, t0, t1):
    sr, x = wf.read(os.path.join(src, name + '.wav')); x = x.astype(np.float32)
    if x.ndim > 1: x = x.mean(1)
    assert sr == SR
    return x[int(t0 * SR):int(t1 * SR)].copy()

def hp(x, f, order=4): return ss.sosfiltfilt(ss.butter(order, f, 'high', fs=SR, output='sos'), x)
def lp(x, f, order=4): return ss.sosfiltfilt(ss.butter(order, f, 'low', fs=SR, output='sos'), x)

def stft(x, n=4096):
    f, t, Z = ss.stft(x, SR, nperseg=n, noverlap=n * 3 // 4); return f, Z
def istft(Z, n=4096, L=None):
    _, y = ss.istft(Z, SR, nperseg=n, noverlap=n * 3 // 4); return y[:L] if L else y

def detonal(x, fmin=150, k=2.0, width=31):
    # linie tonalne (zazebienie, falownik, przetwornica) sciete do mediany widma - zostaje szum toczenia
    f, Z = stft(x); M = np.abs(Z)
    med = ss.medfilt2d(M, [width, 1]) if False else np.apply_along_axis(lambda c: ss.medfilt(c, width), 0, M)
    lim = med * k; sel = (f >= fmin)[:, None] & (M > lim)
    M2 = np.where(sel, lim, M)
    return istft(Z * (M2 / (M + 1e-12)), L=len(x))

def gate(x, noise, red=0.9, floor=0.08):
    # odszumianie: odejmowanie widma szumu (profil z fragmentu 'noise')
    f, Z = stft(x); _, N = stft(noise)
    prof = np.median(np.abs(N), axis=1, keepdims=True) * 1.5
    M = np.abs(Z); G = np.maximum(1 - red * (prof / (M + 1e-12)) ** 2, floor)
    G = ss.medfilt2d(G.astype(np.float64), [3, 5])
    return istft(Z * G, L=len(x))

def tonal_extract(x, freqs, bw=40):
    # tylko skladowe tonalne (np. sygnal drzwi) - waskie pasma wokol podanych czestotliwosci
    y = np.zeros_like(x)
    for fc in freqs:
        y += ss.sosfiltfilt(ss.butter(3, [fc - bw / 2, fc + bw / 2], 'band', fs=SR, output='sos'), x)
    return y

def flatten(x, win=0.6):
    # wyrownanie obwiedni RMS (petla bez "pompowania" glosnosci)
    h = int(win * SR); e = np.sqrt(ss.convolve(x ** 2, np.ones(h) / h, mode='same') + 1e-12)
    return x / e * np.sqrt(np.mean(e ** 2))

def detransient(x, win=0.02, ref=0.8, db=3.0):
    # tlumienie stukow/glosow ponad mediane obwiedni (petla nie moze miec powtarzalnego "klikniecia")
    h = int(win * SR); e = np.sqrt(ss.convolve(x ** 2, np.ones(h) / h, mode='same') + 1e-12)
    m = ss.medfilt(e[::h], int(ref / win) | 1); m = np.interp(np.arange(len(x)), np.arange(len(m)) * h, m)
    g = np.minimum(1.0, m * 10 ** (db / 20) / e)
    g = ss.convolve(g, np.ones(h) / h, mode='same')
    return x * g

def loop(x, xf=0.5):
    # petla bez szwu: koniec przenika w poczatek (rowna moc)
    n = int(xf * SR); L = len(x) - n; t = np.linspace(0, np.pi / 2, n)
    y = x[:L].copy(); y[:n] = x[:n] * np.sin(t) + x[L:] * np.cos(t)
    return y

def fades(x, fi=0.005, fo=0.05):
    a, b = int(fi * SR), int(fo * SR); x = x.copy()
    if a: x[:a] *= np.linspace(0, 1, a)
    if b: x[-b:] *= np.linspace(1, 0, b) ** 2
    return x

def norm(x, rms_db=None, peak_db=-1.0, up=True):
    # rms_db: glosnosc docelowa; bez niej (up=True) - normalizacja szczytu; zawsze ogranicznik szczytu
    if rms_db is not None: x = x * (10 ** (rms_db / 20) / (np.sqrt(np.mean(x ** 2)) + 1e-12))
    p = np.abs(x).max()
    if p > 10 ** (peak_db / 20) or (rms_db is None and up): x = x * (10 ** (peak_db / 20) / p)
    return x

def save(name, x, note):
    x = np.clip(x, -1, 1); wf.write(os.path.join(dst, name + '.wav'), SR, (x * 32767).astype(np.int16))
    print('%-22s %5.2f s  RMS %5.1f dBFS  %s' % (name, len(x) / SR, 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-12), note))

# --- 1. ER75 (Commons, wnetrze czlonu): szum toczenia bez linii tonalnych, petle wg predkosci ---
ER = 'c_er75_l2'
rolls = []
for name, t0, t1 in [('roll_int_40', 88.0, 91.5), ('roll_int_75', 74.5, 78.5), ('roll_int_130', 106.0, 118.0), ('roll_int_150', 19.0, 29.0)]:
    x = hp(load(ER, t0, t1), 25)
    rolls.append((name, loop(flatten(detransient(detonal(x))), 0.6 if t1 - t0 > 5 else 0.4)))
g = 10 ** (-18 / 20) / max(np.sqrt(np.mean(r ** 2)) for _, r in rolls)  # wspolne wzmocnienie: zachowane roznice poziomu
for name, r in rolls: save(name, norm(r * g, None, -1.0, False), 'ER75 wnetrze, %s km/h, bez linii tonalnych' % name.split('_')[-1])

# --- 2. FLIRT na postoju (Elron, Freesound 397068): klimatyzacja + przetwornica, petla ---
x = hp(load('fs397068_elron_station', 9.0, 18.0), 40)
save('hvac_ext_loop', norm(loop(flatten(x, 1.5), 0.8), -24), 'FLIRT na postoju (Elron), z zewnatrz')

# --- 3. sygnal ostrzegawczy drzwi FLIRT (Elron, 397068 @22.4 s): tylko skladowe tonalne ---
x = load('fs397068_elron_station', 22.3, 25.9)
y = tonal_extract(x, [1495.5, 2991, 4487], 70)
save('door_warning', norm(fades(y, 0.01, 0.08), None, -3), 'FLIRT sygnal zamykania drzwi (1495/2991/4487 Hz)')

# --- 4. syrena FLIRT (Elron, 471063 @34.2 s): odszumiona; atak + petla podtrzymania ---
raw = load('fs471063_elron_horn', 33.6, 35.2); noise = load('fs471063_elron_horn', 30.0, 33.0)
h = gate(hp(raw, 300), hp(noise, 300), 1.0, 0.03)
e = np.sqrt(ss.convolve(h ** 2, np.ones(480) / 480, 'same')); on = np.argmax(e > e.max() * 0.25)
h = h[max(0, on - 240):]
save('horn_hi_attack', norm(fades(h[:int(0.16 * SR)], 0.003, 0.0), None, -1), 'syrena FLIRT - atak (693 Hz)')
sus = h[int(0.16 * SR):int(0.50 * SR)]
F, P = ss.welch(sus, SR, nperseg=len(sus)); band = (F > 600) & (F < 800); f0 = F[band][np.argmax(P[band])]
L = int(round(round(0.25 * f0) / f0 * SR)); n = int(round(round(0.06 * f0) / f0 * SR))  # calkowita liczba okresow
seg = flatten(sus[:L + n], 0.08)
save('horn_hi_loop', norm(loop(seg, n / SR), None, -1), 'syrena FLIRT - petla tonu, f0=%.1f Hz' % f0)

# --- 5. powietrze: luzowanie hamulca (141377 LG, 388568 totalcult) ---
x = hp(load('fs141377_air_release', 0.0, 7.0), 120)
save('air_release_long', norm(fades(x, 0.01, 2.5), -20), 'wyplyw powietrza (luzowanie) dlugi')
x = hp(load('fs388568_air_brake', 0.0, 3.7), 120)
save('air_release_short', norm(fades(x, 0.005, 1.2), -20), 'psykniecie hamulca (luzowanie) krotkie')

# --- 6. uderzenie kola na styku szyn (769890 WeenyBeany) ---
x = hp(load('fs769890_joint', 7.86, 8.16), 60)
save('joint_hit', norm(fades(x, 0.002, 0.12), None, -1), 'uderzenie kola na styku/krzyzownicy')
