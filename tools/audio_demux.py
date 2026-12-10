#!/usr/bin/env python3
# audio_demux.py - wyciaga sciezke dzwiekowa z kontenera bez przekodowania (H3, ER75 Symulator).
#   ogg/ogv (Theora+Vorbis): kopiuje strony Ogg strumienia Vorbis -> .ogg (dekoduje stb_vorbis)
#   mov/mp4 z dzwiekiem MP3 (pochodne Wikimedia Commons *.mpeg4.mov): probki sciezki ".mp3" -> .mp3
# Uzycie: python3 -I tools/audio_demux.py wejscie wyjscie
import struct, sys

def ogg_vorbis(src, dst):
    d = open(src, 'rb').read(); i = 0; serial = None; out = bytearray()
    while True:
        i = d.find(b'OggS', i)
        if i < 0: break
        nseg = d[i + 26]; segs = d[i + 27:i + 27 + nseg]; hl = 27 + nseg; size = hl + sum(segs)
        ser = struct.unpack_from('<I', d, i + 14)[0]
        body = d[i + hl:i + hl + 7]
        if serial is None and body[:7] == b'\x01vorbis': serial = ser
        if ser == serial: out += d[i:i + size]
        i += size
    open(dst, 'wb').write(out); print('ogg vorbis: %d B' % len(out))

def boxes(d, a, b):
    while a + 8 <= b:
        sz, t = struct.unpack_from('>I4s', d, a); hl = 8
        if sz == 1: sz = struct.unpack_from('>Q', d, a + 8)[0]; hl = 16
        if sz == 0: sz = b - a
        yield t, a + hl, a + sz
        a += sz

def find(d, a, b, path):
    for t, s, e in boxes(d, a, b):
        if t == path[0]:
            return (s, e) if len(path) == 1 else find(d, s, e, path[1:])
    return None

def mov_mp3(src, dst):
    d = open(src, 'rb').read(); mv = find(d, 0, len(d), [b'moov'])
    for t, s, e in boxes(d, *mv):
        if t != b'trak': continue
        stbl = find(d, s, e, [b'mdia', b'minf', b'stbl'])
        stsd = find(d, *stbl, [b'stsd'])
        if d[stsd[0] + 12:stsd[0] + 16] != b'.mp3': continue
        def tab(name):
            r = find(d, *stbl, [name]); return r
        sz = tab(b'stsz'); ssize, cnt = struct.unpack_from('>II', d, sz[0] + 4)
        sizes = [ssize] * cnt if ssize else list(struct.unpack_from('>%dI' % cnt, d, sz[0] + 12))
        co = tab(b'stco'); big = False
        if co is None: co = tab(b'co64'); big = True
        n = struct.unpack_from('>I', d, co[0] + 4)[0]
        offs = list(struct.unpack_from('>%d%s' % (n, 'Q' if big else 'I'), d, co[0] + 8))
        sc = tab(b'stsc'); m = struct.unpack_from('>I', d, sc[0] + 4)[0]
        ent = [struct.unpack_from('>III', d, sc[0] + 8 + 12 * k) for k in range(m)]
        out = bytearray(); si = 0
        for ci, off in enumerate(offs):
            spc = [e2[1] for e2 in ent if e2[0] <= ci + 1][-1]
            for _ in range(spc):
                if si >= len(sizes): break
                out += d[off:off + sizes[si]]; off += sizes[si]; si += 1
        open(dst, 'wb').write(out); print('mp3: %d probek, %d B' % (si, len(out))); return
    print('brak sciezki MP3')

if __name__ == '__main__':
    s, o = sys.argv[1], sys.argv[2]
    (mov_mp3 if s.lower().endswith(('.mov', '.mp4')) else ogg_vorbis)(s, o)
