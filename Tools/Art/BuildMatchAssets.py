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


def kestrel_texture(part, key):
    name = f"T_Kestrel_{part}_{key}"
    task = ue.AssetImportTask()
    task.filename = str(project / "Saved" / "Art" / "Match" / (name + ".png"))
    task.destination_path = folder
    task.replace_existing = True
    task.automated = True
    tools.import_asset_tasks([task])
    tex, = [obj for obj in task.get_objects() if isinstance(obj, ue.Texture2D)]
    compression = ue.TextureCompressionSettings
    tex.set_editor_properties(dict(srgb=False, flip_green_channel=False,
        compression_settings=compression.TC_NORMALMAP if key == "NormalDX" else compression.TC_MASKS))
    if tex.get_name() != name or not assets.save_loaded_asset(tex, only_if_is_dirty=False):
        raise RuntimeError(name)
    return tex


def kestrel_material(part):
    glass = part == "Glass"
    name = "M_KestrelLine" if part == "Body" else "M_Kestrel" + part
    path = f"{folder}/{name}"
    if assets.does_asset_exist(path):
        material = assets.load_asset(path)
        graph.delete_all_material_expressions(material)
    else:
        material = tools.create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    material.set_editor_properties(dict(two_sided=not glass, blend_mode=ue.BlendMode.BLEND_OPAQUE,
                                        shading_model=ue.MaterialShadingModel.MSM_CLEAR_COAT))

    def node(cls, x, y, **params):
        obj = graph.create_material_expression(material, cls, x, y)
        obj.set_editor_properties(params)
        return obj

    def custom(y, code, scalar=False, **inputs):
        pins = []
        for key in inputs:
            pin = ue.CustomInput()
            pin.set_editor_property("input_name", key)
            pins.append(pin)
        kind = ue.CustomMaterialOutputType
        expr = node(ue.MaterialExpressionCustom, -470, y, code=code, inputs=pins,
                    output_type=kind.CMOT_FLOAT1 if scalar else kind.CMOT_FLOAT3)
        for key, src in inputs.items():
            if not graph.connect_material_expressions(src, "", expr, key):
                raise RuntimeError(key)
        return expr

    def output(expr, prop):
        if not graph.connect_material_property(expr, "", prop):
            raise RuntimeError(prop)

    prop = ue.MaterialProperty
    reflection = node(ue.MaterialExpressionReflectionVectorWS, -1050, 730)
    fresnel = node(ue.MaterialExpressionFresnel, -1050, 940, exponent=3., base_reflect_fraction=.04)
    # A broad horizon and soft overhead strip supplement the court's actual
    # reflections, including on presets without screen-space reflections.
    cards = """
float horizon = exp2(-95 * (R.z - .16) * (R.z - .16));
float strip = abs(dot(R, normalize(float3(.16,.18,1)))) - .73;
float sky = .19 + .37*saturate(R.z) + .93*horizon + 1.5*exp2(-420*strip*strip);
"""
    # Keep narrow trim and lamp pixels on flat face attributes, even in small mips.
    # Tangent normals and local occlusion use the matching Stage 06 UV0 atlas.
    sampler = ue.MaterialSamplerType
    normal = node(ue.MaterialExpressionTextureSample, -1080, 1230,
                  texture=kestrel_texture(part, "NormalDX"), sampler_type=sampler.SAMPLERTYPE_NORMAL)
    orm = node(ue.MaterialExpressionTextureSample, -1080, 1550,
               texture=kestrel_texture(part, "ORM"), sampler_type=sampler.SAMPLERTYPE_MASKS)
    output(custom(1240, "return normalize(lerp(float3(0,0,1), Detail, Strength));", Detail=normal,
                  Strength=node(ue.MaterialExpressionConstant, -1050, 1110, r=.55 if part == "Body" else .8)),
           prop.MP_NORMAL)
    output(custom(1550, "return Mask.r;", True, Mask=orm), prop.MP_AMBIENT_OCCLUSION)
    uv, rg, br, me, team = [node(ue.MaterialExpressionTextureCoordinate, -1400, 155*k-700,
                                 coordinate_index=k) for k in (0,2,3,4,5)]
    if part == "Body":
        tint = node(ue.MaterialExpressionVectorParameter, -1400, -950, parameter_name="Color",
                    default_value=ue.LinearColor(.003,.034,.323,1))
        base = custom(-680, """
float2 p = UV * 1500;
float fade = saturate(1.0 - max(fwidth(p.x), fwidth(p.y)) * .38);
float grain = frac(52.982 * frac(dot(floor(p), float2(.06711056,.00583715)))) - .5;
float3 color = float3(RG,BR.x);
float3 metal = lerp(color, color * float3(1,.52,.16), saturate(Tint.r*1.6));
float3 paint = (metal + Tint.rgb * float3(.95,1.15,.62)) * Team.x * (1 + grain * fade * .085);
return Team.x > .01 ? paint : color;
""", UV=uv, RG=rg, BR=br, Team=team, Tint=tint)
    else:
        base = custom(-680, "return float3(RG,BR.x);", RG=rg, BR=br)
    output(base, prop.MP_BASE_COLOR)
    output(custom(-290, "return Data.x;", True, Data=me), prop.MP_METALLIC)
    output(custom(-115, "return Data.y;", True, Data=br), prop.MP_ROUGHNESS)
    output(custom(60, "return Data.y;", True, Data=team), prop.MP_CUSTOM_DATA0)
    output(node(ue.MaterialExpressionConstant, -435, 235, r=.155 if glass else .105), prop.MP_CUSTOM_DATA1)
    if glass:
        output(custom(360, cards + "return sky*(.013+.062*Edge)*float3(.92,.97,1);",
                      R=reflection, Edge=fresnel), prop.MP_EMISSIVE_COLOR)
    else:
        output(custom(420, cards + """
float3 spec = Albedo * ME.x * .58 + (.033 + .17*Edge) * Coat.y;
spec += .05 * ME.x * float3(.75,.91,1.2);
return Albedo * ME.y + sky * spec * saturate(1.32 - 2*BR.y);
""", R=reflection, Edge=fresnel, Albedo=base, ME=me, BR=br, Coat=team), prop.MP_EMISSIVE_COLOR)
    if "-NullRHI" not in ue.SystemLibrary.get_command_line().split():
        graph.recompile_material(material)
    if not assets.save_loaded_asset(material, only_if_is_dirty=False):
        raise RuntimeError(name)
    return material


