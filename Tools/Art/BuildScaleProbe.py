"""Generate the asymmetric size and pivot check in a new background Blender session."""
from pathlib import Path
import sys
import bpy

if not bpy.app.background:
    raise RuntimeError("Run this script with Blender --background --factory-startup")

output = Path(sys.argv[sys.argv.index("--") + 1])
output.parent.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)

# Metres. The pivot is on the sole, 20 cm from the back and 10 cm from one side.
# Unequal extents expose unit, handedness and axis mistakes on import.
outline = [(-0.2, 0), (0.8, 0), (0.8, 0.1), (0.5, 0.4), (-0.2, 0.4)]
verts = [(x, y, z) for y in (-0.5, 0.1) for x, z in outline]
faces = [(0, 1, 2, 3, 4), (9, 8, 7, 6, 5)]
for i in range(5):
    j = (i + 1) % 5
    faces.append((i, i + 5, j + 5, j))
mesh = bpy.data.meshes.new("SM_ScaleProbe")
mesh.from_pydata(verts, [], faces)
mesh.update()
obj = bpy.data.objects.new(mesh.name, mesh)
bpy.context.scene.collection.objects.link(obj)
bpy.context.view_layer.objects.active = obj
obj.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(island_margin=0.02)
bpy.ops.object.mode_set(mode="OBJECT")

mat = bpy.data.materials.new(name="M_ProbeBlue")
mat.node_tree.nodes.get("Principled BSDF").inputs["Base Color"].default_value = (0.035, 0.28, 0.83, 1.0)
mesh.materials.append(mat)
status = bpy.ops.export_scene.fbx(
    filepath=str(output), use_selection=True, object_types={"MESH"},
    apply_unit_scale=True, axis_forward="-Y", axis_up="Z", bake_anim=False,
    mesh_smooth_type="FACE", add_leaf_bones=False, use_triangles=True,
)
if status != {"FINISHED"}:
    raise RuntimeError(f"FBX export failed: {status}")
print(f"Exported {output} from Blender {bpy.app.version_string}")
