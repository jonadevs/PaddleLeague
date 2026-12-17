"""Import shared match meshes. Run via BuildMatchAssets.ps1 with the project editor closed."""
from pathlib import Path
import unreal as ue

project = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
folder = "/Game/PaddleLeague/Styles/Match"
assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
tools = ue.AssetToolsHelpers.get_asset_tools()
graph = ue.MaterialEditingLibrary


def pbr_material():
    name = "M_MatchSurface"
    path = f"{folder}/{name}"
    if assets.does_asset_exist(path):
        return assets.load_asset(path)
    else:
        material = tools.create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())

    def node(cls, x, y, **params):
        obj = graph.create_material_expression(material, cls, x, y)
        for key, value in params.items():
            obj.set_editor_property(key, value)
        return obj

    def wire(src, dst, pin):
        if not graph.connect_material_expressions(src, "", dst, pin):
            raise RuntimeError(f"Missing material input {pin}")

    def output(expr, prop):
        if not graph.connect_material_property(expr, "", prop):
            raise RuntimeError(f"Cannot connect {prop}")

    def channel(pair, i, y):
        mask = node(ue.MaterialExpressionComponentMask, -1030, y, r=i == 0, g=i == 1, b=False, a=False)
        wire(pair, mask, "")
        return mask

    # UV pairs 2..5 are constant across each face, authored by BuildMatchMeshes.py.
    rg, br, me, team = [node(ue.MaterialExpressionTextureCoordinate, -1270, y, coordinate_index=k)
                        for k, y in enumerate([-310, -90, 280, -610], 2)]
    rgb = node(ue.MaterialExpressionAppendVector, -810, -310)
    wire(rg, rgb, "A")
    wire(channel(br, 0, -110), rgb, "B")
    tint = node(ue.MaterialExpressionVectorParameter, -1110, -850, parameter_name="Color",
                default_value=ue.LinearColor(.018, .22, .82, 1))
    paint = node(ue.MaterialExpressionMultiply, -770, -600)
    wire(tint, paint, "A")
    wire(channel(team, 0, -540), paint, "B")
    base = node(ue.MaterialExpressionAdd, -530, -300)
    wire(rgb, base, "A")
    wire(paint, base, "B")
    emission = node(ue.MaterialExpressionMultiply, -230, 370)
    wire(base, emission, "A")
    wire(channel(me, 1, 450), emission, "B")
    output(base, ue.MaterialProperty.MP_BASE_COLOR)
    output(channel(me, 0, 245), ue.MaterialProperty.MP_METALLIC)
    output(channel(br, 1, 50), ue.MaterialProperty.MP_ROUGHNESS)
    output(emission, ue.MaterialProperty.MP_EMISSIVE_COLOR)
    graph.recompile_material(material)
    if not assets.save_loaded_asset(material, only_if_is_dirty=False):
        raise RuntimeError("Could not save M_MatchSurface")
    return material


def import_mesh(name, size, material):
    source = project / "Saved" / "Art" / "Match" / (name + ".fbx")
    if not source.is_file():
        raise FileNotFoundError(source)
    task = ue.AssetImportTask()
    task.filename = str(source)
    task.destination_path = folder
    task.replace_existing = True
    task.automated = True
    task.save = False
    tools.import_asset_tasks([task])
    results = [item for item in task.get_objects() if isinstance(item, ue.StaticMesh)]
    if len(results) != 1 or results[0].get_path_name() != f"{folder}/{name}.{name}":
        raise RuntimeError(f"Unexpected result for {name}: {results}")
    mesh = results[0]
    # Keep all six UV channels and the exact steering clearances. The auto-generated
    # Nanite fallback can shift the contact envelope by several centimetres.
    settings = mesh.get_editor_property("nanite_settings")
    settings.set_editor_property("enabled", False)
    mesh.set_editor_property("nanite_settings", settings)
    bounds = mesh.get_bounding_box()
    ext = bounds.max - bounds.min
    dims = tuple(round(v, 2) for v in (ext.x, ext.y, ext.z))
    ue.log(f"Match mesh {name} {dims} cm")
    if any(abs(actual-target) > 2.0 for actual, target in zip(dims, size)):
        raise RuntimeError(f"Check scale, axes and data channels on {name}")
    mesh.set_material(0, material)
    if not assets.save_loaded_asset(mesh, only_if_is_dirty=False):
        raise RuntimeError(f"Cannot save {name}")


mat = pbr_material()
flags = ue.SystemLibrary.get_command_line().split()
if "-CarLineup" in flags:
    import_mesh("SM_Vesper", (210.25, 105.77, 57.2), mat)
    import_mesh("SM_Rampart", (202.57, 113.4, 58.55), mat)
    import_mesh("SM_Manta", (208.82, 108.86, 58.99), mat)
elif "-Kestrel" in flags:
    import_mesh("SM_Kestrel", (214, 109, 63), mat)
    import_mesh("SM_KestrelWheel", (50, 18.5, 50), mat)
    import_mesh("SM_KestrelOutlet", (3, 23, 7), mat)
else:
    import_mesh("SM_ModernRally", (183.91, 131.22, 58.55), mat)
    import_mesh("SM_RallyWheel", (50, 18.5, 50), mat)
    import_mesh("SM_RallyOutlet", (10.38, 15.22, 15.22), mat)
    import_mesh("SM_Orbit", (274, 274, 274), mat)
ue.log("Match import passed")
