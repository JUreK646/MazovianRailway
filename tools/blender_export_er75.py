# =============================================================================
#  ER75 (Stadler FLIRT, KM) -> er75.glb + er75_manifest.json dla silnika ER75_Sim
#  Agent G4. Uruchamiac WYLACZNIE w tle (nigdy nie nadpisuje ER75_FLIRT.blend):
#
#   flatpak run --command=blender org.blender.Blender -b /abs/ER75_FLIRT.blend \
#       --python /abs/ER75_Sim/tools/blender_export_er75.py -- [opcje]
#
#  Opcje:  --out PLIK.glb  --manifest PLIK.json  --save-blend PLIK.blend
#          --decimate 1    (redukcja siatek tam, gdzie niewidoczna)
#          --lod1 PLIK.glb (dodatkowy plik ~300k troj., tylko nadwozie, do oddali)
#  Uklad: Blender X wzdluz skladu (kabina A po -X), Z=0 glowka szyny.
#         glTF (+Y w gore): (x, y, z)_gl = (X, Z, -Y)_blender.
# =============================================================================
import bpy, bmesh, sys, os, json, math, time
import numpy as np
from mathutils import Vector, Matrix, Quaternion
from mathutils.bvhtree import BVHTree

T0 = time.time()
def log(*a):
    print("[G4 %6.1fs]" % (time.time() - T0), *a, flush=True)

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
def arg(name, default=None):
    if name in argv:
        i = argv.index(name)
        return argv[i + 1] if i + 1 < len(argv) else True
    return default

TOOLS = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(TOOLS)
OUT = os.path.abspath(arg("--out", os.path.join(ROOT, "assets", "models", "er75.glb")))
MAN = os.path.abspath(arg("--manifest", os.path.join(ROOT, "assets", "models", "er75_manifest.json")))
SAVE = arg("--save-blend", os.path.join(TOOLS, "ER75_eksport.blend"))
DECIMATE = str(arg("--decimate", "0")) not in ("0", "False", "false", "")
LOD1 = arg("--lod1", None)
SRC = bpy.data.filepath
if SAVE and os.path.abspath(SAVE) == os.path.abspath(SRC):
    raise SystemExit("ODMOWA: nie wolno nadpisac pliku zrodlowego")

sc = bpy.context.scene
vl = bpy.context.view_layer
FPS = 30
PANTO_FRAMES = 60
sc.render.fps = FPS
sc.render.fps_base = 1.0
sc.frame_start = 0
sc.frame_end = PANTO_FRAMES
sc.frame_set(0)

CAR_X = {1: -24.1615, 2: -8.069, 3: 8.069, 4: 24.1615}
BOGIE_X = {1: -32.185, 2: -16.138, 3: 0.0, 4: 16.138, 5: 32.185}
def car_of_x(x):
    return 1 if x < -16.138 else 2 if x < 0.0 else 3 if x < 16.138 else 4

def gl(v):  # Blender -> glTF (Y w gore)
    return [round(v[0], 5), round(v[2], 5), round(-v[1], 5)]
def bl_from_gl(g):
    return Vector((g[0], -g[2], g[1]))

ISSUES = []
def issue(msg):
    ISSUES.append(msg)
    log("UWAGA:", msg)

# -----------------------------------------------------------------------------
# 1. Zbior eksportu
# -----------------------------------------------------------------------------
EXPORT_COLLS = {"ER75_A1_Pudlo", "ER75_A2_Kabiny", "ER75_A3_Wozki_Tor", "ER75_A4_Dach_Pantograf",
                "ER75_A5_Drzwi_Okna", "ER75_B1_Otwory_Szyby", "ER75_B2_Kabina_Wnetrze", "ER75_B3_Wnetrze",
                "ER75_B4_Fotele", "ER75_C1_Przod", "ER75_C2_Kabina_1do1"}
INT_COLLS = {"ER75_B2_Kabina_Wnetrze", "ER75_B3_Wnetrze", "ER75_B4_Fotele", "ER75_C2_Kabina_1do1"}
EXCLUDE = {"A3_Szyny", "A3_Podklady", "A3_Tluczen", "SC_Grunt"}

cam_src = bpy.data.objects.get("C2_Kam_Maszynista")
CAM_INFO = None
if cam_src:
    e = cam_src.matrix_world.to_euler()
    CAM_INFO = dict(pos=cam_src.matrix_world.translation.copy(), pitch_deg=round(math.degrees(e.x) - 90.0, 2),
                    fov_deg=round(math.degrees(cam_src.data.angle), 2))

INTERIOR = {}   # as_pointer -> bool
keep = []
for o in bpy.data.objects:
    cn = {c.name for c in o.users_collection}
    if not (cn & EXPORT_COLLS):
        continue
    if o.type not in ("MESH", "EMPTY", "FONT", "CURVE"):
        continue
    n = o.name
    if n.startswith(("Kursor", "BP_")) or "BACKUP" in n.upper() or n in EXCLUDE:
        continue
    if o.hide_render:
        log("pomijam (hide_render):", n)
        continue
    keep.append(o)
    INTERIOR[o.as_pointer()] = bool(cn & INT_COLLS)
keepset = set(keep)
for o in list(bpy.data.objects):
    if o not in keepset:
        bpy.data.objects.remove(o, do_unlink=True)
for o in keep:
    if o.name not in sc.collection.objects:
        sc.collection.objects.link(o)
    for c in list(o.users_collection):
        if c != sc.collection:
            c.objects.unlink(o)
for c in list(bpy.data.collections):
    bpy.data.collections.remove(c)
for o in keep:
    o.hide_viewport = False
    o.hide_select = False
    o.hide_set(False)
vl.update()
log("obiekty do eksportu:", len(keep))

def is_int(o):
    return INTERIOR.get(o.as_pointer(), False)
def set_int(o, v):
    INTERIOR[o.as_pointer()] = v

def new_obj(name, data=None, int_=False):
    o = bpy.data.objects.new(name, data)
    sc.collection.objects.link(o)
    if o.name != name:
        issue("kolizja nazwy %s -> %s" % (name, o.name))
    set_int(o, int_)
    return o

# teksty/krzywe -> siatki
dg = bpy.context.evaluated_depsgraph_get()
for o in [o for o in bpy.data.objects if o.type in ("FONT", "CURVE")]:
    me = bpy.data.meshes.new_from_object(o.evaluated_get(dg))
    n, mw, it = o.name, o.matrix_world.copy(), is_int(o)
    bpy.data.objects.remove(o, do_unlink=True)
    mo = new_obj(n, me, it)
    mo.matrix_world = mw

