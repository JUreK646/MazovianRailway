#!/usr/bin/env python3
# audio_spec.py - spektrogram WAV -> PNG (numpy/scipy/PIL), z obwiednia glosnosci (zielona, dBFS).
# Uzycie: python3 -I tools/audio_spec.py plik.wav wynik.png [t0 t1] [fmax] [szer wys]
import sys, numpy as np, scipy.io.wavfile as wf, scipy.signal as ss
from PIL import Image, ImageDraw
sr, x = wf.read(sys.argv[1]); x = x.astype(np.float32)
if x.ndim > 1: x = x.mean(1)
if np.abs(x).max() > 2: x = x / 32768.0
t0 = float(sys.argv[3]) if len(sys.argv) > 3 else 0; t1 = min(float(sys.argv[4]) if len(sys.argv) > 4 else 1e9, len(x) / sr)
fmax = float(sys.argv[5]) if len(sys.argv) > 5 else 4000
W = int(sys.argv[6]) if len(sys.argv) > 6 else 1000; H = int(sys.argv[7]) if len(sys.argv) > 7 else 360
x = x[int(t0 * sr):int(t1 * sr)]
nper = 8192 if fmax <= 4000 else 2048
f, t, Z = ss.stft(x, sr, nperseg=nper, noverlap=nper - nper // 8)
P = 20 * np.log10(np.abs(Z) + 1e-9); P = P[f <= fmax][::-1]
img = np.clip((P - (P.max() - 80)) / 80, 0, 1)
im = Image.fromarray((img * 255).astype(np.uint8)).resize((W, H))
im = Image.merge('RGB', [im.point(lambda v: min(255, v * 2)), im, im.point(lambda v: max(0, v * 2 - 255))])
d = ImageDraw.Draw(im)
for fr in np.arange(0, fmax, 500 if fmax <= 4000 else 2000):
    y = H - fr / fmax * H; d.line([(0, y), (6, y)], fill=(255, 255, 255)); d.text((8, y - 10), '%d Hz' % fr, fill=(255, 255, 255))
dur = t1 - t0; step = 10 if dur > 60 else 5 if dur > 20 else 1
for ts in np.arange(0, dur, step):
    xx = ts / dur * W; d.line([(xx, H - 6), (xx, H)], fill=(255, 255, 0)); d.text((xx + 2, H - 16), '%gs' % (ts + t0), fill=(255, 255, 0))
hop = int(sr / 20); n = len(x) // hop
db = 10 * np.log10((x[:n * hop] ** 2).reshape(n, hop).mean(1) + 1e-12)
d.line([(i / n * W, 60 - (db[i] + 60) / 60 * 60) for i in range(n)], fill=(0, 255, 0))
for lv in (-20, -40): d.text((W - 40, 60 - (lv + 60) / 60 * 60 - 6), '%d' % lv, fill=(0, 255, 0))
im.save(sys.argv[2])
seg = lambda a, b: 10 * np.log10(np.mean(x[int(a * sr):int(b * sr)] ** 2) + 1e-12)
print(sys.argv[2], 'RMS %.1f dBFS, szczyt %.2f' % (seg(0, dur), np.abs(x).max()), ' co 5 s:', ' '.join('%.0f' % seg(a, a + 5) for a in np.arange(0, dur - 1, 5)))
