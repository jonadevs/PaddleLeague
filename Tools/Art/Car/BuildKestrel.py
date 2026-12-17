"""Export the finished Kestrel Line scene. Blender 5.3, background only."""
from pathlib import Path
import sys
import bpy
import numpy as np

out = Path(sys.argv[sys.argv.index("--") + 1])
out.mkdir(parents=True, exist_ok=True)
parts = [o for o in bpy.context.scene.objects if o.type == "MESH" and o.parent
         and o.parent.name == "Kestrel   |   Line revision"]
if not bpy.app.background or len(parts) != 128:
    raise RuntimeError("Expected the finished 128-part Kestrel Line .blend")

# Match PaddleSkins::Models, in design metres. Keep the nose close to the old
# bumper and place the wheel centres one loaded tyre radius above the floor.
scale = .94
origin = np.array([-.085, 0, -.57 + .2235 * scale])
outlet = np.array([-1.145, -.22, -.394])
wheels = {"Front far", "Rear far", "Front near", "Rear near"}


def surface(mat):
    bs = next(n for n in mat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    rgb = bs.inputs['Base Color'].default_value[:3]
    tint = 0.
    if mat.name in ('Team paint', 'Lower paint'):
        rgb = (.094, .145, .195)
        tint = 1 if mat.name == 'Team paint' else .48
    elif mat.name == 'Tyre':
        rgb = (.016, .015, .016)
    return (*rgb, *(bs.inputs[key].default_value for key in
            ('Roughness', 'Metallic', 'Emission Strength')), tint, bs.inputs['Coat Weight'].default_value)


def simplify(obj, wheel):
    # Decimate each part independently. Carry the original split normals through
    # edge collapses so a smooth highlight can cross a much coarser triangle fan.
    m = obj.data
    count = len(m.loop_triangles)
    ratio = .56 if wheel else .17 if count > 9000 else .30
    if obj.name.startswith(('Signature pixel', 'Pixel bezel', 'Floating foil', 'Sculpted nose')):
        ratio = .64
    if count < 450:
        return m
    normals = np.empty(3 * len(m.loops), np.float32)
    m.corner_normals.foreach_get('vector', normals)
    m.attributes.new('source_normal', 'FLOAT_VECTOR', 'CORNER').data.foreach_set('vector', normals)
    mod = obj.modifiers.new('Line reduction', 'DECIMATE')
    mod.ratio = ratio
    mod.use_collapse_triangulate = True
    evaluated = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
    reduced = bpy.data.meshes.new_from_object(evaluated)
    obj.modifiers.remove(mod)
    return reduced


def export(name, objects, pivot, wheel=False):
    verts, faces, normals, values = [], [], [], []
    for obj in objects:
        mesh = simplify(obj, wheel)
        materials = [surface(m) for m in mesh.materials]
        xyz = np.array([v.co[:] for v in mesh.vertices])
        if wheel:
            # One reusable right wheel. The left side turns 180 around Z.
            xyz *= [-.894, -.884, .894]
            radial = np.linalg.norm(xyz[:, [0, 2]], axis=1)
            xyz[:, [0, 2]] *= np.minimum(1, .2235 / np.maximum(radial, .001))[:, None]
        else:
            assert obj.matrix_world.is_identity
            x, y, z = xyz.T
            if obj.name.startswith(('Wheelhouse liner', 'Battery tray')):
                # Inset hidden walls under the hood, keeping the outer duct open.
                y[x > .4] *= .72
                if obj.name.startswith('Wheelhouse liner'):
                    z[(x > .4) & (z > 0)] *= .83
            if obj.name.startswith('Rolled arch lip'):
                # Give the inner return clearance at full steering lock.
                r = np.hypot(x - .74, z)
                f = 1 + np.clip((.245 - r) / .012, 0, 1) * .028
                x[:] = .74 + (x - .74) * f
                z *= f
        offset = len(verts)
        verts.extend(xyz * scale + pivot)
        attr = mesh.attributes.get('source_normal')
        source = attr.data if attr else mesh.corner_normals
        for tri in mesh.loop_triangles:
            faces.append(tuple(offset + i for i in tri.vertices))
            values.append(materials[tri.material_index])
            for i in tri.loops:
                n = source[i].vector
                normals.append((-n.x, -n.y, n.z) if wheel else n[:])

    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    mesh.shade_smooth()
    mesh.normals_split_custom_set(normals)
    # Consistent with M_MatchSurface for alternate court shaders. UV5.y adds
    # clear coat. UV0 is a non-degenerate dominant-axis tangent projection.
    layers = [mesh.uv_layers.new(name=f'UV{i}') for i in range(6)]
    points = np.array(verts)[faces]
    axis = np.argmax(np.abs(np.cross(points[:,1]-points[:,0], points[:,2]-points[:,0])), axis=1)
    uv = np.take_along_axis(points, ((axis[:, None, None] + [1, 2]) % 3), axis=2)
    for i, data in enumerate([uv, uv * .5] + list(np.split(np.array(values).repeat(3, axis=0), 4, axis=1))):
        if i >= 2:
            data[:, 1] = 1 - data[:, 1]
        layers[i].data.foreach_set('uv', data.astype(np.float32).ravel())
    mesh.uv_layers.active_index = 0
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    result = bpy.ops.export_scene.fbx(filepath=str(out / (name + '.fbx')), use_selection=True,
        object_types={'MESH'}, axis_forward='-Y', axis_up='Z', bake_anim=False, mesh_smooth_type='EDGE', use_tspace=True)
    assert result == {'FINISHED'}
    print(name, len(faces), 'triangles', np.round(np.ptp(verts, axis=0)*100, 3), 'cm')


glass = [o for o in parts if o.name == 'Tinted windshield and windows']
tips = [o for o in parts if o.name.startswith(('Rolled outlet', 'Outlet lining'))]
export('SM_Kestrel', [o for o in parts if o.name not in wheels and o not in glass + tips], origin)
export('SM_KestrelGlass', glass, origin)
export('SM_KestrelOutlet', [o for o in tips if o.data.vertices[0].co.y < 0], origin - outlet)
export('SM_KestrelWheel', [bpy.data.objects['Front far']], np.zeros(3), True)