# modyfikatory -> zastosowane (wspolne siatki zostaja wspolne)
dg = bpy.context.evaluated_depsgraph_get()
mod_cache = {}
OBJ_DEP = {"BOOLEAN", "SHRINKWRAP", "DATA_TRANSFER", "MIRROR", "CURVE", "LATTICE", "HOOK", "SURFACE_DEFORM", "MESH_DEFORM"}
for o in [o for o in bpy.data.objects if o.type == "MESH" and len(o.modifiers)]:
    sig = tuple((m.type, m.name) for m in o.modifiers)
    key = (o.data.name, sig, o.name if any(m.type in OBJ_DEP for m in o.modifiers) else "")
    if key not in mod_cache:
        mod_cache[key] = bpy.data.meshes.new_from_object(o.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
    o.modifiers.clear()
    o.data = mod_cache[key]
log("zastosowano modyfikatory:", len(mod_cache), "unikalnych siatek")
vl.update()

# -----------------------------------------------------------------------------
# 2. Materialy: proste Principled tam, gdzie eksporter nie umie wezlow
# -----------------------------------------------------------------------------
PROC_KEEP = {"ER75_Lakier", "W_Fotel_Tkanina", "W_Podloga"}

def img_avg(img):
    try:
        if img.size[0] == 0:
            return (0.6, 0.6, 0.6, 1.0)
        px = np.empty(img.size[0] * img.size[1] * img.channels, np.float32)
        img.pixels.foreach_get(px)
        px = px.reshape(-1, img.channels)
        c = px[:, :3].mean(axis=0)
        return (float(c[0]), float(c[1]), float(c[2]), 1.0)
    except Exception:
        return (0.6, 0.6, 0.6, 1.0)

def eval_color(sock, depth=0):
    """reprezentatywny kolor (liniowy RGBA) dla gniazda wejsciowego"""
    if depth > 8:
        return None
    if not sock.is_linked:
        v = getattr(sock, "default_value", None)
        try:
            if len(v) >= 3:
                return (v[0], v[1], v[2], 1.0)
        except TypeError:
            return (float(v), float(v), float(v), 1.0) if v is not None else None
        return None
    n = sock.links[0].from_node
    if n.type == "RGB":
        v = n.outputs[0].default_value
        return (v[0], v[1], v[2], 1.0)
    if n.type == "VALTORGB":
        els = n.color_ramp.elements
        c = [sum(e.color[i] for e in els) / len(els) for i in range(3)]
        return (c[0], c[1], c[2], 1.0)
    if n.type == "TEX_IMAGE" and n.image:
        return img_avg(n.image)
    cols = []
    for i in n.inputs:
        if i.type in ("RGBA",):
            c = eval_color(i, depth + 1)
            if c:
                cols.append(c)
    if cols:
        return tuple(sum(c[k] for c in cols) / len(cols) for k in range(4))
    for i in n.inputs:
        if i.type == "SHADER" or i.is_linked:
            c = eval_color(i, depth + 1)
            if c:
                return c
    return None

def find_upstream(sock, typ, depth=0):
    if depth > 8 or not sock.is_linked:
        return None
    n = sock.links[0].from_node
    if n.type == typ:
        return n
    for i in n.inputs:
        r = find_upstream(i, typ, depth + 1)
        if r:
            return r
    return None

def principled_and_output(mat):
    nt = mat.node_tree
    outs = [n for n in nt.nodes if n.type == "OUTPUT_MATERIAL"]
    out = next((n for n in outs if n.is_active_output), outs[0] if outs else None)
    surf = out.inputs["Surface"].links[0].from_node if out and out.inputs["Surface"].is_linked else None
    return out, surf

MAT_LOG = []
def rebuild_plain(mat, base, emis=None, emis_str=0.0, rough=0.5, metal=0.0, emis_img=None, base_img=None):
    nt = mat.node_tree
    for n in list(nt.nodes):
        nt.nodes.remove(n)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    p = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(p.outputs[0], out.inputs["Surface"])
    p.inputs["Base Color"].default_value = base
    p.inputs["Roughness"].default_value = rough
    p.inputs["Metallic"].default_value = metal
    if emis is not None:
        p.inputs["Emission Color"].default_value = emis
        p.inputs["Emission Strength"].default_value = emis_str
    return p

def fix_material(mat):
    if not mat or not mat.node_tree:
        return
    out, surf = principled_and_output(mat)
    if mat.name in PROC_KEEP:
        base = None
        if surf is not None and surf.type == "BSDF_PRINCIPLED":
            base = eval_color(surf.inputs["Base Color"])
            rough = surf.inputs["Roughness"].default_value
        else:
            rough = 0.5
        if mat.name == "ER75_Lakier":
            base = (0.86, 0.86, 0.85, 1.0)
        rebuild_plain(mat, base or (0.5, 0.5, 0.5, 1.0), rough=rough)
        MAT_LOG.append((mat.name, "proceduralny -> plain (silnik odtwarza po nazwie)"))
        return
    if surf is None:
        rebuild_plain(mat, tuple(mat.diffuse_color))
        MAT_LOG.append((mat.name, "brak powierzchni -> plain"))
        return
    if surf.type != "BSDF_PRINCIPLED":
        col = eval_color(surf.inputs[0]) if len(surf.inputs) else None
        emis, es = None, 0.0
        em = surf if surf.type == "EMISSION" else None
        if em is None:
            for n in mat.node_tree.nodes:
                if n.type == "EMISSION":
                    em = n
        if em is not None:
            emis = eval_color(em.inputs["Color"]) or (1, 1, 1, 1)
            es = em.inputs["Strength"].default_value
        rebuild_plain(mat, col or tuple(mat.diffuse_color), emis, es)
        MAT_LOG.append((mat.name, "shader %s -> Principled" % surf.type))
        return
    nt = mat.node_tree
    p = surf
    acts = []
    for sname in ("Base Color", "Emission Color"):
        s = p.inputs[sname]
        if not s.is_linked:
            continue
        src = s.links[0].from_node
        if src.type == "TEX_IMAGE" and s.links[0].from_socket.name == "Color":
            continue
        img = find_upstream(s, "TEX_IMAGE")
        if img is not None and img.image is not None:
            nt.links.remove(s.links[0])
            nt.links.new(img.outputs["Color"], s)
            acts.append("%s<-obraz" % sname)
        else:
            c = eval_color(s) or (0.6, 0.6, 0.6, 1.0)
            nt.links.remove(s.links[0])
            s.default_value = c
            acts.append("%s=kolor" % sname)
    for s in p.inputs:
        if s.name in ("Base Color", "Emission Color") or not s.is_linked:
            continue
        lk = s.links[0]
        if s.name == "Alpha" and lk.from_node.type == "TEX_IMAGE" and lk.from_socket.name == "Alpha":
            continue
        if s.name == "Normal" and lk.from_node.type == "NORMAL_MAP" and find_upstream(lk.from_node.inputs["Color"], "TEX_IMAGE"):
            continue
        nt.links.remove(lk)
        acts.append("odlaczono %s" % s.name)
    # obrazy: mapowanie przez wezel Mapping -> KHR_texture_transform (loader tego nie czyta)
    for n in nt.nodes:
        if n.type == "TEX_IMAGE" and n.inputs["Vector"].is_linked:
            src = n.inputs["Vector"].links[0].from_node
            if src.type == "MAPPING":
                sc_ = src.inputs["Scale"].default_value
                if any(abs(x - 1.0) > 1e-4 for x in sc_) or any(abs(x) > 1e-4 for x in src.inputs["Location"].default_value):
                    issue("material %s: Mapping z transformacja (KHR_texture_transform)" % mat.name)
    if acts:
        MAT_LOG.append((mat.name, ", ".join(acts)))

def make_glass(mat, alpha, tint):
    out, surf = principled_and_output(mat)
    if surf is None or surf.type != "BSDF_PRINCIPLED":
        surf = rebuild_plain(mat, tint)
    for s in list(surf.inputs):
        if s.is_linked:
            mat.node_tree.links.remove(s.links[0])
    surf.inputs["Base Color"].default_value = tint
    surf.inputs["Alpha"].default_value = alpha
    surf.inputs["Roughness"].default_value = 0.05
    surf.inputs["Metallic"].default_value = 0.0
    try:
        surf.inputs["Transmission Weight"].default_value = 0.0
    except KeyError:
        pass
    try:
        mat.surface_render_method = "BLENDED"
    except Exception:
        pass
    try:
        mat.blend_method = "BLEND"
    except Exception:
        pass

used_mats = set()
for o in bpy.data.objects:
    if o.type == "MESH":
        for s in o.material_slots:
            if s.material:
                used_mats.add(s.material)
for m in sorted(used_mats, key=lambda m: m.name):
    try:
        fix_material(m)
    except Exception as ex:
        issue("material %s: %s" % (m.name, ex))
GLASS = []
for m in used_mats:
    n = m.name
    out, surf = principled_and_output(m)
    trans = 0.0
    if surf is not None and surf.type == "BSDF_PRINCIPLED":
        try:
            trans = surf.inputs["Transmission Weight"].default_value
        except KeyError:
            pass
    if "Szyba" in n or "Szklo" in n:
        a = 0.22 if n == "ER75_Szyba" else (0.55 if "Mat" in n else 0.3)
        make_glass(m, a, (0.06, 0.08, 0.09, 1.0) if n == "ER75_Szyba" else (0.75, 0.8, 0.82, 1.0))
        GLASS.append(n)
    elif trans > 0.5 or n in ("C1_Klosz",):
        make_glass(m, 0.3, (0.9, 0.9, 0.92, 1.0))
        GLASS.append(n)
for n, a in MAT_LOG:
    log("  mat", n, ":", a)
log("szklo (alpha blend):", GLASS)

# -----------------------------------------------------------------------------
# 3. Livery: drugi kanal UV = (X_world, Z_world) przed zmiana rodzicow
# -----------------------------------------------------------------------------
LIVERY = []
def add_livery(o):
    me = o.data
    idx = [i for i, s in enumerate(o.material_slots) if s.material and s.material.name == "ER75_Lakier"]
    if not idx or len(me.polygons) == 0:
        return
    mi = np.zeros(len(me.polygons), np.int32)
    me.polygons.foreach_get("material_index", mi)
    if not np.isin(mi, idx).any():
        return
    if me.users > 1:
        o.data = me = me.copy()
    co = np.zeros(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    M = np.array(o.matrix_world, dtype=np.float64)
    w = co @ M[:3, :3].T + M[:3, 3]
    vi = np.zeros(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", vi)
    uv = np.empty((len(me.loops), 2), np.float32)
    uv[:, 0] = w[vi, 0]
    uv[:, 1] = 1.0 - w[vi, 2]          # eksporter odwraca V: v_gl = 1 - v -> Z_world
    if len(me.uv_layers) > 1:
        issue("%s: usuwam dodatkowe warstwy UV %s" % (o.name, [l.name for l in me.uv_layers][1:]))
        while len(me.uv_layers) > 1:
            me.uv_layers.remove(me.uv_layers[-1])
    if len(me.uv_layers) == 0:
        l0 = me.uv_layers.new(name="UVMap")
        l0.data.foreach_set("uv", uv.ravel())
    l1 = me.uv_layers.new(name="Livery_XZ")
    l1.data.foreach_set("uv", uv.ravel())
    me.uv_layers.active_index = 0
    try:
        me.uv_layers[0].active_render = True
    except Exception:
        pass
    LIVERY.append(o.name)
for o in [o for o in bpy.data.objects if o.type == "MESH"]:
    add_livery(o)
log("livery uv1 na", len(LIVERY), "obiektach")

# -----------------------------------------------------------------------------
# 4. Pantografy: wypalenie animacji podnoszenia (sterowniki -> klatki kluczowe)
# -----------------------------------------------------------------------------
def descendants(o):
    out = []
    for c in o.children:
        out.append(c)
        out += descendants(c)
    return out

def iter_fcurves(act):
    try:
        return list(act.fcurves)
    except Exception:
        pass
    res = []
    try:
        for layer in act.layers:
            for st in layer.strips:
                for cb in st.channelbags:
                    res += list(cb.fcurves)
    except Exception:
        pass
    return res

PANTO = {}
for k, rn in ((1, "A4_Pantograf_1"), (2, "A4_Pantograf_2")):
    root = bpy.data.objects.get(rn)
    if root is None:
        issue("brak %s" % rn)
        continue
    desc = descendants(root)
    head = bpy.data.objects.get("A4_P%d_Nakladki_Stykowe" % k)
    root["podniesienie"] = 0.0
    root.keyframe_insert('["podniesienie"]', frame=0)
    root["podniesienie"] = 1.0
    root.keyframe_insert('["podniesienie"]', frame=PANTO_FRAMES)
    for fc in iter_fcurves(root.animation_data.action):
        for kp in fc.keyframe_points:
            kp.interpolation = "LINEAR"
    samples = {o.name: [] for o in desc}
    table = []
    hv = np.array([v.co[:] for v in head.data.vertices]) if head else None
    for f in range(PANTO_FRAMES + 1):
        sc.frame_set(f)
        dgx = bpy.context.evaluated_depsgraph_get()
        for o in desc:
            ev = o.evaluated_get(dgx)
            samples[o.name].append(ev.matrix_basis.copy())
        if head is not None:
            M = np.array(head.evaluated_get(dgx).matrix_world)
            w = hv @ M[:3, :3].T + M[:3, 3]
            table.append((round(f / FPS, 4), float(w[:, 2].max()), float(w[:, 0].mean())))
    sc.frame_set(0)
    root.animation_data_clear()
    root["podniesienie"] = 0.0
    animated = []
    for o in desc:
        mats = samples[o.name]
        if o.animation_data:
            for d in list(o.animation_data.drivers):
                o.animation_data.drivers.remove(d)
        var = max(abs(a - b) for M in mats for ra, rb in zip(M, mats[0]) for a, b in zip(ra, rb))
        if var < 1e-6:
            o.animation_data_clear()
            o.matrix_basis = mats[0]
            continue
        o.animation_data_clear()
        o.rotation_mode = "QUATERNION"
        act = bpy.data.actions.new("PANTO_%d_Podnies__%s" % (k, o.name))
        o.animation_data_create()
        o.animation_data.action = act
        prevq = None
        for f, M in enumerate(mats):
            loc, q, s = M.decompose()
            if prevq is not None:
                q.make_compatible(prevq)
            prevq = q
            o.location = loc
            o.rotation_quaternion = q
            o.scale = s
            for dp in ("location", "rotation_quaternion", "scale"):
                o.keyframe_insert(dp, frame=f)
        for fc in iter_fcurves(act):
            for kp in fc.keyframe_points:
                kp.interpolation = "LINEAR"
        tr = o.animation_data.nla_tracks.new()
        tr.name = "PANTO_%d_Podnies" % k
        st = tr.strips.new("PANTO_%d_Podnies" % k, 0, act)
        try:
            if getattr(st, "action_slot", None) is None and len(act.slots):
                st.action_slot = act.slots[0]
        except Exception as ex:
            issue("slot NLA %s: %s" % (o.name, ex))
        o.animation_data.action = None
        o.matrix_basis = mats[0]
        animated.append(o.name)
    root.name = "PANTO_%d" % k
    del root["podniesienie"]   # sterowanie tylko przez klip (sterowniki usuniete)
    z0, z1 = table[0][1], table[-1][1]
    t560 = None
    for (ta, za, _), (tb, zb, _) in zip(table, table[1:]):
        if za <= 5.60 <= zb:
            t560 = ta + (5.60 - za) / (zb - za) * (tb - ta)
    PANTO[k] = dict(node="PANTO_%d" % k, clip="PANTO_%d_Podnies" % k, animated=animated, table=table,
                    z0=z0, z1=z1, t560=t560, car=2 if k == 1 else 3)
    log("PANTO_%d: animowane %s, glowica %.3f -> %.3f m, t(5.60)=%s" % (k, animated, z0, z1, t560))
sc.frame_set(0)
vl.update()

# -----------------------------------------------------------------------------
# narzedzia: czesci luzne, wycinanie fragmentow siatki
# -----------------------------------------------------------------------------
def loose_parts(me):
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    seen = set()
    parts = []
    for f in bm.faces:
        if f.index in seen:
            continue
        stack = [f]
        comp = []
        seen.add(f.index)
        while stack:
            x = stack.pop()
            comp.append(x.index)
            for e in x.edges:
                for g in e.link_faces:
                    if g.index not in seen:
                        seen.add(g.index)
                        stack.append(g)
        parts.append(comp)
    # srodki bbox
    co = np.array([v.co[:] for v in bm.verts])
    fv = [[v.index for v in f.verts] for f in bm.faces]
    fmat = [f.material_index for f in bm.faces]
    fcen = [co[fv[i]].mean(axis=0) for i in range(len(fv))]
    info = []
    for comp in parts:
        vs = sorted({i for fi in comp for i in fv[fi]})
        lo, hi = co[vs].min(axis=0), co[vs].max(axis=0)
        info.append(dict(faces=comp, lo=Vector(lo), hi=Vector(hi), c=Vector((lo + hi) / 2),
                         mats={fmat[fi] for fi in comp}))
    bm.free()
    return info, fcen

def clean_bm(bm):
    bmesh.ops.delete(bm, geom=[e for e in bm.edges if not e.link_faces], context="EDGES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")

def piece_mesh(src_me, faces, xform, name):
    bm = bmesh.new()
    bm.from_mesh(src_me)
    bm.faces.ensure_lookup_table()
    fs = set(faces)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.index not in fs], context="FACES_ONLY")
    clean_bm(bm)
    bm.transform(xform)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for m in src_me.materials:
        me.materials.append(m)
    return me

def remove_faces(src_me, faces):
    bm = bmesh.new()
    bm.from_mesh(src_me)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[i] for i in set(faces)], context="FACES_ONLY")
    clean_bm(bm)
    bm.to_mesh(src_me)
    bm.free()
    src_me.update()

