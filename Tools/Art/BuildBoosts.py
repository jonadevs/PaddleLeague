"""Generate the four Garage effects inside the Unreal Python commandlet."""
from pathlib import Path
import sys
import struct
import zlib

import unreal as ue

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).parent))
from BoostMaterial import assets, build, folder, tools


def dragon(path):
    """Scan-convert the profile into three masks for shadow, jade and white fire."""
    width, height = 512, 256
    rows = [bytearray(width * 3) for _ in range(height)]

    def shape(rgb, points):
        # Coordinates in a 256 x 128 design space, snout to the right.
        for y, row in enumerate(rows):
            h = (y + .5) / 2
            xs = sorted(round(2 * (a + (h - b) * (c - a) / (d - b)))
                        for (a, b), (c, d) in zip(points, points[1:] + points[:1])
                        if min(b, d) <= h < max(b, d))
            for x1, x2 in zip(xs[::2], xs[1::2]):
                row[3*x1:3*x2] = bytes(rgb) * (x2-x1)

    ink, jade, shine, pearl = (255,0,0), (255,105,0), (255,225,18), (255,255,255)
    # Back-swept horns, brow, nasal ridge, open mouth and lower jaw.
    shape(ink, [(9,65),(67,38),(33,11),(85,31),(117,34),(90,12),(147,24),(181,47),
                (209,55),(226,49),(243,59),(239,72),(230,84),(207,77),(184,79),
                (161,72),(184,91),(226,98),(216,111),(174,108),(132,89),(88,93),
                (37,117),(67,90),(13,101),(44,75)])
    shape(jade, [(10,65),(81,40),(41,15),(98,38),(149,46),(110,23),(152,34),
                 (185,53),(222,60),(236,59),(226,68),(176,65),(145,58),(160,69),
                 (114,75),(76,95),(94,77),(29,93),(68,64)])
    shape(shine, [(9,65),(54,42),(105,45),(153,56),(87,51),(58,51)])
    shape(shine, [(90,12),(147,23),(180,46),(143,31)])
    shape(shine, [(45,16),(111,37),(145,48),(94,41)])
    shape(shine, [(153,39),(208,55),(225,49),(243,59),(222,56),(209,60),(182,56)])
    shape(ink, [(216,59),(229,56),(223,61)])
    shape(ink, [(107,44),(167,55),(193,66),(153,64)])
    shape(pearl, [(127,48),(173,58),(183,64),(153,60)])
    shape(shine, [(47,115),(111,76),(152,68),(125,77),(101,96),(100,87)])
    shape(shine, [(155,69),(194,74),(219,71),(234,80),(223,76),(194,78)])
    shape(jade, [(146,79),(179,98),(225,100),(210,109),(174,104)])
    shape(pearl, [(157,73),(184,90),(228,97),(207,100),(181,94)])
    for i, x in enumerate([181,191,201,211,221,231]):
        y = 75 if i < 5 else 78
        shape(pearl, [(x-5,y),(x+3,y),(x-2,y+(12 if i in (0,4) else 7))])
        if i < 5:
            y = 93 + i
            shape(shine, [(x,y),(x+6,y),(x+3,y-6)])

    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag+data))

    pixels = b''.join(b'\0' + row for row in rows)
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>2I5B', width, height, 8, 2, 0, 0, 0))
                     + chunk(b'IDAT', zlib.compress(pixels)) + chunk(b'IEND', b''))


source = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())) / "Saved/Art/T_Wraith.png"
source.parent.mkdir(parents=True, exist_ok=True)
dragon(source)
task = ue.AssetImportTask()
task.filename = str(source)
task.destination_path = folder
task.replace_existing = True
task.automated = True
tools.import_asset_tasks([task])
portrait, = [o for o in task.get_objects() if isinstance(o, ue.Texture2D)]
portrait.set_editor_properties(dict(srgb=False, compression_settings=ue.TextureCompressionSettings.TC_MASKS))
if not assets.save_loaded_asset(portrait, only_if_is_dirty=False):
    raise RuntimeError("Cannot save Wraith mask")

cloud = assets.load_asset(folder + "/T_Sunburst")
if not cloud:
    raise RuntimeError("Rebuild Sunburst first")

# Each sprite carries normalised age, a seed, strength and a layer index.
# The x axis follows the wake for water, ink and ghost fire.
common = """
float2 p = (Coord - .5) * 2.84;
float r = length(p);
float age = State.x, seed = State.y, gain = Layer.x;
float fade = gain * (1-smoothstep(.55,1,age));
float2 uv = p*.35 + float2(seed*3-age*.73,seed+.19*age);
float3 flow = Texture2DSample(Cloud, CloudSampler, uv).rgb - .5;
float2 q = p + .44*flow.xy;
float3 fine = Texture2DSample(Cloud, CloudSampler, q*.85 + float2(seed-age,seed)).rgb - .5;
float d = length(q) + .21*fine.z;
float edge = 1-smoothstep(1.13,1.41,r);
float halo = pow(saturate(1-r*.71),2);
"""

