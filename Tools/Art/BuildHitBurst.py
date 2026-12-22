"""Generate the contact burst drawn where a car hits the ball."""
import unreal as ue

folder, name = "/Game/PaddleLeague/Styles/Match", "M_HitBurst"
assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
graph = ue.MaterialEditingLibrary

if assets.does_asset_exist(f"{folder}/{name}"):
    mat = assets.load_asset(f"{folder}/{name}")
    graph.delete_all_material_expressions(mat)
else:
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
mat.set_editor_properties(dict(two_sided=True, blend_mode=ue.BlendMode.BLEND_ALPHA_COMPOSITE,
                               shading_model=ue.MaterialShadingModel.MSM_UNLIT, enable_responsive_aa=True))


def node(cls, x, y, **params):
    obj = graph.create_material_expression(mat, cls, x, y)
    obj.set_editor_properties(params)
    return obj


def connect(src, dest, slot=""):
    if not graph.connect_material_expressions(src, "", dest, slot):
        raise RuntimeError(f"Missing material pin {slot}")


# UV0 runs around the bowl and outwards. UV1 and UV2 hold the position on it, in the mesh's own space, where
# the ball's centre and radius also arrive. That avoids large world coordinates.
inputs = {key: node(ue.MaterialExpressionTextureCoordinate, -1130, 150 * i, coordinate_index=i)
          for i, key in enumerate(("Coord", "PosXY", "PosZ"))}
for i, (key, value) in enumerate((("Age", .3), ("Strength", .5), ("Glow", .5), ("Seed", 1.), ("BallRadius", .2))):
    inputs[key] = node(ue.MaterialExpressionScalarParameter, -1130, 480 + 100 * i, parameter_name=key, default_value=value)
for i, (key, value) in enumerate((("Team", (.06, .42, 1., 1.)), ("Ball", (.2, 0., 0., 0.)))):
    inputs[key] = node(ue.MaterialExpressionVectorParameter, -1130, 1000 + 220 * i, parameter_name=key,
                       default_value=ue.LinearColor(*value))
view = node(ue.MaterialExpressionTransform, -1130, 1440,
            transform_source_type=ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
            transform_type=ue.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
connect(node(ue.MaterialExpressionCameraVectorWS, -1400, 1440), view)
inputs["View"] = view
inputs["Soft"] = node(ue.MaterialExpressionDepthFade, -1130, 1560, fade_distance_default=45.)

pins = []
for key in inputs:
    pin = ue.CustomInput()
    pin.set_editor_property("input_name", key)
    pins.append(pin)
burst = node(ue.MaterialExpressionCustom, -770, 100, inputs=pins, description=name,
             output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4, code="""
float r = Coord.y, s = Strength;
float left = 1.-Age;
float front = 1.-pow(left, 2.6);
// The shock ring: thin and faint on a tap, broad and hot on a rocket.
float at = lerp(.42, .97, front);
float width = lerp(.05, .085, s)*(.55+.75*Age);
float d = (r-at)/width;
float ring = exp2(-3.2*d*d)*left*left;
float wake = exp2(-7.*max(0., at-r))*step(r, at)*.09*left*left;
// Sparks race out between the rays' tail and head. Harder hits throw more of them, and farther.
float sparks = 0.;
for (int layer = 0; layer < 2; ++layer)
{
    float cells = layer ? 23. : 14.;
    float a = Coord.x*cells;
    float id = fmod(floor(a), cells);
    float3 h = frac(sin(float3(1.,2.3,3.7)*(id*12.989+layer*41.7+Seed*7.31)+float3(0.,1.7,4.1))*43758.547);
    float side = abs(frac(a)-.3-.4*h.x);
    float head = lerp(.35, 1., front)*lerp(.62, .99, h.y);
    float tail = head-lerp(.07, .5, s)*lerp(.55, 1., h.x)*(.25+.75*left);
    float body = smoothstep(tail, head, r)*(1.-smoothstep(head-.012, head+.022, r));
    float thin = lerp(.08, .15, s)*lerp(.6, 1., h.x);
    sparks += body*exp2(-6.*side*side/(thin*thin))*step(h.z, lerp(.25, .95, s))*(.35+.65*left);
}
sparks *= lerp(.5, 1.5, s)*smoothstep(0., .3, left);
// Nothing may cover the ball: clear its outline along the line of sight, whatever the angle.
float3 to = Ball.xyz-float3(PosXY.x, PosXY.y, PosZ.x);
float3 v = normalize(View);
float gap = length(to-dot(to, v)*v)/BallRadius;
float outside = smoothstep(1.03, 1.3, gap);
float edge = 1.-smoothstep(.93, 1., r);
float fade = outside*edge*saturate(Soft)*Glow;
float core = saturate(ring*.75+sparks);
float3 hot = lerp(Team.rgb*1.5+.12, float3(1.,.97,.9), .5*core);
float light = ring*lerp(.9, 1.5, s)+wake+sparks*lerp(1., 2.8, s);
return float4(hot*light*fade, saturate((ring*.34+wake+sparks*.5)*fade));
""")
for key, value in inputs.items():
    connect(value, burst, key)
for rgb, output in ((True, ue.MaterialProperty.MP_EMISSIVE_COLOR), (False, ue.MaterialProperty.MP_OPACITY)):
    mask = node(ue.MaterialExpressionComponentMask, -350, 50 if rgb else 320, r=rgb, g=rgb, b=rgb, a=not rgb)
    connect(burst, mask)
    if not graph.connect_material_property(mask, "", output):
        raise RuntimeError(str(output))
if not assets.save_loaded_asset(mat, only_if_is_dirty=False):
    raise RuntimeError(name)
ue.log("Match import passed: Hit burst material ready")