MESH_DEDUP = {}
def dedup(me):
    co = np.zeros(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", co)
    mi = np.zeros(len(me.polygons), np.int32)
    me.polygons.foreach_get("material_index", mi)
    uvb = b""
    for l in me.uv_layers:
        a = np.zeros(len(me.loops) * 2, np.float32)
        l.data.foreach_get("uv", a)
        uvb += np.round(a, 4).tobytes()
    key = (np.round(co, 4).tobytes(), mi.tobytes(), uvb, tuple(m.name if m else "" for m in me.materials))
    h = hash(key)
    if h in MESH_DEDUP:
        bpy.data.meshes.remove(me)
        return MESH_DEDUP[h]
    MESH_DEDUP[h] = me
    return me

def mat_index(me, name):
    for i, m in enumerate(me.materials):
        if m and m.name == name:
            return i
    return -1

EXPLICIT_PARENT = {}   # nazwa obiektu -> nazwa rodzica (pusty wezel)
EXTRAS = {}            # nazwa -> dict wlasciwosci (glTF extras)

# -----------------------------------------------------------------------------
# 5. Drzwi: kazde skrzydlo osobno, szyba jako dziecko
# -----------------------------------------------------------------------------
import re
DOORS = []
door_cache = {}
for o in sorted([o for o in bpy.data.objects if re.match(r"^A5_Drzwi_\d_(Ym|Yp)$", o.name)], key=lambda o: o.name):
    m = re.match(r"^A5_Drzwi_(\d)_(Ym|Yp)$", o.name)
    N, side = int(m.group(1)), m.group(2)
    mw = o.matrix_world.copy()
    axis_x = mw.translation.x
    car = car_of_x(axis_x)
    n_in_car = 1 if N % 2 == 1 else 2
    me = o.data
    if me.name not in door_cache:
        info, fcen = loose_parts(me)
        sz = lambda p: p["hi"] - p["lo"]
        groups = {"a": [], "b": [], "a_g": [], "b_g": []}
        szyba = {i for i, mm in enumerate(me.materials) if mm and "Szyba" in mm.name}
        for p in info:
            s = sz(p)
            if s.x > 1.2:
                continue                                   # rama/uszczelka obwodowa - zostaje
            if s.x < 0.08 and abs(p["c"].x) < 0.03:        # srodkowa uszczelka - dzielona
                for fi in p["faces"]:
                    groups["a" if fcen[fi][0] < 0 else "b"].append(fi)
                continue
            k = "a" if p["c"].x < 0 else "b"
            if p["mats"] & szyba:
                groups[k + "_g"] += p["faces"]
            else:
                groups[k] += p["faces"]
        pieces = {}
        for k in "ab":
            cs = [p for p in info if set(p["faces"]) & set(groups[k])]
            lo = Vector([min(p["lo"][i] for p in cs) for i in range(3)])
            hi = Vector([max(p["hi"][i] for p in cs) for i in range(3)])
            org = (lo + hi) / 2
            X = Matrix.Translation(-org)
            leaf = dedup(piece_mesh(me, groups[k], X, "DOOR_%s_%s" % (side, k)))
            glass = dedup(piece_mesh(me, groups[k + "_g"], X, "DOOR_%s_%s_Szyba" % (side, k))) if groups[k + "_g"] else None
            pieces[k] = (leaf, glass, org)
        remove_faces(me, groups["a"] + groups["b"] + groups["a_g"] + groups["b_g"])
        door_cache[me.name] = pieces
    pieces = door_cache[me.name]
    for k in "ab":
        leaf, glass, org = pieces[k]
        nm = "DOOR_C%d_%d_%s_%s" % (car, n_in_car, side, k)
        lo = new_obj(nm, leaf)
        lo.matrix_world = mw @ Matrix.Translation(org)
        EXPLICIT_PARENT[nm] = "Car%d_Ext" % car
        if glass:
            go = new_obj(nm + "_Szyba", glass)
            go.parent = lo
            go.matrix_parent_inverse = Matrix.Identity(4)
            go.matrix_basis = Matrix.Identity(4)
        wpos = mw @ org
        out_dir = [0.0, 0.0, 1.0] if side == "Ym" else [0.0, 0.0, -1.0]  # glTF: -Y_bl = +Z_gl
        EXTRAS[nm] = {"typ": "drzwi", "czlon": car, "nr": n_in_car, "strona": side, "skrzydlo": k,
                      "os_drzwi_x": round(axis_x, 4), "przesuw": [-0.65 if k == "a" else 0.65, 0.0, 0.0],
                      "odsuniecie": [0.0, 0.0, 0.04 * out_dir[2]],
                      "opis": "Drzwi człon %d nr %d strona %s skrzydło %s" % (car, n_in_car, "lewa(-Y)" if side == "Ym" else "prawa(+Y)", k)}
        DOORS.append(dict(name=nm, glass=nm + "_Szyba" if glass else None, car=car, nr=n_in_car, side=side, leaf=k,
                          axis_x=axis_x, pos=wpos))
    o.name = "A5_DrzwiRama_%d_%s" % (N, side)
log("drzwi: %d skrzydel, %d unikalnych siatek skrzydel" % (len(DOORS), len({id(v[0]) for p in door_cache.values() for v in p.values()})))

# -----------------------------------------------------------------------------
# 6. Swiatla czolowe/gorne/koncowe z A2_Swiatla_A/B
# -----------------------------------------------------------------------------
LIGHTS = []
for cab in "AB":
    src = bpy.data.objects.get("A2_Swiatla_%s" % cab)
    if src is None:
        issue("brak A2_Swiatla_%s" % cab)
        continue
    me = src.data
    mw = src.matrix_world.copy()
    info, fcen = loose_parts(me)
    iw = mat_index(me, "ER75_Swiatlo")
    ir = {mat_index(me, "ER75_Swiatlo_Czerwone"), mat_index(me, "C1_Czerwone_Zgaszone")} - {-1}
    grp = {"Czolowe": [], "Gorne": [], "Koncowe": []}
    lamps = {"Czolowe": [], "Gorne": [], "Koncowe": []}
    for p in info:
        c = mw @ p["c"]
        if iw in p["mats"] and len(p["mats"]) == 1:
            k = "Gorne" if c.z > 3.0 else "Czolowe"
        elif p["mats"] & ir:
            k = "Koncowe"
        else:
            continue
        grp[k] += p["faces"]
        lamps[k].append(c)
    redi = mat_index(me, "ER75_Swiatlo_Czerwone")
    sgn = -1.0 if cab == "A" else 1.0
    for k, faces in grp.items():
        if not faces:
            issue("brak czesci swiatla %s_%s" % (k, cab))
            continue
        cs = lamps[k]
        lo = Vector([min(c[i] for c in cs) for i in range(3)])
        hi = Vector([max(c[i] for c in cs) for i in range(3)])
        org = (lo + hi) / 2
        pme = piece_mesh(me, faces, Matrix.Translation(-org) @ mw, "LGT_%s_%s" % (k, cab))
        if k == "Koncowe" and redi >= 0:
            pme.polygons.foreach_set("material_index", [redi] * len(pme.polygons))
        nm = "LGT_%s_%s" % (k, cab)
        lo_ = new_obj(nm, pme)
        lo_.matrix_world = Matrix.Translation(org)
        EXPLICIT_PARENT[nm] = "Car%d_Ext" % (1 if cab == "A" else 4)
        # skupiska lamp (lewa/prawa)
        clusters = {}
        for c in cs:
            key = (int(np.sign(round(c.y, 2))), round(c.z / 0.5))
            clusters.setdefault(key, []).append(c)
        lamp_pos = [sum(v, Vector()) / len(v) for v in clusters.values()]
        col = {"Czolowe": [1.0, 0.97, 0.9], "Gorne": [1.0, 0.97, 0.9], "Koncowe": [1.0, 0.05, 0.03]}[k]
        EXTRAS[nm] = {"typ": "swiatlo", "rodzaj": k.lower(), "kabina": cab, "kolor": col,
                      "kierunek": [sgn, 0.0, 0.0],
                      "lampy": [gl(lp - org) for lp in lamp_pos],
                      "opis": {"Czolowe": "Reflektory czołowe dolne (białe)", "Gorne": "Reflektor górny",
                               "Koncowe": "Światła końcowe (czerwone)"}[k] + " – kabina " + cab}
        LIGHTS.append(dict(name=nm, kind=k, cab=cab, pos=org, lamps=lamp_pos, dir=[sgn, 0, 0], color=col))
    remove_faces(me, grp["Czolowe"] + grp["Gorne"] + grp["Koncowe"])

for cab in "AB":
    o = bpy.data.objects.get("C1_Wyswietlacz_%s" % cab)
    if o:
        o.name = "LGT_Wyswietlacz_%s" % cab
        bb = [o.matrix_world @ Vector(c) for c in o.bound_box]
        cen = sum(bb, Vector()) / 8
        sgn = -1.0 if cab == "A" else 1.0
        EXTRAS[o.name] = {"typ": "swiatlo", "rodzaj": "wyswietlacz", "kabina": cab, "kolor": [1.0, 0.6, 0.1],
                          "kierunek": [sgn, 0.0, 0.0], "opis": "Tablica kierunkowa LED – kabina " + cab}
        LIGHTS.append(dict(name=o.name, kind="Wyswietlacz", cab=cab, pos=cen, lamps=[cen], dir=[sgn, 0, 0], color=[1, 0.6, 0.1]))
    else:
        issue("brak C1_Wyswietlacz_%s" % cab)
for o in sorted([o for o in bpy.data.objects if o.name.startswith("B3_Linia_Swiatla")], key=lambda o: o.name):
    bb = [o.matrix_world @ Vector(c) for c in o.bound_box]
    cen = sum(bb, Vector()) / 8
    car = car_of_x(cen.x)
    nm = "LGT_Wnetrze_C%d" % car
    if bpy.data.objects.get(nm):
        issue("drugi obiekt linii swiatla w czlonie %d: %s" % (car, o.name))
        continue
    o.name = nm
    ln = max(v.x for v in bb) - min(v.x for v in bb)
    EXTRAS[nm] = {"typ": "swiatlo", "rodzaj": "wnetrze", "czlon": car, "kolor": [1.0, 0.98, 0.94],
                  "kierunek": [0.0, -1.0, 0.0], "dlugosc": round(ln, 3), "opis": "Oświetlenie sufitowe LED – człon %d" % car}
    LIGHTS.append(dict(name=nm, kind="Wnetrze", cab=None, pos=cen, lamps=[cen], dir=[0, -1, 0], color=[1, 0.98, 0.94], length=ln))
log("swiatla:", [l["name"] for l in LIGHTS])

# -----------------------------------------------------------------------------
# 7. Sterowniki kabiny (CTL_*), wskazniki (IND_*), ekrany (SCR_*)
# -----------------------------------------------------------------------------
def nrm(v):
    return Vector(v).normalized()
UP = Vector((0, 0, 1))
# panel srodkowy fC (nachylenie 62 st.), skrzydlo prawe fR (obrot 40, nachylenie 65), polka prawa, konsola hamulca
N_C = Vector((math.sin(math.radians(62)), 0.0, math.cos(math.radians(62))))
A_R = Vector((math.sin(math.radians(40)), math.cos(math.radians(40)), 0.0))
_nh = Vector((A_R.y, -A_R.x, 0.0))
D_R = (_nh * math.cos(math.radians(65)) + Vector((0, 0, -1)) * math.sin(math.radians(65))).normalized()
N_R = A_R.cross(-D_R).normalized()
_s = (1.895 - 1.915) / (-35.15 + 35.90)
_A3 = Vector((A_R.x, A_R.y, _s * A_R.x)).normalized()
_D3 = Vector((A_R.y, -A_R.x, _s * A_R.y)).normalized()
N_SR = _A3.cross(-_D3).normalized()
_DV = nrm((0.55, 0.0, -0.835))
N_V = Vector((0, 1, 0)).cross(-_DV).normalized()

def glv(v):
    return [round(v[0], 5), round(v[2], 5), round(-v[1], 5)]

PRESS = glv(-UP)   # kierunek wcisniecia przycisku na poziomej polce (w dol)
BTN = lambda opis, skok=0.004, tryb="chwilowy": dict(typ="przycisk", os=PRESS, kat_min=0.0, kat_max=0.0, skok=skok, opis=opis, tryb=tryb)

# Pozycje (swiat, kabina A) srodkow czesci luznych z C2_Sterowniki_A ("S") i C2_Przyrzady_A ("P")
CTL_SPECS = [
    # nazwa, zrodlo, czesci ruchome, punkt obrotu (Vector | ("part", c) | ("partoff", c, wektor)), wlasciwosci
    ("CTL_KluczKabiny", "P", [(-35.544, 1.005, 2.122)], ("part", (-35.552, 1.012, 2.117)),
     dict(typ="klucz", os=glv(-N_R), kat_min=0.0, kat_max=90.0, skok=0.0, opis="Klucz kabiny – aktywacja pulpitu (obrót w prawo)",
          pozycje={"wyl": 0.0, "zal": 90.0})),
    ("CTL_Bateria", "P", [(-35.585, 0.897, 2.056)], ("partoff", (-35.585, 0.897, 2.056), -N_R * 0.009),
     dict(typ="przelacznik", os=glv(A_R), kat_min=-25.0, kat_max=25.0, skok=0.0, opis="Bateria – załącz / wyłącz",
          pozycje={"wyl": -25.0, "zal": 25.0})),
    ("CTL_PantografGora", "S", [(-35.685, -0.540, 1.943)], ("part", (-35.685, -0.540, 1.943)), BTN("Pantograf – podnieś")),
    ("CTL_PantografDol", "S", [(-35.685, -0.512, 1.943)], ("part", (-35.685, -0.512, 1.943)), BTN("Pantograf – opuść")),
    ("CTL_WSZal", "S", [(-35.685, -0.484, 1.943)], ("part", (-35.685, -0.484, 1.943)), BTN("Wyłącznik szybki – załącz")),
    ("CTL_WSWyl", "S", [(-35.685, -0.456, 1.943)], ("part", (-35.685, -0.456, 1.943)), BTN("Wyłącznik szybki – wyłącz")),
    ("CTL_Przetwornica", "S", [(-35.685, -0.428, 1.943)], ("part", (-35.685, -0.428, 1.943)), BTN("Przetwornica statyczna – załącz/wyłącz", tryb="zatrzaskowy")),
    ("CTL_Sprezarka", "S", [(-35.685, -0.400, 1.943)], ("part", (-35.685, -0.400, 1.943)), BTN("Sprężarka główna – załącz/wyłącz", tryb="zatrzaskowy")),
    ("CTL_Swiatla", "S", [(-35.790, -0.700, 1.953)], Vector((-35.79, -0.70, 1.9346)),
     dict(typ="obrotowy", os=glv(-UP), kat_min=-45.0, kat_max=90.0, skok=0.0, opis="Przełącznik świateł zewnętrznych",
          pozycje={"koncowe": -45.0, "wyl": 0.0, "dzienne": 45.0, "drogowe": 90.0})),
    ("CTL_Kierunek", "S", [(-35.691, 0.460, 1.976), (-35.689, 0.425, 2.043), (-35.692, 0.480, 1.938)], ("part", (-35.692, 0.480, 1.938)),
     dict(typ="przelacznik", os=glv(-N_SR), kat_min=-40.0, kat_max=40.0, skok=0.0, opis="Nastawnik kierunku jazdy (tył – 0 – przód)",
          pozycje={"tyl": -40.0, "zero": 0.0, "przod": 40.0})),
    ("CTL_HamPostojowy", "S", [(-35.655, -0.540, 1.943)], ("part", (-35.655, -0.540, 1.943)), BTN("Hamulec postojowy – zahamuj / odhamuj", tryb="zatrzaskowy")),
    ("CTL_Nastawnik", "S", [(-35.520, 0.370, 1.999), (-35.520, 0.370, 2.046), (-35.520, 0.370, 1.939), (-35.520, 0.370, 2.083), (-35.520, 0.370, 2.114)],
     Vector((-35.52, 0.37, 1.9313)),
     dict(typ="dzwignia", os=[0.0, 0.0, 1.0], kat_min=-25.0, kat_max=25.0, skok=0.0,
          opis="Nastawnik jazdy i hamowania (od siebie – jazda, do siebie – hamowanie)",
          pozycje={"hamowanie_max": -25.0, "zero": 0.0, "jazda_max": 25.0})),
    ("CTL_ZaworHamulca", "S", [(-35.263, -0.466, 1.700), (-35.290, -0.491, 1.733), (-35.305, -0.510, 1.763)], ("part", (-35.305, -0.510, 1.763)),
     dict(typ="obrotowy", os=glv(-N_V), kat_min=-30.0, kat_max=120.0, skok=0.0, opis="Zawór hamulca zespolonego (kurek maszynisty)",
          pozycje={"napelnianie": -30.0, "jazda": 0.0, "odciecie": 20.0, "hamowanie_min": 35.0, "hamowanie_max": 85.0, "nagle": 120.0})),
    ("CTL_Czuwak", "S", [(-35.740, -0.615, 1.961)], ("part", (-35.740, -0.615, 1.961)), BTN("Czuwak – potwierdzenie (SHP/CA)", skok=0.008)),
    ("CTL_Syrena", "S", [(-35.290, 0.690, 1.953)], ("part", (-35.290, 0.690, 1.953)), BTN("Syrena (sygnał Rp)", skok=0.006)),
    ("CTL_DrzwiL", "S", [(-35.655, -0.512, 1.943)], ("part", (-35.655, -0.512, 1.943)), BTN("Drzwi lewe – zwolnienie")),
    ("CTL_DrzwiP", "NEW", [], None, BTN("Drzwi prawe – zwolnienie")),
    ("CTL_DrzwiZamknij", "S", [(-35.655, -0.456, 1.943)], ("part", (-35.655, -0.456, 1.943)), BTN("Drzwi – zamknij wszystkie")),
    ("CTL_Wycieraczki", "S", [(-35.598, 0.570, 1.975), (-35.626, 0.581, 2.044), (-35.582, 0.564, 1.936)], ("part", (-35.582, 0.564, 1.936)),
     dict(typ="obrotowy", os=glv(-N_SR), kat_min=0.0, kat_max=90.0, skok=0.0, opis="Wycieraczki",
          pozycje={"wyl": 0.0, "interwal": 30.0, "wolno": 60.0, "szybko": 90.0})),
    ("CTL_Oswietlenie", "S", [(-35.800, -0.580, 1.954)], Vector((-35.80, -0.58, 1.94493)),
     dict(typ="przelacznik", os=[1.0, 0.0, 0.0], kat_min=-20.0, kat_max=20.0, skok=0.0, opis="Oświetlenie kabiny i przedziałów",
          pozycje={"wyl": -20.0, "zal": 20.0})),
]
GAUGE = lambda opis, vmin, vmax, jedn: dict(typ="wskaznik", os=glv(-N_C), kat_min=0.0, kat_max=270.0, skok=0.0, opis=opis,
                                           wartosc_min=vmin, wartosc_max=vmax, jednostka=jedn, tryb="wskazowka")
IND_SPECS = [
    # nazwa, czesci, pivot-part, obrot do zera [deg, CCW patrzac od maszynisty], props
    ("IND_Predkosc", [(-35.942, -0.006, 2.131), (-35.947, 0.006, 2.143)], (-35.947, 0.006, 2.143), 0.0, GAUGE("Prędkościomierz", 0.0, 160.0, "km/h")),
    ("IND_PG", [(-35.942, 0.320, 2.149), (-35.934, 0.320, 2.135)], (-35.934, 0.320, 2.135), 135.0, GAUGE("Ciśnienie w przewodzie głównym (PG)", 0.0, 10.0, "bar")),
    ("IND_ZG", [(-35.934, 0.336, 2.133)], (-35.934, 0.320, 2.135), 232.2, GAUGE("Ciśnienie w zbiorniku głównym (ZG), biała wskazówka", 0.0, 10.0, "bar")),
    ("IND_CH", [(-35.936, 0.452, 2.137), (-35.929, 0.460, 2.126)], (-35.929, 0.460, 2.126), 102.6, GAUGE("Ciśnienie w cylindrach hamulcowych (CH)", 0.0, 10.0, "bar")),
]
SCR_SPECS = [
    ("SCR_TFT1", [(-35.948, -0.268, 2.113)], "Ekran TFT1 – diagnostyka / prędkość zadana"),
    ("SCR_TFT2", [(-35.824, 0.650, 2.085)], "Ekran TFT2 – PIXY / ETCS"),
]

srcS_A, srcS_B = bpy.data.objects.get("C2_Sterowniki_A"), bpy.data.objects.get("C2_Sterowniki_B")
srcP_A, srcP_B = bpy.data.objects.get("C2_Przyrzady_A"), bpy.data.objects.get("C2_Przyrzady_B")
for a, b in ((srcS_A, srcS_B), (srcP_A, srcP_B)):
    if a and b and a.data != b.data:
        issue("%s i %s maja rozne siatki - ujednolicam" % (a.name, b.name))
        b.data = a.data
R_AB = srcS_B.matrix_world @ srcS_A.matrix_world.inverted()
CTLS = []    # wpisy manifestu

def part_db(src):
    info, fcen = loose_parts(src.data)
    for p in info:
        p["w"] = src.matrix_world @ p["c"]
    return info

PDB = {"S": part_db(srcS_A), "P": part_db(srcP_A)}
USED = {"S": set(), "P": set()}
def find_part(db, c, tol=0.006):
    c = Vector(c)
    best, bd = None, 1e9
    for i, p in enumerate(PDB[db]):
        d = (p["w"] - c).length
        if d < bd:
            best, bd = i, d
    if bd > tol:
        return None
    return best

def emit_pair(base, me, M_A, props, src_key, parent_base="CAB"):
    """tworzy wezly _A i _B (wspolna siatka); M_A = macierz swiatowa wezla A"""
    names = []
    for cab, M in (("A", M_A), ("B", R_AB @ M_A)):
        nm = "%s_%s" % (base, cab)
        o = new_obj(nm, me, True)
        o.matrix_world = M
        EXPLICIT_PARENT[nm] = "CAB_%s" % cab
        p = dict(props)
        p["kabina"] = cab
        EXTRAS[nm] = p
        names.append(nm)
    return names

def split_spec(src_key, parts_w, pivot_w, rot_axis=None, rot_deg=0.0, name="X"):
    src = srcS_A if src_key == "S" else srcP_A
    idx = []
    for c in parts_w:
        i = find_part(src_key, c)
        if i is None:
            issue("%s: nie znaleziono czesci przy %s" % (name, c))
            continue
        if i in USED[src_key]:
            issue("%s: czesc %d juz uzyta" % (name, i))
            continue
        idx.append(i)
    if not idx:
        return None, []
    faces = [f for i in idx for f in PDB[src_key][i]["faces"]]
    M_A = Matrix.Translation(pivot_w)
    X = M_A.inverted() @ src.matrix_world
    if rot_axis is not None and abs(rot_deg) > 1e-6:
        X = Matrix.Rotation(math.radians(rot_deg), 4, rot_axis) @ X
    me = piece_mesh(src.data, faces, X, name)
    for i in idx:
        USED[src_key].add(i)
    return (me, M_A), faces

REMOVE = {"S": [], "P": []}
def resolve_pivot(src_key, pv):
    if isinstance(pv, Vector):
        return pv.copy()
    if pv[0] == "part":
        i = find_part(src_key, pv[1])
        return PDB[src_key][i]["w"].copy() if i is not None else Vector(pv[1])
    if pv[0] == "partoff":
        i = find_part(src_key, pv[1])
        base = PDB[src_key][i]["w"] if i is not None else Vector(pv[1])
        return base + pv[2]
    raise ValueError(pv)

# --- nowy przycisk (gdy brak pasujacej geometrii): podswietlany, kolorowa nasadka
def box_mesh(name, size, mats, frame=Matrix.Identity(4), z0=0.0, bevel=0.0):
    bm = bmesh.new()
    sx, sy, sz = size
    r = bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(sx, sy, sz), verts=bm.verts)
    bmesh.ops.translate(bm, vec=(0, 0, z0 + sz / 2), verts=bm.verts)
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=[e for e in bm.edges], offset=bevel, segments=2, affect="EDGES", profile=0.5, clamp_overlap=True)
    bm.transform(frame)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for m in mats:
        me.materials.append(bpy.data.materials.get(m))
    for p in me.polygons:
        p.use_smooth = False
    return me