build("M_Riptide", cloud, common + """
if (Layer.y > 1.5)
{
    float drop = 1-smoothstep(.50,.75,r);
    float glint = 1-smoothstep(.05,.4,length(p-float2(-.21,.26)));
    return float4((float3(.025,.35,.85)*drop + float3(1.6,3,4)*(glint+.48*exp2(-17*abs(r-.57))))*gain, drop*gain);
}
float crest = q.y - .68 + .23*q.x*q.x + .35*fine.x;
float foam = smoothstep(-.17,.23,crest+.37*flow.z) + .69*exp2(-25*abs(crest));
float caustic = exp2(-18*abs(d-.74+.13*flow.z));
float3 water = lerp(float3(.001,.022,.18),float3(.002,.94,1.37),saturate(d*.68 + .73*flow.y - age*.76));
water += float3(.016,.44,.65)*caustic;
water = lerp(water,float3(1.8,2.65,3.2),saturate(foam*(.85+1.55*fine.z)));
float a = edge * (1-smoothstep(.76,1.05,d)) * fade;
return float4(water*a + float3(0,.1,.18)*halo*fade, a*.97);
""")

build("M_StarNursery", cloud, common + """
if (Layer.y > 1.5)
{
    float crossRay = exp2(-22*min(abs(p.x),abs(p.y))) * saturate(1-r*.78);
    float pulse = gain*(.25+.75*pow(sin(3.14159*saturate(age+seed*.4)),4));
    return float4((float3(6,4.4,7)*(crossRay+exp2(-11*r))+float3(1,.03,.95)*halo)*pulse,halo*pulse);
}
float3 dust = lerp(float3(3.4,.91,.39), float3(1.65,.035,.43), smoothstep(.01,.32,age+d*.14));
dust = lerp(dust,float3(.26,.008,.78),smoothstep(.26,.78,age+.18*flow.y));
float glint = exp2(-12*abs(d+.26*flow.z-.8));
float a = edge*(1-smoothstep(.44,1.18,d))*fade;
float density = saturate(.48+.88*flow.z+.63*fine.z+.53*glint);
return float4(dust*(density*density*1.5*a + .31*halo*fade) + float3(.46,.19,.66)*glint*a, a*.8);
""")

build("M_Brushfire", cloud, common + """
if (Layer.y > 1.5)
{
    float dab = (1-smoothstep(.45,.88,d))*gain;
    return float4((seed>.72?float3(.004,.002,.003):float3(1.65,.051,.003))*dab,dab);
}
float bend = p.y+.24*sin(p.x*3.1+age*7+seed*3)+flow.y*.26;
float bristle = Texture2DSample(Cloud, CloudSampler, float2(p.x*.17-age,bend*2.7+seed)).x;
float stroke = abs(bend)+.33*p.x*p.x+.13*bristle;
float ink = smoothstep(.68,.87,stroke+.19*flow.x+.065*bristle+.04*age);
float3 paint = lerp(float3(3.1,.94,.045),float3(1.95,.033,.003),smoothstep(.04,.41,age+stroke*.28));
paint *= .44+1.15*bristle;
float a = edge * (1-smoothstep(.85,1.02,stroke+fine.z*.18)) * fade;
return float4(lerp(paint,float3(.009,.004,.008),ink)*a, a*(1-.23*ink));
""")

build("M_TwinWraiths", cloud, common + """
if (Layer.y > 2.5)
{
    float2 face = float2(Coord.x,1-Coord.y);
    face.y += (.104*flow.x+.033*fine.x)*saturate(1.2-1.6*face.x);
    float3 mask = Texture2DSample(Portrait, PortraitSampler, saturate(face)).rgb;
    float a = mask.r * smoothstep(.035,.48,face.x+.22*flow.y) * gain;
    float eye = exp2(-14*length((face-float2(.62,.44))*float2(1,1.9)));
    float3 jade = float3(.001,.10,.045) + float3(.05,1.2,.37)*mask.g*mask.g;
    return float4(jade*a + (float3(2.4,4.6,2.55)*mask.b + float3(.15,2,.61)*eye)*gain, a);
}
if (Layer.y > 1.5)
{
    float glow = (halo + exp2(-7*r))*gain;
    return float4(float3(.065,2.3,.73)*glow, glow*.45);
}
float v = p.y+.36*flow.y+.14*sin(3*p.x+age*8);
float strand = Texture2DSample(Cloud, CloudSampler, float2(p.x*.28-age,v*1.24+seed)).x;
float wisp = exp2(-9*abs(v+.4*strand-.21)) + .61*exp2(-13*abs(abs(v)+.23*fine.y-.63));
float a = edge * (1-smoothstep(.37,1.25,d))*fade;
float3 mist = lerp(float3(0,.11,.08), float3(.014,1.08,.32),pow(strand,2));
return float4((mist+float3(.125,1.39,.51)*wisp)*a + float3(.001,.16,.04)*halo*fade,a*.76);
""", portrait)

ue.log("Match import passed: Garage boost materials ready")
