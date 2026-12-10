# Podglad kabiny w tle: blender -b PLIK.blend --python h2_preview.py -- --out DIR --cams "nazwa:x,y,z:tx,ty,tz:lens;..." [--engine eevee|cycles] [--res 960x540] [--samples 16]
import bpy, sys, math, os
from mathutils import Vector
argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
def arg(n, d=None):
    return argv[argv.index(n) + 1] if n in argv else d
OUT = arg("--out", "/home/jurek/Desktop/ER75_Symulator/render/h2")
ENG = arg("--engine", "eevee")
RES = [int(v) for v in arg("--res", "960x540").split("x")]
SMP = int(arg("--samples", "16"))
PRE = arg("--pre", None)
if PRE:
    exec(compile(open(PRE).read(), PRE, "exec"))
sc = bpy.context.scene
sc.render.resolution_x, sc.render.resolution_y = RES
sc.render.resolution_percentage = 100
try:
    sc.render.engine = "CYCLES" if ENG == "cycles" else "BLENDER_EEVEE"
except TypeError as e:
    print("engine", e)
if ENG == "cycles":
    sc.cycles.samples = SMP
    sc.cycles.use_denoising = True
    sc.cycles.device = "CPU"
    sc.cycles.max_bounces = 6
else:
    try:
        sc.eevee.taa_render_samples = SMP
        sc.eevee.use_raytracing = True
    except Exception as e:
        print("eevee", e)
sc.render.image_settings.file_format = "PNG"
sc.view_settings.view_transform = "AgX" if "AgX" in [i.identifier for i in bpy.types.ColorManagedViewSettings.bl_rna.properties["view_transform"].enum_items] else "Filmic"
# kamera
cd = bpy.data.cameras.new("H2_prev")
co = bpy.data.objects.new("H2_prev", cd)
sc.collection.objects.link(co)
sc.camera = co
cd.clip_start = 0.02
for spec in arg("--cams", "kab:-34.86,0,2.35:-36.4,0,1.75:16").split(";"):
    nm, p, t, lens = spec.split(":")
    p = Vector([float(v) for v in p.split(",")]); t = Vector([float(v) for v in t.split(",")])
    co.location = p
    co.rotation_euler = (t - p).to_track_quat("-Z", "Y").to_euler()
    cd.lens = float(lens)
    sc.render.filepath = os.path.join(OUT, "prev_%s.png" % nm)
    bpy.ops.render.render(write_still=True)
    print("RENDER", sc.render.filepath)
