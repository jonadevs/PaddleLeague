"""Prepare Stage 06 for the game. Run with Blender 5.3 from BuildMatchAssets.ps1."""
from pathlib import Path
import json
import shutil
import sys
import bpy
import numpy as np

out, source = map(Path, sys.argv[sys.argv.index("--") + 1:])
out.mkdir(parents=True, exist_ok=True)
layout = json.loads((source / 'Layout.json').read_text())
assert bpy.app.background and layout['trianglesAssembled'] == 159491
to_blender = np.array([1., -1., 1.])
hub = layout['wheels']['FR']['location'] * to_blender
back = layout['wheels']['BR']['location'][0]


def adapt_body(mesh, points):
    # Pick complete connected pieces within the rims. The backing disc,
    # bridge, inlay and caliper steer as one non-spinning unit per hub.
    parent = list(range(len(points)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for e in mesh.edges:
        i, j = e.vertices
        parent[find(j)] = find(i)
    groups = {}
    for i in range(len(points)):
        groups.setdefault(find(i), []).append(i)
    pieces = 0
    mask = np.zeros(len(points), bool)
    for indices in groups.values():
        x, y, z = points[indices].T
        radius = np.hypot(x - (hub[0] if x.mean() > 0 else back), z - hub[2])
        if radius.max() < 17 and abs(y).min() > 35 and abs(y).max() < 46:
            pieces += 1
            mask[indices] = True
        else:
            points[indices] = wheel_wells(points[indices])
    assert pieces == 16
    return mask


def wheel_wells(points):
    # Design cm. Allow clearance behind the rear valance and sweep the
    # front ducts and liner over the full steering range. Leave the axle
    # centres, tire width and the exterior panel creases alone.
    x, y, z = points.T
    width = max(abs(y))
    if z.min() > -30 or width < 22 or len(points) > 2000:
        return points
    if width < 37 and z.max() < -10:
        # Shorten the undertray and ornamental shafts inside the swept tire.
        y *= min(1., (22.5 if x.max() > 0 else 31.) / width)
    elif x.min() > 72 and width < 46 and np.hypot(x - hub[0], z - hub[2]).min() < 24:
        # The tire sweep narrows above the axle. Follow it up the duct so
        # the upper return stays behind the lens and the painted fender.
        if y.min() < -40 and y.max() > 40 and z.max() > -18:
            # The backing panel has an uneven middle row. Level its outer
            # corners so neither long diagonal crosses the steering sweep.
            z[(abs(y) > 44) & (z > -36) & (z < -25)] = -28.
        limit = np.interp(z, [-27., -22., -18., -16.],
                          [85.65, 82., 78.6, 76.])
        x[:] = np.maximum(x, limit + .12 * (x - limit))
    elif x.min() > 35 and x.max() < 86 and width > 45:
        # The long inside wall spans the tire. Flare its inner end and
        # retain the slim outer lip instead of stretching the entire arch.
        dx, dz = x - hub[0], z - hub[2]
        r = np.hypot(dx, dz)
        grow = np.interp(abs(y), [27., 45., 48.], [4.35, 1.15, .41])
        gain = 1 + grow / r
        x[:] = hub[0] + dx * gain
        z[:] = hub[2] + dz * gain
    elif 36 < x.max() < 40 and width > 40 and x.min() < 0:
        x[:] = np.minimum(x, 36.35 + (x-36.35)*.1)
    elif x.max() < -85 and width > 44:
        # Only the concealed forward return of the valance overlaps the tire.
        x[:] = np.minimum(x, -100.0 + (x + 100.0)*.05)
    return points


def export(name, points, faces, loops, mesh):
    # Remove sub-micron slivers left by the original panel booleans.
    a, b, c = points[faces].transpose(1, 0, 2)
    good = np.minimum.reduce([abs(p).max(1) for p in (a-b, b-c, c-a)]) > .0001
    # Resolve collapsed UV triangles below a hundredth of a texel.
    uv0 = np.empty((len(mesh.loops), 2), 'f')
    mesh.uv_layers[0].data.foreach_get('uv', uv0.ravel())
    u, v, w = uv0[loops].transpose(1, 0, 2)
    det = (v-u)[:, 0]*(w-u)[:, 1] - (v-u)[:, 1]*(w-u)[:, 0]
    area = np.linalg.norm(np.cross(b-a, c-a), axis=1)
    good &= (area > .0002) & ((abs(det) > 3e-9) | (area > .002))
    faces, loops = faces[good], loops[good]
    used, remap = np.unique(faces.ravel(), return_inverse=True)
    data = bpy.data.meshes.new(name)
    data.from_pydata((points[used] / 100).tolist(), [], remap.reshape(-1, 3).tolist())
    data.update()
    data.shade_smooth()
    normals = np.empty((len(mesh.loops), 3), 'f')
    mesh.corner_normals.foreach_get('vector', normals.ravel())
    n = normals[loops.ravel()]
    # Reorient local normals on any folded inner return.
    for p in data.polygons:
        sl = slice(p.loop_start, p.loop_start + 3)
        if np.dot(n[sl].mean(axis=0), p.normal[:]) <= 0:
            n[sl] = p.normal[:]
    data.normals_split_custom_set(n.tolist())
    for i, uv in enumerate(mesh.uv_layers):
        coords = np.empty((len(mesh.loops), 2), 'f')
        uv.data.foreach_get('uv', coords.ravel())
        layer = data.uv_layers.new(name=f'UV{i}', do_init=False)
        layer.data.foreach_set('uv', coords[loops.ravel()].ravel())
    data.uv_layers.active_index = 0
    # Rebuild normals locally where slender triangles give MikkTSpace
    # a degenerate tangent after offsetting a duct or wheel lip.
    data.calc_tangents(uvmap="UV0")
    tangents = np.empty_like(n)
    data.loops.foreach_get("tangent", tangents.ravel())
    bad = np.unique(np.where(np.linalg.norm(tangents, axis=1) < .01)[0] // 3)
    if len(bad):
        data.free_tangents()
        for i in bad:
            n[i*3:i*3+3] = data.polygons[int(i)].normal[:]
        data.normals_split_custom_set(n.tolist())
    data.materials.append(mesh.materials[0])
    obj = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(obj)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    if name == 'SM_Kestrel':
        for s in bpy.context.scene.objects:
            if s.type == 'EMPTY' and s.name.startswith('SOCKET_'):
                pose = s.matrix_world.copy()
                s.parent = obj
                s.matrix_world = pose
                s.select_set(True)
    result = bpy.ops.export_scene.fbx(filepath=str(out / (name + '.fbx')), use_selection=True,
        object_types={'MESH','EMPTY'}, axis_forward='-Y', axis_up='Z', bake_anim=False,
        mesh_smooth_type='EDGE', use_tspace=True)
    assert result == {'FINISHED'}
    print(name, len(faces), np.round(np.ptp(points[used], axis=0), 3))


for label, info in layout['meshes'].items():
    name = info['asset']
    path = source / 'FBX' / (name + '.fbx')
    for key in ['NormalDX', 'ORM']:
        shutil.copy2(source / 'Textures' / f'T_Kestrel_{label}_{key}.png', out)
    if label in ('Glass', 'Wheel'):
        shutil.copy2(path, out)
        continue
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=str(path))
    obj = bpy.context.scene.objects[name]
    obj.name = 'Source'
    me = obj.data
    assert len(me.uv_layers) == 6 and len(me.loop_triangles) == info['triangles']
    xyz = np.array([(obj.matrix_world @ v.co)[:] for v in me.vertices]) * 100
    tris = np.array([t.vertices[:] for t in me.loop_triangles])
    corners = np.array([t.loops[:] for t in me.loop_triangles])
    if label == 'Outlet':
        # Move the legacy pivot to the mouth so the existing flame starts here.
        xyz += (np.array(layout['outlets']['R']['location']) - layout['sockets']['Boost_R']) * to_blender
    else:
        brake = adapt_body(me, xyz)[tris[:, 0]]
        right_front = brake & (xyz[tris[:, 0], 0] > 0) & (xyz[tris[:, 0], 1] < 0)
        export(name + 'Brake', xyz - hub, tris[right_front], corners[right_front], me)
        tris, corners = tris[~brake], corners[~brake]
    export(name, xyz, tris, corners, me)