def shelf_z(x, y):
    pul = bpy.data.objects.get("C2_Pulpit_A")
    bm = bmesh.new()
    bm.from_mesh(pul.data)
    bm.transform(pul.matrix_world)
    T = BVHTree.FromBMesh(bm)
    bm.free()
    h = T.ray_cast(Vector((x, y, 2.6)), Vector((0, 0, -1)), 2.0)
    return h[0].z if h[0] is not None else 1.899

for name, src_key, parts_w, pv, props in CTL_SPECS:
    try:
        if src_key == "NEW":
            # CTL_DrzwiP: nowy przycisk na prawej polce, obok kaset prawego skrzydla, przy oknie
            x, y = -35.30, 1.00
            z = shelf_z(x, y)
            yaw = Matrix.Rotation(math.atan2(A_R.y, A_R.x) - math.pi / 2, 4, "Z")
            bez = box_mesh("C2_DrzwiP_Ramka", (0.036, 0.036, 0.008), ["C2_Ramka_Czarna"], yaw, 0.0, 0.0015)
            cap = box_mesh("CTL_DrzwiP", (0.024, 0.024, 0.008), ["C2_Przycisk_Zielony"], yaw, -0.004, 0.0015)
            pivot = Vector((x, y, z + 0.008))
            for cab, M in (("A", Matrix.Translation(Vector((x, y, z)))), ("B", R_AB @ Matrix.Translation(Vector((x, y, z))))):
                ob = new_obj("C2_DrzwiP_Ramka_%s" % cab, bez, True)
                ob.matrix_world = M
                EXPLICIT_PARENT[ob.name] = "CAB_%s" % cab
            p = dict(props)
            p["zrodlo"] = "dodany przez G4 (brak w geometrii C2)"
            names = emit_pair(name, cap, Matrix.Translation(pivot), p, src_key)
            CTLS.append(dict(base=name, names=names, pivot=pivot, props=p, new=True))
            continue
        pivot = resolve_pivot(src_key, pv)
        res, faces = split_spec(src_key, parts_w, pivot, name=name)
        if res is None:
            continue
        me, M_A = res
        REMOVE[src_key] += faces
        p = dict(props)
        p["zrodlo"] = "wydzielony z %s" % ("C2_Sterowniki" if src_key == "S" else "C2_Przyrzady")
        names = emit_pair(name, me, M_A, p, src_key)
        CTLS.append(dict(base=name, names=names, pivot=pivot, props=p, new=False))
    except Exception as ex:
        import traceback
        traceback.print_exc()
        issue("%s: %s" % (name, ex))

