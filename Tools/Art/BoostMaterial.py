"""Shared Unreal graph for the batched boost sprites."""
import unreal as ue

folder = "/Game/PaddleLeague/Styles/Match"
assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
tools = ue.AssetToolsHelpers.get_asset_tools()
graph = ue.MaterialEditingLibrary


def build(name, texture, shader, mask_texture=None):
    if assets.does_asset_exist(f"{folder}/{name}"):
        mat = assets.load_asset(f"{folder}/{name}")
        graph.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_properties(dict(two_sided=True, blend_mode=ue.BlendMode.BLEND_ALPHA_COMPOSITE,
                                   shading_model=ue.MaterialShadingModel.MSM_UNLIT, enable_responsive_aa=True))

    def node(cls, x, y, **params):
        obj = graph.create_material_expression(mat, cls, x, y)
        obj.set_editor_properties(params)
        return obj

    def connect(src, dest, slot=""):
        if not graph.connect_material_expressions(src, "", dest, slot):
            raise RuntimeError(f"Missing material pin {slot}")

    # The first UV set spans a billboard. The next two carry normalised age,
    # a phase per particle, intensity and layer (curl, head, spark or portrait).
    params = {key: node(ue.MaterialExpressionTextureCoordinate, -1130, 175*i, coordinate_index=i)
              for i, key in enumerate(("Coord", "State", "Layer"))}
    params["Cloud"] = node(ue.MaterialExpressionTextureObject, -1130, 550, texture=texture,
                           sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_MASKS)
    if mask_texture:
        params["Portrait"] = node(ue.MaterialExpressionTextureObject, -1130, 750, texture=mask_texture,
                                  sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_MASKS)
    pins = []
    for key in params:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)

    fire = node(ue.MaterialExpressionCustom, -770, 100, inputs=pins, description=name,
                output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4, code=shader)
    for key, value in params.items():
        connect(value, fire, key)
    for rgb, output in [(True, ue.MaterialProperty.MP_EMISSIVE_COLOR), (False, ue.MaterialProperty.MP_OPACITY)]:
        mask = node(ue.MaterialExpressionComponentMask, -350, 50 if rgb else 320, r=rgb, g=rgb, b=rgb, a=not rgb)
        connect(fire, mask)
        if not graph.connect_material_property(mask, "", output):
            raise RuntimeError(str(output))
    if not assets.save_loaded_asset(mat, only_if_is_dirty=False):
        raise RuntimeError(name)
