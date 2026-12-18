// Editor-only graphs. The same builders feed preview and PaddleMaterials.
// Reuse the filtered grain, height derivatives and low frequency noise of the
// Stadium texture. Each draw uses a uniform profile, with no per-prop textures.
namespace
{
    UMaterial* ScenerySurface()
    {
        FSampleGraph Graph(TEXT("M_Scenery"));
        auto* Finish = Graph.Parameter(TEXT("Profile"));
        auto* Tint = Graph.Parameter(TEXT("Color"));
        auto* Position = Graph.Node<UMaterialExpressionWorldPosition>();
        auto* Detail = Graph.Expression(TEXT(R"(
            float3 n = abs(Parameters.TangentToWorld[2]);
            float2 p = n.z>.68 ? Pos.xy : float2(n.x>n.y?Pos.y:Pos.x,Pos.z);
            float4 a = Texture2DSample(Grain,GrainSampler,p/1900.)-.5;
            float4 g = Texture2DSample(Grain,GrainSampler,p/396.)-.5;
            float coarse = a.a+.45*g.a;
            float fine = a.b+.6*g.b;
            float kind = Style.x;
            if (kind<1.5) // Timber, oriented along each beam where supplied.
            {
                float2 wood = lerp(p,Board,Style.y);
                float4 fiber = Texture2DSample(Grain,GrainSampler,
                    (wood+float2(0,coarse*13.))/float2(1690.,135.))-.5;
                float ring = sin(wood.y*.38+coarse*6.)*saturate(1.-fwidth(wood.y)*.07);
                return float4(1.06+.64*coarse+.82*fiber.a+.57*fiber.b+.09*ring,.56+.23*fiber.a,fiber.rg*.31);
            }
            if (kind<2.5) // Strata continue across the seams between rocks.
            {
                float h = Pos.z + 95.*sin(Pos.x*.00088+Pos.y*.00031)+56.*coarse;
                float band = sin(h*.034)+.6*cos(h*.079)+.4*sin(h*.156);
                float shelf = lerp(.84,1.14,smoothstep(.04,.8,Parameters.TangentToWorld[2].z));
                return float4(shelf*(1.+.21*band*(1.-n.z)+.68*coarse+.54*fine),.86+.13*g.a,(a.rg+g.rg)*.65);
            }
            if (kind<3.5) // Chalk and limewash, with a little vertical runoff.
            {
                float stain = Texture2DSample(Grain,GrainSampler,p/float2(365,2140)).a-.5;
                return float4(.99+.31*coarse+.33*stain+.42*fine,.82+g.a*.21,g.rg*.41);
            }
            if (kind<4.5) // Soft, diffuse pressed fibers.
            {
                float fiber = Texture2DSample(Grain,GrainSampler,p/float2(780,231)).b-.5;
                return float4(.99+.29*coarse+.47*fine+.21*fiber,.92,(a.rg+g.rg)*.19);
            }
            if (kind<6.5) // Stiff canvas or velvet pile.
            {
                float2 thread = sin(p*.97)*saturate(1.-fwidth(p)*.23);
                return float4(.99+.35*coarse+.49*fine+.085*(thread.x+thread.y),
                    kind<5.5?.83:.68,g.rg*.37+thread*.095);
            }
            if (kind<8.5 || kind>14.5) // Enamel, brushed alloy and brass.
            {
                float4 brush = Texture2DSample(Grain,GrainSampler,p/float2(468,103))-.5;
                return float4(1.+.24*brush.a+.34*brush.b,.39+.18*g.a,brush.rg*.14);
            }
            if (kind<9.5) // Broken leaf clusters, with a little transmitted light.
                return float4(1.04+coarse*.65+.75*fine+g.a*.52,.69+g.a*.16,g.rg*.31);
            if (kind<10.5) // Two scales of dry strokes along the painted field.
            {
                float2 canvas = float2(p.y,p.x+8.*sin(p.y*.008)+13.*coarse);
                float4 wash = Texture2DSample(Grain,GrainSampler,canvas/float2(2200,715))-.5;
                float4 stroke = Texture2DSample(Grain,GrainSampler,canvas/float2(610,68))-.5;
                float weight = smoothstep(770.,2100.,length(p));
                return float4(1.+weight*(.52*wash.a+.31*stroke.a+.21*stroke.b),.92,0,0);
            }
            if (kind<11.5)
            {
                float4 rubber = Texture2DSample(Grain,GrainSampler,p/166.)-.5;
                return float4(1.+.13*coarse+.38*rubber.b+.26*g.b,.71+g.a*.16,rubber.rg*.37);
            }
            if (kind<12.5)
            {
                float4 stems = Texture2DSample(Grain,GrainSampler,p/float2(590.,158.))-.5;
                return float4(1.+coarse*.85+.51*stems.a+.62*fine,.87,stems.rg*.55);
            }
            if (kind<13.5)
            {
                float course = p.y/79.;
                float2 tile = float2(p.x/137.+.5*floor(course),course);
                float2 gaps = abs(frac(tile+.5)-.5);
                float seam = 1.-smoothstep(.004,.033+fwidth(course),min(gaps.x,gaps.y));
                return float4(1.+.47*coarse+.32*fine-.32*seam,.72+g.a*.21,g.rg*.42);
            }
            return float4(.02,.48,0,0);
        )"),{{TEXT("Style"),Finish},{TEXT("Pos"),Position},{TEXT("Grain"),MapInput(Graph)},{TEXT("Board"),Graph.UV(0)}});
        Detail->OutputType = CMOT_Float4;
        Relief(Graph,Detail);
        Graph.Output(MP_BaseColor,TEXT("return max(.12,D.x)*Tint.rgb;"),{{TEXT("D"),Detail},{TEXT("Tint"),Tint}});
        Graph.Output(MP_EmissiveColor,TEXT(R"(
            float3 N = normalize(Parameters.TangentToWorld[2]);
            float edge = pow(saturate(1.-abs(dot(N,Parameters.CameraVector))),2.);
            float kind = Style.x;
            if (abs(kind-14.)<.1) // Falloff inside the recessed analog dials.
            {
                float2 q = abs(Board*2.-1.);
                float v = max(q.x,q.y);
                float glass = .11*smoothstep(.87,.98,q.y)*(1.-q.x);
                return Tint.rgb*(1.72-.93*smoothstep(.46,1.04,v)+glass);
            }
            if (abs(kind-15.)<.1)
            {
                float2 r = Board*2.-1.;
                float v = abs(dot(normalize(r+float2(.001,0)),float2(.81,.586)));
                float spin = sin(length(r)*148.)*saturate(1.-fwidth(length(r))*55.);
                return Tint.rgb*(.54+.81*pow(v,5.)+.047*spin);
            }
            if (abs(kind-9.)<.1) return Tint.rgb*(.21+.29*edge)*max(.28,D.x);
            if (abs(kind-6.)<.1) return Tint.rgb*(.13+.39*edge)*max(.22,D.x);
            if (kind>6.5 && kind<8.5) return Tint.rgb*(.059+.18*edge);
            return Tint.rgb*(.047*D.x);
        )"),{{TEXT("Tint"),Tint},{TEXT("Style"),Finish},{TEXT("D"),Detail},{TEXT("Board"),Graph.UV(0)}});
        auto* Metal = Graph.Expression(TEXT("return abs(Style.x-8.)<.1 || Style.x>14.5 ? .48 : .0;"),
            {{TEXT("Style"),Finish}});
        Metal->OutputType = CMOT_Float1;
        Graph.Material->GetExpressionInputForProperty(MP_Metallic)->Connect(0,Metal);
        return Graph.Finish(false);
    }

    UMaterial* HumpbackSurface()
    {
        FSampleGraph Graph(TEXT("M_Humpback"));
        auto* Stroke = Graph.Parameter(TEXT("Stroke"));
        auto* Length = Graph.Node<UMaterialExpressionScalarParameter>();
        Length->ParameterName = TEXT("BodyLength");
        auto* Spine = Graph.UV(0);
        auto* Joint = Graph.UV(1);
        auto* Local = Graph.UV(2);
        // Vertex weights drive a damped travelling wave. The flukes pitch
        // about the stock, while the two long fins trail on separate hinges.
        Graph.Output(MP_WorldPositionOffset,TEXT(R"(
            float t = Motion.x;
            float tail = 1.-smoothstep(.0,.48,UV.x);
            float beat = t*.92 + 4.1*UV.x;
            float strength = .24+.76*(1.-smoothstep(10.,15.,t));
            float dz = tail*(.074*sin(beat)+.009*sin(2.*beat))*strength;
            if (abs(Bone.x-2.)<.1) dz += (UV.x-.02)*.32*cos(beat+.35)*strength;
            if (abs(Bone.x-1.)<.1) dz = Bone.y*(.017*sin(t*.65+Side.x*3.-Bone.y)
                +.045*sign(Side.x)*smoothstep(12.,20.,t));
            return float3(0,0,dz*BodyLength);
        )"),{{TEXT("UV"),Spine},{TEXT("Bone"),Joint},{TEXT("Side"),Local},{TEXT("Motion"),Stroke},{TEXT("BodyLength"),Length}});
        auto* Water = Graph.Node<UMaterialExpressionTextureObjectParameter>();
        Water->ParameterName = TEXT("SkyMap");
        Water->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture"));
        Graph.Output(MP_EmissiveColor,TEXT(R"(
            float3 N = normalize(Parameters.TangentToWorld[2]);
            float3 V = normalize(Parameters.CameraVector);
            float facing = saturate(dot(N,V));
            float dorsal = smoothstep(-.4,.95,N.z);
            float rim = pow(1.-facing,3.);
            float t = Motion.x;
            float2 uv = float2(UV.x,Local.y+.66*Local.x);
            float4 spots = Texture2DSample(Grain,GrainSampler,uv*float2(6.,9.))-.5;
            float3 skin = lerp(float3(.003,.035,.065),float3(.025,.185,.217),dorsal);
            if (Bone.x < .5)
            {
                float jaw = smoothstep(.71,.95,UV.x);
                float belly = (1.-smoothstep(-.47,-.12,UV.y-.18*jaw))*smoothstep(.36,.66,UV.x);
                float fold = (UV.y-.21*jaw)*69.+UV.x*5.;
                float pleat = sin(fold)*(1.-smoothstep(.3,2.4,fwidth(fold)));
                skin += float3(.062,.178,.177)*belly*(1.+.23*pleat);
                float lip = UV.y+.07-.30*smoothstep(.78,.97,UV.x);
                skin *= 1.-.55*(1.-smoothstep(.01,.055+fwidth(lip),abs(lip)))*smoothstep(.77,.84,UV.x);
            }
            else if (Bone.x<2.5)
            {
                float edge = smoothstep(.34,.92,Bone.y)+.42*(1.-smoothstep(.02,.43,abs(UV.y)));
                skin += float3(.106,.237,.221)*saturate(edge+spots.a*.62);
            }
            else if (abs(Bone.x-4.)<.1) skin *= .17;
            skin *= 1.+.28*spots.a;
            float2 q = uv*float2(59.,111.)+float2(1.46,-.82)*t*Motion.z;
            q += 1.24*spots.aa;
            float veil = sin(q.x+sin(q.y))+.7*cos(q.y+1.3*sin(q.x*.64))+.35*sin(q.x-q.y);
            skin += float3(.13,.36,.33)*dorsal*exp(-abs(veil)*4.)*(.34+.66*Motion.z);
            skin += float3(.007,.062,.065)*rim;
            // Blend into the corresponding ray on the water dome as the
            // animal recedes. No translucent sorting across overlapping fins.
            float a = atan2(-V.y,-V.x);
            float e = asin(clamp(-V.z,-1.,1.));
            float u = lerp(1.-abs(frac(a/6.2831853+.25)*2.-1.),.5+.5*sin(a),.24);
            float3 water = Texture2DSample(Map,MapSampler,saturate(float2(u,.786-e*1.06))).rgb;
            water = lerp(water*1.16,float3(.12,.68,.81),smoothstep(.55,.86,e));
            return lerp(water,skin,Motion.y*(.83-.13*rim));
        )"),{{TEXT("UV"),Spine},{TEXT("Bone"),Joint},{TEXT("Local"),Local},
            {TEXT("Motion"),Stroke},{TEXT("Map"),Water},{TEXT("Grain"),MapInput(Graph)}});
        return Graph.Finish();
    }
}
