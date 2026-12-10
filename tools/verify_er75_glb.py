#!/usr/bin/env python3
"""Kontrola er75.glb bez Blendera:  python3 -I tools/verify_er75_glb.py assets/models/er75.glb [-v]"""
import json, struct, sys, os

path = sys.argv[1] if len(sys.argv) > 1 else "assets/models/er75.glb"
verbose = "-v" in sys.argv
data = open(path, "rb").read()
magic, ver, length = struct.unpack_from("<4sII", data, 0)
assert magic == b"glTF" and ver == 2, "to nie jest GLB 2.0"
clen, ctype = struct.unpack_from("<I4s", data, 12)
g = json.loads(data[20:20 + clen])
bin_off = 20 + clen
blen, btype = struct.unpack_from("<I4s", data, bin_off)
binchunk = data[bin_off + 8: bin_off + 8 + blen]
nodes, meshes, acc = g["nodes"], g.get("meshes", []), g["accessors"]
mats = g.get("materials", [])
print("plik: %s  %.2f MB  wezly %d  siatki %d  materialy %d  obrazy %d  animacje %d" % (
    path, len(data) / 1e6, len(nodes), len(meshes), len(mats), len(g.get("images", [])), len(g.get("animations", []))))
print("extensionsUsed:", g.get("extensionsUsed"), " required:", g.get("extensionsRequired"))
parent = {}
for i, n in enumerate(nodes):
    for c in n.get("children", []):
        parent[c] = i
name = lambda i: nodes[i].get("name", "#%d" % i)
byname = {n.get("name"): i for i, n in enumerate(nodes)}
roots = g["scenes"][g.get("scene", 0)]["nodes"]
print("korzenie sceny:", [name(r) for r in roots])

def mesh_tris(mi):
    t = 0
    for p in meshes[mi]["primitives"]:
        if p.get("mode", 4) != 4:
            continue
        t += acc[p["indices"]]["count"] // 3 if "indices" in p else acc[p["attributes"]["POSITION"]]["count"] // 3
    return t
tot = 0
for i, n in enumerate(nodes):
    if "mesh" in n:
        tot += mesh_tris(n["mesh"])
uniq = sum(mesh_tris(m) for m in range(len(meshes)))
print("trojkaty rysowane: %d   unikalne (w pliku): %d" % (tot, uniq))

def chain(i):
    out = []
    while i in parent:
        i = parent[i]
        out.append(name(i))
    return out

req = ["ER75"] + ["Car%d" % k for k in range(1, 5)] + ["Car%d_%s" % (k, s) for k in range(1, 5) for s in ("Ext", "Int")] + \
      ["Bogie%d" % k for k in range(1, 6)] + ["Bogie%d_WS%d" % (k, j) for k in range(1, 6) for j in (1, 2)] + \
      ["PANTO_1", "PANTO_2", "CAM_Maszynista_A", "CAM_Maszynista_B", "CAB_A", "CAB_B"] + \
      ["LGT_%s_%s" % (k, c) for k in ("Czolowe", "Gorne", "Koncowe", "Wyswietlacz") for c in "AB"] + ["LGT_Wnetrze_C%d" % k for k in range(1, 5)]
ctl = ["KluczKabiny", "Bateria", "PantografGora", "PantografDol", "WSZal", "WSWyl", "Przetwornica", "Sprezarka", "Swiatla",
       "Kierunek", "HamPostojowy", "Nastawnik", "ZaworHamulca", "Czuwak", "Syrena", "DrzwiL", "DrzwiP", "DrzwiZamknij",
       "Wycieraczki", "Oswietlenie"]
req += ["CTL_%s_%s" % (c, s) for c in ctl for s in "AB"]
req += ["%s_%s" % (c, s) for c in ("IND_Predkosc", "IND_PG", "IND_CH", "IND_Napiecie", "SCR_TFT1", "SCR_TFT2") for s in "AB"]
miss = [r for r in req if r not in byname]
print("wymagane wezly: %d, brakuje: %s" % (len(req), miss or "0"))
dups = len(nodes) - len(byname)
print("duplikaty nazw wezlow:", dups)

# extras sterownikow
bad = []
for n in nodes:
    nm = n.get("name", "")
    if nm.startswith(("CTL_", "IND_")):
        ex = n.get("extras", {})
        for k in ("typ", "os", "kat_min", "kat_max", "opis"):
            if k not in ex:
                bad.append((nm, k))
        if verbose:
            print("  %-24s %-11s os=%s kat=[%s,%s] skok=%s rodzic=%s pos=%s | %s" % (
                nm, ex.get("typ"), ex.get("os"), ex.get("kat_min"), ex.get("kat_max"), ex.get("skok"),
                name(parent[byname[nm]]), [round(v, 3) for v in n.get("translation", [0, 0, 0])], ex.get("opis")))
