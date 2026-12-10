# Inspekcja sceny ER75 (tylko odczyt) - zrzut obiektow, kolekcji, tekstow.
import bpy, sys, os, json
argv = sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else []
out = argv[0] if argv else "/tmp/er75_inspect"
os.makedirs(out, exist_ok=True)
os.makedirs(os.path.join(out, "texts"), exist_ok=True)
for t in bpy.data.texts:
    with open(os.path.join(out, "texts", t.name.replace("/", "_")), "w") as f:
        f.write(t.as_string())
dg = bpy.context.evaluated_depsgraph_get()
rows = []
def colls_of(o):
    return [c.name for c in o.users_collection]
for o in bpy.data.objects:
    r = dict(name=o.name, type=o.type, parent=o.parent.name if o.parent else None,
             colls=colls_of(o), data=o.data.name if o.data else None,
             loc=[round(v,4) for v in o.matrix_world.translation],
             hide_render=o.hide_render, hide_viewport=o.hide_viewport,
             mods=[(m.type, m.name) for m in o.modifiers],
             props={k: (v if isinstance(v,(int,float,str)) else str(v)) for k,v in o.items()},
             drivers=len(o.animation_data.drivers) if o.animation_data else 0,
             action=o.animation_data.action.name if o.animation_data and o.animation_data.action else None,
             instance=o.instance_type, inst_coll=o.instance_collection.name if o.instance_collection else None)
    if o.type == 'MESH':
        me = o.data
        r['users'] = me.users
        r['tris_base'] = sum(len(p.vertices)-2 for p in me.polygons)
        try:
            ev = o.evaluated_get(dg)
            m2 = ev.to_mesh()
            r['tris_eval'] = sum(len(p.vertices)-2 for p in m2.polygons)
            ev.to_mesh_clear()
        except Exception as e:
            r['tris_eval'] = -1
        r['mats'] = [s.material.name if s.material else None for s in o.material_slots]
        r['uvs'] = [u.name for u in me.uv_layers]
        bb = [o.matrix_world @ __import__('mathutils').Vector(c) for c in o.bound_box]
        r['bbmin'] = [round(min(v[i] for v in bb),3) for i in range(3)]
        r['bbmax'] = [round(max(v[i] for v in bb),3) for i in range(3)]
    rows.append(r)
with open(os.path.join(out, "objects.json"), "w") as f:
    json.dump(rows, f, indent=1)
def walk(c, d=0, lines=None):
    lines.append("  "*d + c.name + f"  objs={len(c.objects)} hide_render={c.hide_render}")
    for ch in c.children: walk(ch, d+1, lines)
    return lines
lines = walk(bpy.context.scene.collection, 0, [])
# view layer exclusion
def walk_lc(lc, d=0, acc=None):
    acc.append("  "*d + lc.name + f" exclude={lc.exclude} hide={lc.hide_viewport}")
    for ch in lc.children: walk_lc(ch, d+1, acc)
    return acc
lines += ["--- view layer ---"] + walk_lc(bpy.context.view_layer.layer_collection, 0, [])
with open(os.path.join(out, "collections.txt"), "w") as f:
    f.write("\n".join(lines))
mats = []
for m in bpy.data.materials:
    nodes = [n.type for n in m.node_tree.nodes] if m.use_nodes and m.node_tree else []
    mats.append(dict(name=m.name, users=m.users, nodes=nodes, blend=getattr(m,'surface_render_method',None)))
with open(os.path.join(out, "materials.json"), "w") as f:
    json.dump(mats, f, indent=1)
imgs = [dict(name=i.name, size=list(i.size), packed=bool(i.packed_file), fp=i.filepath, alpha=i.alpha_mode) for i in bpy.data.images]
with open(os.path.join(out, "images.json"), "w") as f:
    json.dump(imgs, f, indent=1)
acts = [dict(name=a.name, users=a.users) for a in bpy.data.actions]
with open(os.path.join(out, "actions.json"), "w") as f:
    json.dump(acts, f, indent=1)
print("INSPECT DONE", len(rows))
