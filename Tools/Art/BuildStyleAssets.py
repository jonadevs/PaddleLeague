"""Build the development-only scale probe. Run via Tools/Art/BuildStyleAssets.ps1."""
from pathlib import Path
import unreal

project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
source = project / "Saved" / "Art" / "SM_ScaleProbe.fbx"
destination = "/Game/PaddleLeague/Styles/DevProbe"
mesh_name = "SM_ScaleProbe"
material_name = "M_ProbeBlue"
expected_paths = {f"{destination}/{name}.{name}" for name in (mesh_name, material_name)}
assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)


def check_import():
    files = set(assets.list_assets(destination, recursive=True, include_folder=False))
    if files != expected_paths:
        raise RuntimeError(f"Unexpected asset paths: {files}")
    mesh = assets.load_asset(f"{destination}/{mesh_name}")
    box = mesh.get_bounding_box()
    coords = tuple(round(v, 3) for p in (box.min, box.max) for v in (p.x, p.y, p.z))
    slots = [(str(s.material_slot_name), s.material_interface.get_path_name())
             for s in mesh.get_editor_property("static_materials")]
    unreal.log(f"Probe bounds {coords} slots {slots}")
    if coords != (-20, -10, 0, 80, 50, 40):
        raise RuntimeError(f"Wrong axes, units or pivot: {coords}")
    if slots != [(material_name, f"{destination}/{material_name}.{material_name}")]:
        raise RuntimeError(f"Wrong material or slot: {slots}")
    material = assets.load_asset(f"{destination}/{material_name}")
    color = unreal.MaterialEditingLibrary.get_material_instance_vector_parameter_value(material, "DiffuseColor")
    rgb = tuple(round(v, 3) for v in (color.r, color.g, color.b))
    unreal.log(f"Probe linear RGB {rgb}")
    if rgb != (0.035, 0.28, 0.83):
        raise RuntimeError(f"Wrong probe colour: {rgb}")


if not source.is_file():
    raise FileNotFoundError(source)

task = unreal.AssetImportTask()
task.filename = str(source)
task.destination_path = destination
task.automated = True
task.replace_existing = True
task.save = True
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
imported = {obj.get_path_name() for obj in task.get_objects()}
if f"{destination}/{mesh_name}.{mesh_name}" not in imported:
    raise RuntimeError(f"Import did not return the probe mesh: {imported}")
check_import()
unreal.log("Paddle scale probe passed")