INDS = []
for name, parts_w, pv, rot, props in IND_SPECS:
    try:
        pivot = resolve_pivot("P", ("part", pv))
        res, faces = split_spec("P", parts_w, pivot, rot_axis=N_C, rot_deg=rot, name=name)
        if res is None:
            continue
        me, M_A = res
        REMOVE["P"] += faces
        p = dict(props)
        p["zrodlo"] = "wydzielony z C2_Przyrzady (spoczynek = wartosc minimalna)"
        names = emit_pair(name, me, M_A, p, "P")
        INDS.append(dict(base=name, names=names, pivot=pivot, props=p))
    except Exception as ex:
        issue("%s: %s" % (name, ex))
for name, parts_w, opis in SCR_SPECS:
    try:
        i = find_part("P", parts_w[0])
        pivot = PDB["P"][i]["w"].copy()
        res, faces = split_spec("P", parts_w, pivot, name=name)
        me, M_A = res
        REMOVE["P"] += faces
        p = {"typ": "ekran", "opis": opis, "normalna": glv(N_C if name == "SCR_TFT1" else N_R)}
        names = emit_pair(name, me, M_A, p, "P")
        INDS.append(dict(base=name, names=names, pivot=pivot, props=p))
    except Exception as ex:
        issue("%s: %s" % (name, ex))

