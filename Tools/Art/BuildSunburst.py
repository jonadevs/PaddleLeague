"""Run with the Unreal Python commandlet. See Tools/Art/README.md."""
from pathlib import Path
import math
import random
import struct
import zlib

import unreal as ue


def turbulence(path):
    """Periodic, independently seeded channels for distortion and flame density."""
    rng = random.Random(811)
    size = 256
    channels = []
    for _ in range(3):
        data = [0.] * size**2
        for octave in range(6):
            n = 4 << octave
            grid = [[rng.uniform(-1, 1) for _ in range(n)] for _ in range(n)]
            def weights(i):
                t = i * n / size
                a = math.floor(t)
                f = t - a
                return a, (a + 1) % n, f*f*(3-2*f)
            table = [weights(i) for i in range(size)]
            for y, (a, b, t) in enumerate(table):
                row = [x + t * (z-x) for x, z in zip(grid[a], grid[b])]
                for x, (c, d, f) in enumerate(table):
                    data[y*size+x] += (row[c] + f * (row[d]-row[c])) * .57**octave
        channels.append(bytes(max(0, min(255, round(127.5 + 91*v))) for v in data))

    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag+data))

    pixels = bytes(v for rgb in zip(*channels) for v in rgb)
    stride = size*3
    rows = b''.join(b'\0'+pixels[i:i+stride] for i in range(0, len(pixels), stride))
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>2I5B', size, size, 8, 2, 0, 0, 0))
                     + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))


folder = "/Game/PaddleLeague/Styles/Match"
assets = ue.get_editor_subsystem(ue.EditorAssetSubsystem)
tools = ue.AssetToolsHelpers.get_asset_tools()
graph = ue.MaterialEditingLibrary
source = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())) / "Saved/Art/T_Sunburst.png"
source.parent.mkdir(parents=True, exist_ok=True)
turbulence(source)
task = ue.AssetImportTask()
task.filename = str(source)
task.destination_path = folder
task.replace_existing = True
task.automated = True
tools.import_asset_tasks([task])
texture, = [o for o in task.get_objects() if isinstance(o, ue.Texture2D)]
texture.set_editor_properties(dict(srgb=False, compression_settings=ue.TextureCompressionSettings.TC_MASKS))
if not assets.save_loaded_asset(texture, only_if_is_dirty=False):
    raise RuntimeError("Cannot save Sunburst turbulence")

name = "M_Sunburst"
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
# a phase per particle, intensity and layer (curl, head or square).
params = {key: node(ue.MaterialExpressionTextureCoordinate, -1130, 175*i, coordinate_index=i)
          for i, key in enumerate(("Coord", "State", "Layer"))}
params["Cloud"] = node(ue.MaterialExpressionTextureObject, -1130, 550, texture=texture,
                       sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_MASKS)
pins = []
for key in params:
    pin = ue.CustomInput()
    pin.set_editor_property("input_name", key)
    pins.append(pin)

fire = node(ue.MaterialExpressionCustom, -770, 100, inputs=pins, description="Sunburst",
            output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4, code="""
float2 p = (Coord - .5) * 2.84;
float r = length(p);
float age = State.x;
float seed = State.y;
float gain = Layer.x;
if (Layer.y > 1.5)
{
    float square = 1 - smoothstep(.64, .89, max(abs(p.x),abs(p.y)));
    return float4(float3(8,2.8,.065) * (square + .4 * saturate(1-r*.72)) * gain, square*gain);
}
float head = Layer.y;
float2 uv = p*.34 + float2(seed*3, seed + age*.59);
float3 flow = Texture2DSample(Cloud, CloudSampler, uv).rgb - .5;
float2 q = p + .49*flow.xy;
float3 fine = Texture2DSample(Cloud, CloudSampler, q*.68 + float2(age*.55,seed)).rgb - .5;
float3 detail = Texture2DSample(Cloud, CloudSampler, q*1.77 + fine.xy*.31 - age*.76).rgb - .5;
float d = length(q) + .16*fine.x + .08*detail.y;
float rim = 1 - smoothstep(.78,1.10,d + age*age*.32);
float fold = abs(flow.z + fine.z*.73 + .33*detail.z);
float flame = exp2(-10*fold) + .52*exp2(-14*abs(d-.74));
float hot = saturate(.91 - d*.68 - age*.87 + .44*flame + .23*head);
float3 amber = float3(.66,.026,.0004);
float3 gold = float3(3.1,.79,.002);
float3 color = lerp(amber, gold, smoothstep(.06,.8,hot));
color += float3(2.5,2.4,.74)*pow(hot,6)*saturate(1-age*2.7);
color *= .45 + flame*1.14 + .43*fine.y + .31*detail.x;
float fade = 1 - smoothstep(.54,1,age);
float alpha = rim * fade * gain * (.84+.16*head);
float halo = pow(saturate(1 - r*.705), 2) * fade * gain;
return float4(color*alpha + float3(.48,.12,.001)*halo, alpha);
""")
for key, value in params.items():
    connect(value, fire, key)
for rgb, output in [(True, ue.MaterialProperty.MP_EMISSIVE_COLOR), (False, ue.MaterialProperty.MP_OPACITY)]:
    mask = node(ue.MaterialExpressionComponentMask, -350, 50 if rgb else 320, r=rgb, g=rgb, b=rgb, a=not rgb)
    connect(fire, mask)
    if not graph.connect_material_property(mask, "", output):
        raise RuntimeError(str(output))
if not assets.save_loaded_asset(mat, only_if_is_dirty=False):
    raise RuntimeError(name)
ue.log("Match import passed: Sunburst material ready")
