import bpy, sys
from mathutils import Vector
print("FILE", bpy.data.filepath)
for c in bpy.data.collections:
    print("COLL", c.name, len(c.objects), [ch.name for ch in c.children])
for cn in ("ER75_C2_Kabina_1do1", "ER75_B2_Kabina_Wnetrze", "ER75_A2_Kabiny", "ER75_C1_Przod"):
    c = bpy.data.collections.get(cn)
    if not c: continue
    for o in sorted(c.objects, key=lambda o: o.name):
        if o.name.endswith("_B"): continue
        if o.type == 'MESH':
            bb = [o.matrix_world @ Vector(v) for v in o.bound_box]
            lo = [round(min(v[i] for v in bb),3) for i in range(3)]; hi = [round(max(v[i] for v in bb),3) for i in range(3)]
            print(cn[5:], o.name, len(o.data.polygons), lo, hi, [m.name for m in o.data.materials][:12], "hide_r" if o.hide_render else "", [m.type for m in o.modifiers])
        else:
            print(cn[5:], o.name, o.type, tuple(round(x,3) for x in o.matrix_world.translation))