# --- wskazniki slupkowe (kV, A): nowe paski LED skalowane wzdluz lokalnej osi Y (glTF)
def bar_indicator(part_c, u0, u1, v_zero, v_full, name, props):
    i = find_part("P", part_c)
    if i is None:
        issue("%s: brak wskaznika slupkowego" % name)
        return
    src = srcP_A
    me = src.data
    mi = mat_index(me, "C2_Wskazniki_Slupkowe")
    uvl = me.uv_layers.active
    fsel = [f for f in PDB["P"][i]["faces"] if me.polygons[f].material_index == mi]
    best = max(fsel, key=lambda f: me.polygons[f].area)
    poly = me.polygons[best]
    A = []
    B = []
    for li in poly.loop_indices:
        uv = uvl.data[li].uv
        A.append([uv[0], uv[1], 1.0])
        B.append(list(src.matrix_world @ me.vertices[me.loops[li].vertex_index].co))
    Xs, *_ = np.linalg.lstsq(np.array(A), np.array(B), rcond=None)
    P = lambda u, v: Vector(np.array([u, v, 1.0]) @ Xs)
    fn = (src.matrix_world.to_3x3() @ poly.normal).normalized()
    um = (u0 + u1) / 2
    org = P(um, v_zero) + fn * 0.0008
    ex_ = (P(u1, v_zero) - P(u0, v_zero))
    ez_ = (P(um, v_full) - P(um, v_zero))
    w, h = ex_.length, ez_.length
    ex_.normalize()
    ez_.normalize()
    ey_ = ez_.cross(ex_).normalized()
    R = Matrix((ex_, ey_, ez_)).transposed().to_4x4()
    bm = bmesh.new()
    vs = [bm.verts.new(v) for v in ((-w / 2, 0, 0), (w / 2, 0, 0), (w / 2, 0, h), (-w / 2, 0, h))]
    f = bm.faces.new(vs if ey_.dot(fn) < 0 else vs[::-1])
    mbar = bpy.data.meshes.new(name)
    bm.to_mesh(mbar)
    bm.free()
    led = bpy.data.materials.get("C2_Slupek_LED") or bpy.data.materials.new("C2_Slupek_LED")
    if not led.node_tree or not any(n.type == "BSDF_PRINCIPLED" for n in led.node_tree.nodes):
        try:
            led.use_nodes = True
        except Exception:
            pass
        rebuild_plain(led, (0.85, 0.85, 0.82, 1.0), (0.85, 0.85, 0.82, 1.0), 1.5)
    mbar.materials.append(led)
    M_A = Matrix.Translation(org) @ R
    names = emit_pair(name, mbar, M_A, props, "P")
    for nm in names:
        bpy.data.objects[nm].scale = (1.0, 1.0, 0.001)   # spoczynek: wartosc 0
    INDS.append(dict(base=name, names=names, pivot=org, props=props))

try:
    H = 420.0
    bar_indicator((-35.887, 0.323, 1.990), 70 / 512, 113 / 512, 1 - 370 / H, 1 - 30 / H, "IND_Napiecie",
                  {"typ": "wskaznik", "tryb": "slupek", "os": [0.0, 1.0, 0.0], "skala_min": 0.0, "skala_max": 1.0,
                   "wartosc_min": 0.0, "wartosc_max": 4.0, "jednostka": "kV", "kat_min": 0.0, "kat_max": 0.0, "skok": 0.0,
                   "opis": "Napięcie sieci trakcyjnej (słupek 0–4 kV; skala Y = U/4 kV)", "zrodlo": "dodany przez G4 na tarczy C2_Wskazniki_Slupkowe"})
    bar_indicator((-35.883, 0.418, 1.983), 326 / 512, 369 / 512, 1 - 200 / H, 1 - 30 / H, "IND_Prad",
                  {"typ": "wskaznik", "tryb": "slupek", "os": [0.0, 1.0, 0.0], "skala_min": -1.0, "skala_max": 1.0,
                   "wartosc_min": -1000.0, "wartosc_max": 1000.0, "jednostka": "A", "kat_min": 0.0, "kat_max": 0.0, "skok": 0.0,
                   "opis": "Prąd trakcyjny (słupek -1000..1000 A; skala Y = I/1000 A, ujemna = hamowanie)", "zrodlo": "dodany przez G4"})
    # usun nadrukowane slupki z tekstury (gra steruje paskami)
    mt = bpy.data.materials.get("C2_Wskazniki_Slupkowe")
    img = next((n.image for n in mt.node_tree.nodes if n.type == "TEX_IMAGE" and n.image), None)
    if img:
        Wd, Hd = img.size
        ch = img.channels
        px = np.empty(Wd * Hd * ch, np.float32)
        img.pixels.foreach_get(px)
        px = px.reshape(Hd, Wd, ch)
        sx, sy = int(40 * Wd / 512), int(200 * Hd / 420)
        bg = px[Hd - 1 - sy, sx].copy()
        for (x0, x1, y0, y1) in ((66, 117, 80, 373), (322, 373, 146, 373)):
            X0, X1 = int(x0 * Wd / 512), int(x1 * Wd / 512)
            Y0, Y1 = int(y0 * Hd / 420), int(y1 * Hd / 420)
            px[Hd - Y1:Hd - Y0, X0:X1] = bg
        img.pixels.foreach_set(px.ravel())
        img.update()
        try:
            img.pack()
        except Exception as ex:
            issue("pack obrazu slupkow: %s" % ex)
except Exception as ex:
    import traceback
    traceback.print_exc()
    issue("wskazniki slupkowe: %s" % ex)

remove_faces(srcS_A.data, REMOVE["S"])
remove_faces(srcP_A.data, REMOVE["P"])
log("CTL:", len(CTLS), "IND/SCR:", len(INDS))

# kamery maszynisty
EYE = CAM_INFO["pos"] if CAM_INFO else Vector((-34.86, 0.0, 2.35))
CAMS = []
for cab, M in (("A", Matrix.Translation(EYE)), ("B", R_AB @ Matrix.Translation(EYE))):
    nm = "CAM_Maszynista_%s" % cab
    o = new_obj(nm, None, True)
    o.empty_display_type = "ARROWS"
    o.empty_display_size = 0.2
    o.matrix_world = M
    EXPLICIT_PARENT[nm] = "CAB_%s" % cab
    EXTRAS[nm] = {"typ": "kamera", "kabina": cab, "przod_lokalny": [-1.0, 0.0, 0.0],
                  "pochylenie_deg": CAM_INFO["pitch_deg"] if CAM_INFO else -22.8,
                  "fov_poziomy_deg": CAM_INFO["fov_deg"] if CAM_INFO else 70.0,
                  "opis": "Punkt oczu siedzącego maszynisty (1.23 m nad podłogą kabiny), patrzy wzdłuż lokalnego -X"}
    CAMS.append(dict(name=nm, cab=cab, pos=M.translation.copy(), fwd=[-1.0 if cab == "A" else 1.0, 0.0, 0.0]))

# -----------------------------------------------------------------------------
# 8. Wozki
# -----------------------------------------------------------------------------
BOGIES = []
ws_rot_cache = {}
for k in range(1, 6):
    e = bpy.data.objects.get("A3_Wozek_%d_Napedowy" % k) or bpy.data.objects.get("A3_Wozek_%d_Jakobsa" % k)
    if e is None:
        issue("brak wozka %d" % k)
        continue
    kind = "napedowy" if "Napedowy" in e.name else "Jakobsa"
    ch = [(c, c.matrix_world.copy()) for c in e.children]
    e.name = "Bogie%d" % k
    e.rotation_mode = "XYZ"
    e.matrix_world = Matrix.Translation(Vector((BOGIE_X[k], 0.0, 0.0)))
    vl.update()
    radius = None
    for c, W in ch:
        if "_Zestaw_" in c.name:
            j = c.name.rsplit("_", 1)[1]
            c.name = "Bogie%d_WS%s" % (k, j)
            rot = W.to_3x3()
            if max(abs(rot[i][jj] - (1 if i == jj else 0)) for i in range(3) for jj in range(3)) > 1e-5:
                key = (c.data.name, tuple(round(v, 4) for row in rot for v in row))
                if key not in ws_rot_cache:
                    nm_ = c.data.copy()
                    nm_.transform(rot.to_4x4())
                    nm_.name = c.data.name + "_obr"
                    ws_rot_cache[key] = nm_
                c.data = ws_rot_cache[key]
                W = Matrix.Translation(W.translation)
            radius = round(W.translation.z, 4)
            EXTRAS[c.name] = {"typ": "zestaw_kolowy", "promien_kola": radius, "os": [0.0, 0.0, 1.0],
                              "opis": "Zestaw kołowy – obrót wokół lokalnej osi Z (glTF), kąt = droga / promień"}
        elif c.name.endswith("_Rama"):
            c.name = "Bogie%d_Rama" % k
        c.parent = e
        c.matrix_parent_inverse = Matrix.Identity(4)
        c.matrix_basis = e.matrix_world.inverted() @ W
    EXTRAS[e.name] = {"typ": "wozek", "rodzaj": kind, "promien_kola": radius,
                      "opis": "Wózek %s nr %d (czop na wysokości główki szyny)" % (kind, k)}
    BOGIES.append(dict(name=e.name, kind=kind, x=BOGIE_X[k], radius=radius,
                       ws=["Bogie%d_WS1" % k, "Bogie%d_WS2" % k]))
for i, k in ((1, 2), (2, 3), (3, 4)):
    for pre in ("A1_Mieszek_P", "A1_Oslona_Dachowa_P"):
        o = bpy.data.objects.get("%s%d" % (pre, i))
        if o:
            EXPLICIT_PARENT[o.name] = "Bogie%d" % k
vl.update()

# -----------------------------------------------------------------------------
# 9. Redukcja siatek (opcjonalnie)
# -----------------------------------------------------------------------------
def tri_count(me):
    lt = np.zeros(len(me.polygons), np.int32)
    me.polygons.foreach_get("loop_total", lt)
    return int((lt - 2).sum())

