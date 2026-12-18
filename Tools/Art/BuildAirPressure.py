"""Generate the shared translucent jump, flip and touchdown material in Unreal."""
from pathlib import Path
import sys
import unreal as ue

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).parent))
from BoostMaterial import assets, build, folder

# UV0 runs along and across each curved strip. UV1 carries age and intensity,
# UV2 selects the profile and team. Keep the white edge clean of turbulence.
build("M_AirPressure", assets.load_asset(folder + "/T_Sunburst"), """
float u = Coord.x, v = Coord.y, age = State.x;
float flip = step(1.5, Layer.x);
float spray = step(.5, Layer.x) - flip;
float taper = saturate(4*u*(1-u));
float tip = 1.-smoothstep(.72,1.,u);
float width = lerp(.24+.76*taper, .08+.82*u*tip, flip);
float y = v/width;
float2 uv = float2(1.7*u-.28*age, .29*y-.43*age);
float2 flow = Texture2DSample(Cloud, CloudSampler, uv).rg-.5;
float wisp = Texture2DSample(Cloud, CloudSampler, uv*float2(2.6,.64)+.22*flow).r;
float bend = y + (.14+.43*age)*flow.x + .21*(wisp-.5);
float veil = exp2(-5.6*bend*bend)*(.09+.65*wisp);
veil *= lerp(.65,1.22,spray);
float feather = exp2(-12*abs(bend+.34+.12*sin(15*u+age*7)));
float d = abs(y-.16);
float aa = max(.035, fwidth(y)*.58);
float edge = exp2(-d*d/(aa*aa))*min(1.,.075/aa)*(1.-spray);
float glint = exp2(-19*abs(y-.55-.16*taper));
float ends = lerp(taper, smoothstep(0.,.68,u)*(1.-smoothstep(.89,1.,u)), flip);
float fade = ends * State.y * (1.-smoothstep(.4,.91,abs(y)));
fade *= lerp(1.,smoothstep(-.56,-.11,y),spray);
float3 tint = lerp(float3(.11,1.54,2.6),float3(2.5,.78,.13),Layer.y);
float3 mist = lerp(1.,tint,.29);
float3 light = mist*(veil+.17*feather) + (1.-.86*spray)*
    (tint*(.36*exp2(-8*d)+.68*glint) + (tint+1.65)*edge);
return float4(light*fade, saturate((veil*.54+edge*.38)*fade));
""")
ue.log("Match import passed: Air pressure material ready")