print("extras CTL/IND - brakujace pola:", bad or "0")

# TEXCOORD_1 na siatkach z ER75_Lakier
lak = [i for i, m in enumerate(mats) if m.get("name") == "ER75_Lakier"]
front = [i for i, m in enumerate(mats) if m.get("name") == "ER75_Front"]
def read_acc(ai, maxn=None):
    a = acc[ai]
    bv = g["bufferViews"][a["bufferView"]]
    comp = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
    assert a["componentType"] == 5126
    stride = bv.get("byteStride", 4 * comp)
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    n = a["count"] if maxn is None else min(maxn, a["count"])
    return [struct.unpack_from("<%df" % comp, binchunk, off + i * stride) for i in range(n)]
lv = []
for mi, m in enumerate(meshes):
    for p in m["primitives"]:
        if p.get("material") in lak:
            has1 = "TEXCOORD_1" in p["attributes"]
            rng = None
            if has1:
                a = acc[p["attributes"]["TEXCOORD_1"]]
                rng = (a.get("min"), a.get("max"))
            lv.append((m.get("name"), has1, rng))
print("prymitywy ER75_Lakier: %d, z TEXCOORD_1: %d" % (len(lv), sum(1 for x in lv if x[1])))
for x in lv:
    print("   ", x[0], "uv1 min/max:", x[2])
# kontrola zgodnosci uv1 = (x, y) wierzcholka w modelu (dla siatki A1_Pudlo_C1)
for ni, n in enumerate(nodes):
    if n.get("name") == "A1_Pudlo_C1":
        p = [p for p in meshes[n["mesh"]]["primitives"] if p.get("material") in lak][0]
        P = read_acc(p["attributes"]["POSITION"], 5)
        U = read_acc(p["attributes"]["TEXCOORD_1"], 5)
        # pozycja w modelu = translacje przodkow (bez obrotow w tym lancuchu)
        t = [0, 0, 0]
        i = ni
        while True:
            tr = nodes[i].get("translation", [0, 0, 0])
            t = [t[k] + tr[k] for k in range(3)]
            if i not in parent:
                break
            i = parent[i]
        for pp, uu in zip(P, U):
            print("    A1_Pudlo_C1 v_model=(%.3f, %.3f)  uv1=(%.3f, %.3f)" % (pp[0] + t[0], pp[1] + t[1], uu[0], uu[1]))
fr = [(m.get("name"), "TEXCOORD_0" in p["attributes"]) for m in meshes for p in m["primitives"] if p.get("material") in front]
print("prymitywy ER75_Front z TEXCOORD_0:", fr)

# materialy
for m in mats:
    if m.get("alphaMode", "OPAQUE") != "OPAQUE" or verbose:
        pbr = m.get("pbrMetallicRoughness", {})
        print("  mat %-28s alpha=%-6s base=%s tex=%s emis=%s" % (m.get("name"), m.get("alphaMode", "OPAQUE"),
              [round(v, 3) for v in pbr.get("baseColorFactor", [1, 1, 1, 1])], "baseColorTexture" in pbr,
              m.get("emissiveFactor")))
imgs = g.get("images", [])
print("obrazy:", [(im.get("name"), im.get("mimeType"), g["bufferViews"][im["bufferView"]]["byteLength"] // 1024) for im in imgs])

# animacje
for a in g.get("animations", []):
    chs = a["channels"]
    tmax = 0
    for s in a["samplers"]:
        tmax = max(tmax, acc[s["input"]]["max"][0])
    print("anim %-18s kanaly %d czas %.3f s  cele: %s" % (a.get("name"), len(chs), tmax,
          sorted({"%s.%s" % (name(c["target"]["node"]), c["target"]["path"]) for c in chs})))

for k in ("PANTO_1", "Bogie5", "Bogie5_WS1", "CAM_Maszynista_B", "CTL_Nastawnik_B", "DOOR_C1_1_Ym_a", "LGT_Czolowe_A"):
    if k in byname:
        n = nodes[byname[k]]
        print("  %-18s rodzic=%-10s T=%s R=%s S=%s" % (k, name(parent.get(byname[k], -1)) if byname[k] in parent else "-",
              [round(v, 4) for v in n.get("translation", [0, 0, 0])], [round(v, 4) for v in n.get("rotation", [0, 0, 0, 1])],
              n.get("scale")))
if verbose:
    def walk(i, d):
        n = nodes[i]
        if d <= 2:
            print("  " * d + name(i), "(%d dzieci)" % len(n.get("children", [])))
            for c in n.get("children", []):
                walk(c, d + 1)
    for r in roots:
        walk(r, 0)