def decimate_mesh(me, ratio, mode="COLLAPSE"):
    tmp = bpy.data.objects.new("_dec_tmp", me)
    sc.collection.objects.link(tmp)
    md = tmp.modifiers.new("dec", "DECIMATE")
    if mode == "DISSOLVE":
        md.decimate_type = "DISSOLVE"
        md.angle_limit = math.radians(ratio)
        md.delimit = {"MATERIAL", "SEAM", "SHARP", "UV"}
        md.use_dissolve_boundaries = False
    else:
        md.ratio = ratio
        md.use_collapse_triangulate = False
    vl.update()
    d = bpy.context.evaluated_depsgraph_get()
    new = bpy.data.meshes.new_from_object(tmp.evaluated_get(d), preserve_all_data_layers=True, depsgraph=d)
    bpy.data.objects.remove(tmp, do_unlink=True)
    old = me.name
    me.user_remap(new)
    me.name = old + "_orig"
    new.name = old
    return new

DECIM_LOG = []
if DECIMATE:
    meshes = {}
    for o in bpy.data.objects:
        if o.type == "MESH":
            meshes.setdefault(o.data.name, []).append(o.name)
    for mn, users in meshes.items():
        me = bpy.data.meshes[mn]
        t = tri_count(me)
        ratio, mode = None, "COLLAPSE"
        if any(u.startswith("B4_") for u in users) and t > 2000:
            sm = str(arg("--seat-mode", "none"))
            if sm != "none":
                ratio, mode = (float(arg("--seat-angle", "2.0")), "DISSOLVE") if sm == "dissolve" else (0.5, "COLLAPSE")
        elif any(u.startswith("Bogie") for u in users) and t > 5000:
            ratio = 0.5
        elif any(u.startswith("A2_Kabina_") for u in users) and t > 50000:
            ratio = float(arg("--nose-ratio", "0.5"))
        if ratio:
            new = decimate_mesh(me, ratio, mode)
            DECIM_LOG.append((mn, t, tri_count(new), len(users)))
    for r in DECIM_LOG:
        log("  decymacja %s: %d -> %d (x%d)" % r)

# -----------------------------------------------------------------------------
# 10. Hierarchia ER75 / CarN / CarN_Ext / CarN_Int / CAB_A|B / BogieN
# -----------------------------------------------------------------------------
vl.update()
WORLD = {o.name: o.matrix_world.copy() for o in bpy.data.objects}
def empty(name, M, parent=None, int_=False):
    o = new_obj(name, None, int_)
    o.empty_display_type = "PLAIN_AXES"
    o.empty_display_size = 0.5
    if parent:
        o.parent = parent
        o.matrix_parent_inverse = Matrix.Identity(4)
        o.matrix_basis = WORLDE[parent.name].inverted() @ M
    else:
        o.matrix_world = M
    WORLDE[name] = M
    return o
WORLDE = {}
root = empty("ER75", Matrix.Identity(4))
EXTRAS["ER75"] = {"typ": "sklad", "opis": "ER75 Stadler FLIRT (Koleje Mazowieckie), eksport G4", "dlugosc": 74.278}
cars = {}
for k, x in CAR_X.items():
    c = empty("Car%d" % k, Matrix.Translation((x, 0, 0)), root)
    EXTRAS[c.name] = {"typ": "czlon", "nr": k, "opis": "Człon %d" % k}
    cars["Car%d" % k] = c
    cars["Car%d_Ext" % k] = empty("Car%d_Ext" % k, Matrix.Translation((x, 0, 0)), c)
    cars["Car%d_Int" % k] = empty("Car%d_Int" % k, Matrix.Translation((x, 0, 0)), c, True)
cars["CAB_A"] = empty("CAB_A", Matrix.Translation((CAR_X[1], 0, 0)), cars["Car1_Int"], True)
cars["CAB_B"] = empty("CAB_B", Matrix.Translation((CAR_X[4], 0, 0)), cars["Car4_Int"], True)
EXTRAS["CAB_A"] = {"typ": "kabina", "opis": "Kabina A (po -X): pulpit, fotel, sterowniki"}
EXTRAS["CAB_B"] = {"typ": "kabina", "opis": "Kabina B (po +X): pulpit, fotel, sterowniki"}
for b in BOGIES:
    o = bpy.data.objects[b["name"]]
    o.parent = root
    o.matrix_parent_inverse = Matrix.Identity(4)
    o.matrix_basis = Matrix.Translation((b["x"], 0, 0))
    WORLDE[o.name] = Matrix.Translation((b["x"], 0, 0))
for k in PANTO:
    EXPLICIT_PARENT[PANTO[k]["node"]] = "Car%d_Ext" % PANTO[k]["car"]

def bbox_center(o):
    if o.type == "MESH" and len(o.data.vertices):
        bb = [WORLD[o.name] @ Vector(c) for c in o.bound_box]
        return sum(bb, Vector()) / 8
    return WORLD[o.name].translation

PLACE = {}
skip = set(WORLDE.keys())
for o in list(bpy.data.objects):
    if o.name in skip or o.parent is not None:
        continue
    n = o.name
    if n in EXPLICIT_PARENT:
        pn = EXPLICIT_PARENT[n]
    else:
        c = bbox_center(o)
        car = car_of_x(c.x)
        if is_int(o) and (n.startswith("C2_") or n.startswith("B2_")) and abs(c.x) > 31.3:
            pn = "CAB_A" if c.x < 0 else "CAB_B"
        else:
            pn = "Car%d_%s" % (car, "Int" if is_int(o) else "Ext")
    P = bpy.data.objects[pn]
    W = WORLD[n]
    o.parent = P
    o.matrix_parent_inverse = Matrix.Identity(4)
    o.matrix_basis = WORLDE[pn].inverted() @ W
    PLACE[n] = pn
vl.update()

# kontrola: swiat po zmianie rodzicow == swiat przed
bad = 0
for o in bpy.data.objects:
    if o.name in WORLD and o.name not in WORLDE:
        d = max(abs(a - b) for ra, rb in zip(o.matrix_world, WORLD[o.name]) for a, b in zip(ra, rb))
        if d > 1e-4:
            bad += 1
            if bad < 10:
                issue("przesuniecie po zmianie rodzica: %s (%.5f)" % (o.name, d))
log("kontrola transformacji: %d bledow" % bad)

# -----------------------------------------------------------------------------
# 11. extras + czyszczenie animacji
# -----------------------------------------------------------------------------
for k in PANTO:
    p = PANTO[k]
    EXTRAS[p["node"]] = {"typ": "pantograf", "czlon": p["car"], "klip": p["clip"], "czas_klipu": PANTO_FRAMES / FPS,
                         "wys_glowicy_t0": round(p["z0"], 4), "wys_glowicy_tk": round(p["z1"], 4),
                         "t_dla_5_60": round(p["t560"], 4) if p["t560"] else None,
                         "opis": "Pantograf %d (człon %d); klip %s: t=0 opuszczony, t=koniec maks. podniesiony" % (k, p["car"], p["clip"])}
for n, props in EXTRAS.items():
    o = bpy.data.objects.get(n)
    if o is None:
        issue("extras dla nieistniejacego %s" % n)
        continue
    for kk in list(o.keys()):
        if kk.startswith("_"):
            del o[kk]
    for kk, v in props.items():
        if v is None:
            continue
        o[kk] = v

ANIM_OBJS = {n for p in PANTO.values() for n in p["animated"]}
for o in bpy.data.objects:
    if o.name not in ANIM_OBJS:
        o.animation_data_clear()
    elif o.animation_data:
        for d in list(o.animation_data.drivers):
            o.animation_data.drivers.remove(d)
        o.animation_data.action = None
for coll in (bpy.data.materials, bpy.data.meshes, bpy.data.worlds, bpy.data.scenes, bpy.data.cameras, bpy.data.lights):
    for idb in coll:
        try:
            idb.animation_data_clear()
        except Exception:
            pass
        nt = getattr(idb, "node_tree", None)
        if nt is not None:
            nt.animation_data_clear()
for a in list(bpy.data.actions):
    if a.users == 0:
        bpy.data.actions.remove(a)
sc.frame_set(0)
vl.update()

# -----------------------------------------------------------------------------
# 12. Statystyki trojkatow
# -----------------------------------------------------------------------------
def top_group(o):
    p = o
    chain = []
    while p is not None:
        chain.append(p.name)
        p = p.parent
    for c in chain:
        if c.startswith("Bogie") and "_" not in c:
            return "Bogie"
        if c.startswith("CAB_"):
            return "Kabiny"
        if c.endswith("_Int"):
            return "Wnetrze"
        if c.endswith("_Ext"):
            return "Nadwozie"
    return "inne"
STATS = {}
total = 0
uniq = set()
for o in bpy.data.objects:
    if o.type != "MESH":
        continue
    t = tri_count(o.data)
    g = top_group(o)
    STATS[g] = STATS.get(g, 0) + t
    total += t
    uniq.add(o.data.name)
log("trojkaty (rysowane): %d  wg grup: %s  unikalnych siatek: %d" % (total, STATS, len(uniq)))

# -----------------------------------------------------------------------------
# 13. Eksport
# -----------------------------------------------------------------------------
def export(path, extra=None):
    props = {p.identifier for p in bpy.ops.export_scene.gltf.get_rna_type().properties}
    kw = dict(filepath=path, export_format="GLB", use_selection=False, export_yup=True, export_apply=True,
              export_extras=True, export_texcoords=True, export_normals=True, export_tangents=True,
              export_vertex_color="NONE", export_all_vertex_colors=False, export_cameras=False, export_lights=False,
              export_animations=True, export_animation_mode="NLA_TRACKS", export_force_sampling=True,
              export_optimize_animation_size=True, export_frame_range=False, export_image_format="JPEG",
              export_jpeg_quality=90, export_image_quality=90, export_materials="EXPORT",
              export_draco_mesh_compression_enable=False, export_gpu_instances=False, export_morph=False,
              export_skins=False, export_attributes=False, export_current_frame=False, export_anim_slide_to_zero=False,
              export_bake_animation=False,
              export_unused_images=False, export_unused_textures=False)
    if extra:
        kw.update(extra)
    kw = {k: v for k, v in kw.items() if k in props}
    os.makedirs(os.path.dirname(path), exist_ok=True)
    sc.frame_set(0)
    bpy.ops.export_scene.gltf(**kw)
    log("zapisano", path, "%.1f MB" % (os.path.getsize(path) / 1e6))

