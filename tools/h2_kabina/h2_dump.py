import bpy, sys
from mathutils import Vector
argv = sys.argv[sys.argv.index("--") + 1:]
for n in argv:
    o = bpy.data.objects[n]
    me = o.data
    M = o.matrix_world
    print("OBJ", n, len(me.vertices), len(me.polygons), [m.name for m in me.materials])
    for p in me.polygons:
        vs = [M @ me.vertices[i].co for i in p.vertices]
        c = sum(vs, Vector()) / len(vs)
        nn = (M.to_3x3() @ p.normal).normalized()
        lo = [min(v[i] for v in vs) for i in range(3)]; hi = [max(v[i] for v in vs) for i in range(3)]
        print("  f m%d n(%.2f,%.2f,%.2f) lo(%.3f,%.3f,%.3f) hi(%.3f,%.3f,%.3f)" % (p.material_index, *nn, *lo, *hi))
