// Editor preview and the PaddleMaterials commandlet build identical graphs.
namespace
{
    UMaterial* ClubGlassSurface()
    {
        FSampleGraph Graph(TEXT("M_ClubGlass"));
        Graph.Material->BlendMode = BLEND_Translucent;
        Graph.Material->TwoSided = true;
        auto* Fade = Graph.Node<UMaterialExpressionScalarParameter>();
        Fade->ParameterName = TEXT("PanelFade");
        Fade->bUseCustomPrimitiveData = true;
        Fade->PrimitiveDataIndex = 0;

        // Panel coordinates in cm stay continuous across fade patches. Filter each axis
        // independently so an oblique view loses the distant seams before they alias.
        auto* Coverage = Graph.Expression(TEXT(R"(
            float roof = step(.5,Kind.x);
            float net = step(1.5,Kind.x);
            float pitch = lerp(lerp(410.,640.,roof),64.,net);
            float2 d = abs(frac(Panel/pitch + .5)-.5)*pitch;
            float2 px = max(fwidth(Panel),.05);
            float nearWall = 1.-smoothstep(180.,1280.,length(Eye-Pos));
            float nearBall = 1.-smoothstep(100.,590.,length(Ball.xyz-Pos));
            float focus = max(nearWall,nearBall);
            // Marine tension lines carry a little more weight near the pitch.
            float2 w = lerp(1.4+focus*1.5+Parts.z*(1.-roof)*.55,Parts.y*.84,net);
            float2 seam = saturate((w*.5-d)/px+.5)*min(1.,w/px);
            seam *= 1.-smoothstep(.06,.3,px/pitch);
            float2 crossArm = saturate((13.-d)/px+.5);
            float2 stroke = saturate((2.-d)/px+.5)*min(1.,4./px);
            float mark = max(crossArm.x*stroke.y,crossArm.y*stroke.x);
            // One uniform joint style per court. Use the same pixel footprint
            // as the seams so small fittings recede without flashing.
            float footprint = max(px.x,px.y);
            float radius = length(d);
            if (Parts.x > 3.5)
            {
                float stitch = abs(d.x-10.);
                mark = stroke.y*saturate((6.-stitch)/px.x+.5);
            }
            else if (Parts.x > 2.5)
                mark = saturate((2.3-abs(radius-10.))/footprint+.5)*min(1.,5./footprint);
            else if (Parts.x > 1.5)
                mark = saturate((3.-abs(d.x+d.y-13.))/footprint+.5)*min(1.,6./footprint);
            else if (Parts.x > .5)
                mark = saturate((6.-radius)/footprint+.5)*min(1.,12./footprint);
            mark *= 1.-smoothstep(12.,38.,footprint);
            float alpha = lerp(lerp(.19,.095,roof)+focus*.44,.65,net);
            float grid = max(seam.x,seam.y)*alpha;
            float coverage = max(grid,mark*(1.-net)*.78);
            if (abs(Surge.x)>4000. && net<.5)
            {
                float front = length(float3(Pos.xy-Surge.xy,Pos.z*.45))-Surge.z*8700.;
                float pulse = (1.-smoothstep(80.,560.,abs(front)))*(1.-smoothstep(1.05,1.52,Surge.z));
                float2 edge = saturate((6.-d)/px+.5)*min(1.,12./px);
                coverage = max(coverage,pulse*(.038+.82*max(edge.x,edge.y)));
            }
            return coverage*(1.-FadeAmount);
        )"), {{TEXT("Panel"),Graph.UV(0)}, {TEXT("Kind"),Graph.UV(1)},
            {TEXT("Pos"),Graph.Node<UMaterialExpressionWorldPosition>()},
            {TEXT("Eye"),Graph.Node<UMaterialExpressionCameraPositionWS>()},
            {TEXT("Surge"),Graph.Parameter(TEXT("GoalWave"))},
            {TEXT("Parts"),Graph.Parameter(TEXT("Fittings"))},
            {TEXT("Ball"),Graph.Parameter(TEXT("BallPosition"))},{TEXT("FadeAmount"),Fade}});
        Coverage->OutputType = CMOT_Float1;
        Graph.Material->GetExpressionInputForProperty(MP_Opacity)->Connect(0,Coverage);
        Graph.Output(MP_EmissiveColor,TEXT(R"(
            float3 cord = lerp(float3(.21,.56,.94),float3(1.,.51,.19),step(0.,Kind.y));
            float3 color = lerp(Tint.rgb,cord,step(1.5,Kind.x));
            if (abs(Surge.x)>4000. && Kind.x<1.5)
            {
                float3 team = Surge.x>0. ? float3(.04,1.45,4.8) : float3(5.,1.05,.09);
                float front = length(float3(Pos.xy-Surge.xy,Pos.z*.45))-Surge.z*8700.;
                color = lerp(color,team,(1.-smoothstep(110.,610.,abs(front)))*(1.-smoothstep(1.05,1.52,Surge.z)));
            }
            return color;
        )"), {{TEXT("Kind"),Graph.UV(1)},{TEXT("Tint"),Graph.Parameter(TEXT("Color"))},
            {TEXT("Pos"),Graph.Node<UMaterialExpressionWorldPosition>()},{TEXT("Surge"),Graph.Parameter(TEXT("GoalWave"))}});
        return Graph.Finish();
    }

    UMaterial* ClubBankSurface()
    {
        FSampleGraph Graph(TEXT("M_ClubBank"));
        // Keep the entire driveable curve visible from inside. A pearl finish
        // picks out the ceiling edge even on the unlit underside of the bank.
        Graph.Output(MP_BaseColor,TEXT("return Paint.rgb;"),{{TEXT("Paint"),Graph.Parameter(TEXT("Color"))}});
        Graph.Output(MP_EmissiveColor,TEXT(R"(
            float3 team = lerp(float3(.04,.39,1.),float3(1.,.24,.018),step(0.,Pos.x));
            if (Pos.z > Court.x*.5)
            {
                float h = saturate((Court.x-Pos.z)/Court.y);
                float3 pearl = Rail.rgb*lerp(.16,1.,smoothstep(.0,.48,h));
                float stripeMask = 1.-smoothstep(.032,.039,abs(h-.64));
                float edge = 1.-smoothstep(.03,.16,h);
                return lerp(pearl,team*2.,stripeMask)+edge*.18;
            }
            // Paint flares from the post into the tapered banks. Respect split
            // openings and leave the continuous bank below raised goals alone.
            float fromPost = abs(abs(Pos.y)-Opening.x)-Opening.y;
            float t = saturate(fromPost/abs(Opening.z));
            float stripe = 1.-smoothstep(.13,.21,abs(Pos.z/max(1.,Court.y*t*t*(3.-2.*t))-.29));
            float mask = (1.-smoothstep(.24,1.,t))*step(0.,Opening.z)*step(Court.z-Court.y,abs(Pos.x));
            return team*(mask*(.3+stripe*1.35));
        )"),{{TEXT("Pos"),Graph.Node<UMaterialExpressionWorldPosition>()},
            {TEXT("Rail"),Graph.Parameter(TEXT("RailTint"))},
            {TEXT("Court"),Graph.Parameter(TEXT("CourtSize"))},{TEXT("Opening"),Graph.Parameter(TEXT("Opening"))}});
        Graph.Constant(MP_Roughness,.37f);
        return Graph.Finish(false);
    }

    UMaterial* MotorNetSurface()
    {
        FSampleGraph Graph(TEXT("M_MotorNet"));
        // Unrolled distance along the rear bank. A pair of satin bands and a fine,
        // team-tinted weave show the curve even when the goal is in deep shade.
        Graph.Output(MP_EmissiveColor,TEXT(R"(
            float2 Arc = float2(Sheet.x,Span.y*asin(clamp(Sheet.y,-1.,1.)));
            float crest = 0.;
            if (abs(Ripple.z)>2.)
            {
                float age = abs(Ripple.z)-3.;
                float2 delta = Arc-Ripple.xy;
                float r = length(delta);
                float s = r-1640.*age;
                float edge = saturate((Span.x-abs(Arc.x))/112.)*saturate((505.-abs(Arc.y))/92.);
                float decay = (1.-smoothstep(.72,1.29,age))*smoothstep(0.,.065,age);
                float wave = exp(-abs(s)*.0042)*decay;
                Arc -= delta/max(76.,r)*sin(s*.023)*wave*edge*30.;
                crest = wave*(.74+.26*cos(s*.035));
            }
            float2 d = abs(frac(Arc/64.+.5)-.5)*64.;
            float2 px = max(.01,fwidth(Arc));
            float2 thread = saturate((Cord.x*.5-d)/px+.5)*min(1.,Cord.x/px)*(1.-smoothstep(6.,22.,px));
            float weave = max(thread.x,thread.y);
            float t = abs(Arc.y)/505.;
            float lane = abs(abs(Arc.x)-Span.x*.71+48.*t);
            float band = 1.-smoothstep(28.,32.,lane)+.55*(1.-smoothstep(5.,9.,abs(lane-49.)));
            float3 ground = float3(.014,.023,.042)+Tint.rgb*(.02+.075*band);
            float3 team = Ripple.z>0. ? float3(.06,1.36,4.) : float3(4.,.88,.08);
            return ground*(1.15-.52*t)+weave*lerp(Tint.rgb*.4+float3(.055,.058,.065),float3(.55,.53,.45),Cord.y)
                + team*crest*(.095+weave*1.6);
        )"), {{TEXT("Sheet"),Graph.UV(0)}, {TEXT("Span"),Graph.UV(1)}, {TEXT("Cord"),Graph.Parameter(TEXT("CordProfile"))},
            {TEXT("Ripple"),Graph.Parameter(TEXT("NetImpact"))},
            {TEXT("Tint"),Graph.Parameter(TEXT("Color"))}});
        return Graph.Finish();
    }
}