def car_lods(mesh, size):
    # The commandlet loads this editor module after subsystem initialization.
    # These mesh operations are stateless and only touch the supplied asset.
    editor = ue.get_default_object(ue.StaticMeshEditorSubsystem)
    build = editor.get_lod_build_settings(mesh, 0)
    build.set_editor_properties(dict(recompute_normals=False, recompute_tangents=False, generate_lightmap_u_vs=False,
                                     use_full_precision_u_vs=True))
    editor.set_lod_build_settings(mesh, 0, build)
    options = ue.StaticMeshReductionOptions()
    settings = []
    # Keep circular tyre profiles even on the smallest opponents.
    levels = [(1., 1.), (.34, .54 * size), (.085, .20 * size)]
    if not mesh.get_name().endswith(("Wheel", "Brake")):
        levels.append((.035, .07 * size))
    for fraction, screen in levels:
        lod = ue.StaticMeshReductionSettings()
        lod.set_editor_properties(dict(percent_triangles=fraction, screen_size=screen))
        settings.append(lod)
    options.set_editor_properties(dict(auto_compute_lod_screen_size=False, reduction_settings=settings))
    editor.set_lods(mesh, options)
    counts = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
    if len(counts) != len(levels) or not all(counts) or mesh.get_num_tex_coords(0) < 6:
        raise RuntimeError(f"Check LODs and surface channels on {mesh.get_name()}")
    ue.log(f"Match LOD {mesh.get_name()} {counts}")