export(OUT)

# -----------------------------------------------------------------------------
# 14. Manifest
# -----------------------------------------------------------------------------
vl.update()
def node_info(nm):
    o = bpy.data.objects.get(nm)
    if o is None:
        return None
    M = o.matrix_world
    return dict(pos=gl(M.translation), parent=o.parent.name if o.parent else None)
def car_of_node(nm):
    o = bpy.data.objects.get(nm)
    while o is not None:
        if re.match(r"^Car\d$", o.name):
            return int(o.name[3:])
        o = o.parent
    return None
def axis_model(nm, os_local):
    o = bpy.data.objects[nm]
    v = o.matrix_world.to_3x3().normalized() @ bl_from_gl(os_local)
    return gl(v.normalized()) if v.length > 1e-9 else [0, 0, 0]

man = {
    "plik": os.path.basename(OUT),
    "wersja": 1,
    "zrodlo": os.path.basename(SRC),
    "wygenerowano": time.strftime("%Y-%m-%d %H:%M:%S"),
    "uklad": {"opis": "glTF, Y w górę, metry. X = oś składu (kabina A po -X). Z_gl = -Y_blender (Ym = strona +Z_gl). Y=0 główka szyny.",
              "konwersja_z_blendera": "(x, y, z)_gl = (X, Z, -Y)_blender",
              "dlugosc_miedzy_sprzegami": 74.278, "sprzeg_A_x": -37.139, "sprzeg_B_x": 37.139},
    "statystyki": {"trojkaty_rysowane": total, "wg_grup": STATS, "unikalne_siatki": len(uniq),
                   "rozmiar_bajtow": os.path.getsize(OUT)},
    "czlony": [dict(nazwa="Car%d" % k, x=x, pos=gl((x, 0, 0)), ext="Car%d_Ext" % k, int="Car%d_Int" % k,
                    zakres_x=[[-37.139, -16.138], [-16.138, 0.0], [0.0, 16.138], [16.138, 37.139]][k - 1],
                    czopy=[[BOGIE_X[1], BOGIE_X[2]], [BOGIE_X[2], BOGIE_X[3]], [BOGIE_X[3], BOGIE_X[4]], [BOGIE_X[4], BOGIE_X[5]]][k - 1])
               for k, x in CAR_X.items()],
    "kabiny": {"CAB_A": {"czlon": 1, "rodzic": "Car1_Int", "przod": [-1, 0, 0]}, "CAB_B": {"czlon": 4, "rodzic": "Car4_Int", "przod": [1, 0, 0]}},
    "wozki": [dict(nazwa=b["name"], rodzaj=b["kind"], pos=gl((b["x"], 0, 0)), promien_kola=b["radius"],
                   zestawy=[dict(nazwa=w, **node_info(w)) for w in b["ws"] if bpy.data.objects.get(w)],
                   os_obrotu_zestawu_lokalna=[0, 0, 1],
                   dzieci=[c.name for c in bpy.data.objects[b["name"]].children]) for b in BOGIES],
    "pantografy": [dict(nazwa=p["node"], czlon=p["car"], klip=p["clip"], czas_klipu=PANTO_FRAMES / FPS,
                        pos=node_info(p["node"])["pos"],
                        wys_glowicy_t0=round(p["z0"], 4), wys_glowicy_tk=round(p["z1"], 4),
                        t_dla_przewodu_5_60=round(p["t560"], 4) if p["t560"] else None,
                        animowane_wezly=p["animated"],
                        tabela_t_wysokosc=[[round(t, 4), round(z, 4)] for (t, z, x) in p["table"][::3]] + ([[round(p["table"][-1][0], 4), round(p["table"][-1][1], 4)]] if (len(p["table"]) - 1) % 3 else []),
                        uwaga="wysokość = góra nakładek stykowych (Y_gl) w układzie modelu; zależność nieliniowa – interpoluj tabelę")
                   for p in PANTO.values()],
    "drzwi": [dict(nazwa=d["name"], szyba=d["glass"], czlon=d["car"], nr=d["nr"], strona=d["side"], skrzydlo=d["leaf"],
                   pos=gl(d["pos"]), os_drzwi_x=round(d["axis_x"], 4),
                   przesuw_lokalny=[-0.65 if d["leaf"] == "a" else 0.65, 0.0, 0.0],
                   odsuniecie_lokalne=[0.0, 0.0, 0.04 if d["side"] == "Ym" else -0.04])
              for d in DOORS],
    "swiatla": [dict(nazwa=l["name"], rodzaj=l["kind"], kabina=l["cab"], pos=gl(l["pos"]), kierunek=l["dir"], kolor=l["color"],
                     lampy=[gl(v) for v in l["lamps"]], rodzic=node_info(l["name"])["parent"], **({"dlugosc": round(l["length"], 3)} if "length" in l else {}))
                for l in LIGHTS],
    "kamery": [dict(nazwa=c["name"], kabina=c["cab"], pos=gl(c["pos"]), przod=c["fwd"], przod_lokalny=[-1, 0, 0],
                    pochylenie_deg=EXTRAS[c["name"]]["pochylenie_deg"], fov_poziomy_deg=EXTRAS[c["name"]]["fov_poziomy_deg"]) for c in CAMS],
    "sterowniki": [],
    "wskazniki": [],
    "materialy_specjalne": {"ER75_Lakier": "LiveryBody: TEXCOORD_1 = (X_blender, Z_blender) = (x_gl, y_gl) świata przed zmianą rodziców",
                            "ER75_Front": "TEXCOORD_0 = UV C1_Livery (tekstura czoła)",
                            "W_Fotel_Tkanina": "proceduralny – odtwarzany w silniku po nazwie",
                            "W_Podloga": "proceduralny – odtwarzany w silniku po nazwie",
                            "szklo_alpha_blend": sorted(GLASS)},
    "obiekty_z_livery_uv1": sorted(LIVERY),
    "uwagi": ISSUES,
}
for c in CTLS + INDS:
    props = c["props"]
    for nm in c["names"]:
        ni = node_info(nm)
        e = dict(nazwa=nm, baza=c["base"], kabina=nm[-1], czlon=car_of_node(nm), rodzic=ni["parent"], pos=ni["pos"],
                 typ=props.get("typ"), opis=props.get("opis"), zrodlo=props.get("zrodlo"))
        if "os" in props:
            e["os_lokalna"] = props["os"]
            e["os_model"] = axis_model(nm, props["os"])
        for kk in ("kat_min", "kat_max", "skok", "pozycje", "tryb", "wartosc_min", "wartosc_max", "jednostka", "skala_min", "skala_max"):
            if kk in props:
                e[kk] = props[kk]
        (man["sterowniki"] if nm.startswith("CTL_") else man["wskazniki"]).append(e)
REQ_CTL = ["CTL_KluczKabiny", "CTL_Bateria", "CTL_PantografGora", "CTL_PantografDol", "CTL_WSZal", "CTL_WSWyl",
           "CTL_Przetwornica", "CTL_Sprezarka", "CTL_Swiatla", "CTL_Kierunek", "CTL_HamPostojowy", "CTL_Nastawnik",
           "CTL_ZaworHamulca", "CTL_Czuwak", "CTL_Syrena", "CTL_DrzwiL", "CTL_DrzwiP", "CTL_DrzwiZamknij",
           "CTL_Wycieraczki", "CTL_Oswietlenie", "IND_Predkosc", "IND_PG", "IND_CH", "IND_Napiecie", "SCR_TFT1", "SCR_TFT2"]
missing = [n + s for n in REQ_CTL for s in ("_A", "_B") if not bpy.data.objects.get(n + s)]
missing += [n for n in ["PANTO_1", "PANTO_2", "CAM_Maszynista_A", "CAM_Maszynista_B"] + ["LGT_%s_%s" % (k, c) for k in ("Czolowe", "Gorne", "Koncowe", "Wyswietlacz") for c in "AB"]
            + ["LGT_Wnetrze_C%d" % i for i in range(1, 5)] + ["Bogie%d" % i for i in range(1, 6)] if not bpy.data.objects.get(n)]
man["brakujace_wezly"] = missing
if missing:
    issue("BRAKUJE: %s" % missing)
with open(MAN, "w", encoding="utf-8") as f:
    json.dump(man, f, ensure_ascii=False, indent=1)
log("manifest:", MAN)

# -----------------------------------------------------------------------------
# 15. LOD1 (opcjonalnie): tylko nadwozie + wozki + pantografy, mocna decymacja
# -----------------------------------------------------------------------------
if SAVE:
    bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(SAVE), copy=True, compress=True)
    log("zapisano blend do inspekcji:", SAVE)

if LOD1:
    rm = [o for o in bpy.data.objects if top_group(o) in ("Wnetrze", "Kabiny") or o.name.endswith("_Int")
          or o.name.startswith(("CAB_", "CTL_", "IND_", "SCR_", "CAM_"))]
    for o in rm:
        bpy.data.objects.remove(o, do_unlink=True)
    done = set()
    tot0 = sum(tri_count(o.data) for o in bpy.data.objects if o.type == "MESH")
    for o in list(bpy.data.objects):
        if o.type != "MESH" or o.data.name in done:
            continue
        t = tri_count(o.data)
        if t > 400:
            r = float(arg("--lod1-big", "0.4")) if t > 20000 else float(arg("--lod1-mid", "0.55")) if t > 3000 else float(arg("--lod1-small", "0.7"))
            if o.name.startswith(("A1_Pudlo", "DOOR_", "A5_Okno", "A5_DrzwiRama")):
                r = max(r, 0.6)
            done.add(decimate_mesh(o.data, r).name)
        else:
            done.add(o.data.name)
    for m in bpy.data.materials:   # bez wnetrza: szyby prawie nieprzezroczyste
        if m.users and ("Szyba" in m.name or "Szklo" in m.name):
            _o, _p = principled_and_output(m)
            if _p is not None and _p.type == "BSDF_PRINCIPLED":
                _p.inputs["Alpha"].default_value = 0.88
    tot1 = sum(tri_count(o.data) for o in bpy.data.objects if o.type == "MESH")
    log("LOD1 trojkaty %d -> %d" % (tot0, tot1))
    export(os.path.abspath(LOD1))
    man["lod1"] = {"plik": os.path.basename(LOD1), "trojkaty": tot1}
    with open(MAN, "w", encoding="utf-8") as f:
        json.dump(man, f, ensure_ascii=False, indent=1)

log("GOTOWE. uwagi: %d" % len(ISSUES))
for i in ISSUES:
    log("  -", i)
