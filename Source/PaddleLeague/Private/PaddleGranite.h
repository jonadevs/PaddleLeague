#pragma once

#if WITH_EDITOR
namespace PaddleReshuffle
{
    // Baked into M_AlpineGranite by PaddleMaterials. All distances on the rock
    // are in unscaled centimetres, except Blaze which is in brush widths.
    constexpr const TCHAR* GraniteShader = TEXT(R"(
        float3 p = float3(StoneXY, StoneZSeed.x);
        float seed = StoneZSeed.y;
        float3 dx = ddx(p), dy = ddy(p);
        float pixel = max(.01, max(length(dx), length(dy)));

        // Project diagonally through the stone so layers wrap over every edge.
        float2 q = float2(p.x + .39*p.y, p.z - .47*p.y);
        float2 cell = (q + seed * float2(19.,37.)) / float2(96.,73.);
        float2 f = frac(cell);
        float3 tri = float3(floor(cell), step(1.,f.x+f.y));
        float facet = frac(52.982 * frac(dot(tri,float3(.06711,.00584,.37))));
        float fold = 9.*abs(frac(q.x/230. + seed*.17)-.5)
                   + 4.*abs(frac(q.x/75. + q.y/173.)-.5);
        float bed = q.y - .38*q.x + 3.*fold + seed*27.;
        float t = frac(bed/389. + .065*sin(q.x*.018 + q.y*.007 + seed));
        float3 slate = float3(.12,.139,.166);
        float3 granite = float3(.32,.33,.352);
        float3 rock = lerp(slate, granite, .24 + .38*step(.22,t) + .28*step(.74,t));
        rock *= .925 + .15*facet;
        rock *= 1. - .20*exp2(-p.z/31.);

        // Tapered quartz streaks with a faint darker seam along one side.
        float vein = q.y - .30*q.x + 2.4*fold + seed*9. - 38.;
        float dist = abs(frac(vein/480.+.5)-.5)*480.;
        float width = 1.3 + 4.7*saturate(1. - abs(frac(q.x/406.+seed*.3)-.5)*3.);
        float aa = max(.7, min(20.,pixel*.65));
        rock *= 1. - .11*(1.-smoothstep(width,width+aa+4.,dist));
        rock = lerp(rock,float3(.79,.73,.60),.87*(1.-smoothstep(width-aa,width+aa,dist)));

        // Small clusters of ochre and sage lichen grow at the foot of the rock.
        float up = abs(normalize(cross(dx,dy)).z);
        float2 root = p.xy + float2(.36,-.28)*p.z + seed*15.;
        float2 waves = sin(root*.029) + .42*sin(root.yx*.073);
        float3 patch = floor((p + 4.*float3(waves,facet))/13.);
        float fleck = frac(52.982 * frac(dot(patch,float3(.06711,.00584,.037))));
        float edge = 30.*(waves.x+waves.y) + 22.*fleck - 25.;
        float moss = smoothstep(-3.,3.,edge - p.z + 7.*facet) * (1.-smoothstep(.8,.99,up));
        rock = lerp(rock,lerp(float3(.135,.15,.046),float3(.36,.34,.10),.65*fleck+.35*facet),moss);

        // Three individual strokes, with softened corners and worn paint.
        float2 brush = clamp(Blaze,-2.,2.);
        float row = clamp(round(brush.y/.265),-1.,1.);
        float2 d = abs(brush - float2(.012*row,.265*row))-float2(.45,.065);
        float sdf = length(max(d,0.)) + min(max(d.x,d.y),0.) - .052;
        float feather = clamp(fwidth(sdf),.005,.09);
        float paint = 1.-smoothstep(-feather,feather,sdf);
        rock = lerp(rock,abs(row) < .5 ? float3(.73,.014,.026) : float3(.94,.94,.88),paint*.98);

        // Filter out the fine mineral grain before it can sparkle downfield.
        float3 g = frac(floor(p*.62)*float3(.1031,.11369,.13787));
        g += dot(g, g.yzx+19.19);
        float grain = frac((g.x+g.y)*g.z);
        return rock * (1. + (.5-grain)*.31*(1.-smoothstep(.7,3.8,pixel)));
    )");
}
#endif