def authored_lods(mesh, size):
    # Lower levels exported by the generator as <name>_LOD1.fbx, <name>_LOD2.fbx, ...
    # Used where automatic reduction cannot keep a tyre round. Same switch sizes as car_lods.
    editor = ue.get_default_object(ue.StaticMeshEditorSubsystem)
    name = mesh.get_name()
    screens = [1., .54 * size, .20 * size]
    for index in range(1, len(screens)):
        source = project / "Saved" / "Art" / "Match" / f"{name}_LOD{index}.fbx"
        if not source.is_file() or editor.import_lod(mesh, index, str(source)) != index:
            raise RuntimeError(f"Cannot import {source.name}")
    for index in range(len(screens)):
        build = editor.get_lod_build_settings(mesh, index)
        build.set_editor_properties(dict(recompute_normals=False, recompute_tangents=False,
                                         generate_lightmap_u_vs=False, use_full_precision_u_vs=True))
        editor.set_lod_build_settings(mesh, index, build)
    if not editor.set_lod_screen_sizes(mesh, screens):
        raise RuntimeError(f"Cannot set LOD screen sizes on {name}")
    counts = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
    if (len(counts) != len(screens) or not all(counts) or len(mesh.static_materials) != 1
            or any(mesh.get_num_tex_coords(i) < 6 for i in range(len(counts)))):
        raise RuntimeError(f"Check LODs, material slots and surface channels on {name}")
    ue.log(f"Match LOD {name} {counts}")


def import_mesh(name, size, material, lod_scale=None, authored=False):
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
    if lod_scale:
        (authored_lods if authored else car_lods)(mesh, lod_scale)
    if not assets.save_loaded_asset(mesh, only_if_is_dirty=False):
        raise RuntimeError(f"Cannot save {name}")


mat = pbr_material()
flags = ue.SystemLibrary.get_command_line().split()
if "-NVision74" in flags:
    import_mesh("SM_NVision74", (220, 104.66, 66.3), mat)
    import_mesh("SM_NVision74Wheel", (40, 15.63, 40), mat)
elif "-CarLineup" in flags:
    import_mesh("SM_Vesper", (210.25, 105.77, 57.2), mat)
    import_mesh("SM_Rampart", (202.57, 113.4, 58.55), mat)
    import_mesh("SM_Manta", (208.82, 108.86, 58.99), mat)
    import_mesh("SM_MantaWheel", (50, 18.5, 50), mat)
elif "-Kestrel" in flags:
    body = kestrel_material("Body")
    glass = kestrel_material("Glass")
    wheel = kestrel_material("Wheel")
    outlet = kestrel_material("Outlet")
    if "-MaterialsOnly" not in flags:
        import_mesh("SM_Kestrel", (222.88, 96.37, 61.2), body, 1.)
        import_mesh("SM_KestrelGlass", (146.05, 78.40, 22.06), glass, .69)
        import_mesh("SM_KestrelWheel", (41.93, 16.94, 41.95), wheel, .25)
        import_mesh("SM_KestrelBrake", (31.83, 9.86, 31.91), body, .20)
        import_mesh("SM_KestrelOutlet", (10.67, 18.08, 3.71), outlet, .09)
else:
    # Same detail steps as Kestrel. Opponents across the pitch fill only a few dozen pixels.
    import_mesh("SM_ModernRally", (183.91, 131.22, 58.55), mat, 1.)
    import_mesh("SM_RallyWheel", (50, 18.5, 50), mat, .25, authored=True)
    import_mesh("SM_RallyOutlet", (10.38, 15.22, 15.22), mat, .09)
    import_mesh("SM_Orbit", (274, 274, 274), mat)
ue.log("Match import passed")
