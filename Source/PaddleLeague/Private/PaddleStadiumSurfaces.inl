// Editor-only builders shared by the preview and PaddleMaterials. The textures
// are generated once, then use the engine's regular filtering and mip chain.
namespace
{
    constexpr int32 GrainSize = 512, MaskSize = 1024;
    constexpr double MaskSpan = 12288.;

    // Periodic value noise. Each layer has an integral number of cells per tile.
    double TileNoise(double X, double Y, int32 Period)
    {
        const double U = X*Period, V = Y*Period;
        const int32 I = FMath::FloorToInt(U), J = FMath::FloorToInt(V);
        const double A = FMath::SmoothStep(0.,1.,U-I), B = FMath::SmoothStep(0.,1.,V-J);
        auto Hash = [Period](int32 S, int32 T)
        {
            return PaddleAlpineSky::Hash((S+Period)%Period,(T+Period)%Period);
        };
        return FMath::Lerp(FMath::Lerp(Hash(I,J),Hash(I+1,J),A),FMath::Lerp(Hash(I,J+1),Hash(I+1,J+1),A),B);
    }

    // RG hold the slopes of the same relief used for pigmentation (B).
    // A supplies low-frequency colour and roughness variation.
    void GrainPixels(TArray<FColor>& Pixels)
    {
        TArray<float> Height;
        Height.SetNumUninitialized(GrainSize*GrainSize);
        Pixels.SetNumUninitialized(Height.Num());
        for (int32 Y=0; Y<GrainSize; ++Y)
        for (int32 X=0; X<GrainSize; ++X)
        {
            const double U = double(X)/GrainSize, V = double(Y)/GrainSize;
            const double H = .48*TileNoise(U,V,512)+.34*TileNoise(U,V,217)+.18*TileNoise(U,V,83);
            const double Cloud = .48*TileNoise(U,V,5)+.28*TileNoise(U,V,12)+.16*TileNoise(U,V,29)+.08*TileNoise(U,V,61);
            const int32 Index = Y*GrainSize+X;
            Height[Index] = float(H);
            Pixels[Index] = FColor(0,0,uint8(128+127*H),uint8(128+127*Cloud));
        }
        auto Sample = [&](int32 X, int32 Y)
        {
            return Height[((Y+GrainSize)%GrainSize)*GrainSize+(X+GrainSize)%GrainSize];
        };
        for (int32 Y=0; Y<GrainSize; ++Y)
        for (int32 X=0; X<GrainSize; ++X)
        {
            FColor& P = Pixels[Y*GrainSize+X];
            P.R = uint8(128+63*(Sample(X-1,Y)-Sample(X+1,Y)));
            P.G = uint8(128+63*(Sample(X,Y-1)-Sample(X,Y+1)));
        }
    }

    // A distance field around the visible sockets. One lookup keeps blades
    // out of the rim and gives the underlying pitch a soft contact shadow.
    void PadPixels(TArray<FColor>& Pixels)
    {
        Pixels.Init(FColor::White,MaskSize*MaskSize);
        constexpr double Texel = MaskSpan/MaskSize;
        for (const auto& Spot : PaddleCourtGeometry::BoostPadLayout())
        {
            const double R = PaddleStadium::PadRadius(Spot.bLarge);
            const FVector2D Center = Spot.Position/Texel + FVector2D(MaskSize*.5-.5);
            const int32 N = FMath::CeilToInt((R+72.)/Texel);
            for (int32 Y=int32(Center.Y)-N; Y<=int32(Center.Y)+N; ++Y)
            for (int32 X=int32(Center.X)-N; X<=int32(Center.X)+N; ++X)
            {
                const double D = (FVector2D(X,Y)-Center).Size()*Texel-R;
                const uint8 Value = uint8(FMath::Clamp(.5+D/128.,0.,1.)*255.);
                Pixels[Y*MaskSize+X].R = Value;
            }
        }
        // The green channel covers the larger meadow in world space. Bake
        // diffuse shade beneath the groves instead of casting 810 shadows.
        for (int32 I=0; I<PaddleStadium::TreeCount; ++I)
        {
            const auto Site = PaddleStadium::TreeSite(I,TreeRadius);
            const FVector2D Center = FVector2D(FMath::Cos(Site.X),FMath::Sin(Site.X))*Site.Y/32. + FVector2D(MaskSize*.5-.5);
            for (int32 Y=int32(Center.Y)-9; Y<=int32(Center.Y)+9; ++Y)
            for (int32 X=int32(Center.X)-9; X<=int32(Center.X)+9; ++X)
            {
                const double Shade = FMath::SmoothStep(0.,9.,(FVector2D(X,Y)-Center).Size());
                auto& P = Pixels[Y*MaskSize+X];
                P.G = FMath::Min(P.G,uint8(255*Shade));
            }
        }
    }

    UTexture2D* StadiumMap(bool bPads)
    {
        static TWeakObjectPtr<UTexture2D> Cache[2];
        auto& Entry = Cache[bPads ? 1 : 0];
        if (Entry.IsValid()) return Entry.Get();
        const TCHAR* Name = bPads ? TEXT("T_StadiumSockets") : TEXT("T_StadiumGrain");
        UPackage* Package = bCookingCourts ? CreatePackage(*FPackageName::ObjectPathToPackageName(OutdoorPath(Name))) : GetTransientPackage();
        if (bCookingCourts) Package->FullyLoad();
        auto* Texture = NewObject<UTexture2D>(Package,bCookingCourts ? FName(Name) : NAME_None,
            bCookingCourts ? RF_Public|RF_Standalone : RF_Transient);
        TArray<FColor> Pixels;
        const int32 Size = bPads ? MaskSize : GrainSize;
        if (bPads) PadPixels(Pixels);
        else GrainPixels(Pixels);
        Texture->Source.Init(Size,Size,1,1,TSF_BGRA8,reinterpret_cast<const uint8*>(Pixels.GetData()));
        Texture->SRGB = false;
        Texture->CompressionSettings = TC_Masks;
        Texture->NeverStream = true;
        Texture->MipGenSettings = TMGS_SimpleAverage;
        Texture->UpdateResource();
        Entry = Texture;
        return Texture;
    }

    UMaterialExpression* MapInput(FSampleGraph& Graph, bool bPads=false)
    {
        auto* Map = Graph.Node<UMaterialExpressionTextureObjectParameter>();
        Map->ParameterName = bPads ? TEXT("Sockets") : TEXT("Grain");
        Map->Texture = StadiumMap(bPads);
        Map->SamplerType = SAMPLERTYPE_Masks;
        return Map;
    }

    // The packed result is pigment multiplier, roughness and two slope channels.
    UMaterialExpressionCustom* DetailSample(FSampleGraph& Graph, const TCHAR* Code)
    {
        auto* Sample = Graph.Expression(Code, {{TEXT("Pos"),Graph.Node<UMaterialExpressionWorldPosition>()},
            {TEXT("Grain"),MapInput(Graph)}});
        Sample->OutputType = CMOT_Float4;
        return Sample;
    }

    void Relief(FSampleGraph& Graph, UMaterialExpression* Detail)
    {
        Graph.Material->bTangentSpaceNormal = false;
        Graph.Output(MP_Normal,TEXT(R"(
            float3 n = Parameters.TangentToWorld[2];
            float3 t = abs(n.z)>.96 ? float3(1,0,0) : normalize(float3(-n.y,n.x,0));
            return normalize(n + t*D.z + cross(n,t)*D.w);
        )"), {{TEXT("D"),Detail}});
        auto* Rough = Graph.Expression(TEXT("return D.y;"),{{TEXT("D"),Detail}});
        Rough->OutputType = CMOT_Float1;
        Graph.Material->GetExpressionInputForProperty(MP_Roughness)->Connect(0,Rough);
    }

    UMaterial* FinishSurface(PaddleStadium::EFinish Kind)
    {
        using enum PaddleStadium::EFinish;
        FSampleGraph Graph(FinishName(Kind));
        if (Kind==Lens)
        {
            // Light the charge independently of the shadow crossing the pad.
            // A glass glint and a dark lower hemisphere keep the beacon round.
            Graph.Output(MP_EmissiveColor,TEXT(R"(
                float3 n = normalize(Parameters.TangentToWorld[2]);
                float3 view = normalize(Parameters.CameraVector);
                float glint = pow(saturate(dot(reflect(-view,n),normalize(float3(.45,-.58,.67)))),18.);
                float rim = pow(1.-saturate(dot(n,view)),3.);
                float key = saturate(.48+.52*n.z+.14*n.x-.12*n.y);
                return Tint.rgb*(.43+.75*key)+float3(1.,.75,.41)*(glint*1.6+rim*.27);
            )"),{{TEXT("Tint"),Graph.Parameter(TEXT("Color"))}});
            return Graph.Finish();
        }
        const TCHAR* Code = nullptr;
        switch (Kind)
        {
        case Bank:
            Code = TEXT(R"(
                // Distance along a straight or diagonal wall, plus arc length
                // around the bank. Include horizontal travel at the flat toe.
                float2 p = abs(Pos.xy);
                float diagonal = step(max(p.x-5120.,p.y-4096.),(p.x+p.y-8064.)*.707107);
                float along = lerp(p.x-5120. > p.y-4096. ? Pos.y : Pos.x, (p.x-p.y)*.707107, diagonal);
                float inset = min(min(5120.-p.x,4096.-p.y),(8064.-p.x-p.y)*.707107);
                float h = min(Pos.z,2048.-Pos.z);
                float arc = atan2(max(0.,256.-inset),max(.01,256.-h))*256.;
                float2 uv = float2(along,arc);
                float4 g = Texture2DSample(Grain,GrainSampler,uv/345.)-.5;
                float4 fine = Texture2DSample(Grain,GrainSampler,uv/94.)-.5;
                float width = max(.5,fwidth(along));
                float joint = abs(frac(along/525.+.5)-.5)*525.;
                float seam = (1.-smoothstep(.85,1.3+width,joint))*saturate(2./width);
                float rib = smoothstep(300.,307.,arc)*(1.-smoothstep(382.,391.,arc));
                float edge = 1.-smoothstep(3.,4.+fwidth(arc),abs(arc-360.));
                float trim = 1.-smoothstep(1.,2.+fwidth(arc),abs(arc-321.));
                float panel = 1.+.055*cos(floor(along/525.+.5)*4.);
                float shade = (.72+.33*smoothstep(0.,95.,arc))*(1.-.33*rib);
                float value = shade*panel*(1.+g.a*.23+g.b*.32+fine.b*.53-.54*seam);
                return float4(value+edge*1.65+trim*.51,.60+.18*g.a-.27*edge,g.rg*.26+fine.rg*.45);
            )");
            break;
        case Metal:
        case Rubber:
            Code = Kind==Metal ? TEXT(R"(
                float2 p = float2(Pos.x+Pos.y,Pos.z+Pos.y*.31);
                float4 grain = Texture2DSample(Grain,GrainSampler,p/float2(245.,54.))-.5;
                return float4(1.+grain.b*.43+grain.a*.16,.36+grain.a*.19,grain.rg*.13);
            )") : TEXT(R"(
                float4 g = Texture2DSample(Grain,GrainSampler,Pos.xy/157.)-.5;
                float2 cells = abs(frac(Pos.xy/5.5)-.5);
                float pore = (1.-smoothstep(.13,.25,length(cells)))*saturate(1.-length(fwidth(Pos.xy))*.4);
                return float4(1.+.64*g.b+.23*g.a-.42*pore,.63+g.b*.19,g.rg*.42);
            )");
            break;
        case Timber:
            Code = TEXT(R"(
                float2 p = float2(Pos.x+.33*Pos.y,Pos.z+.15*Pos.y);
                float4 warp = Texture2DSample(Grain,GrainSampler,p/float2(590.,178.))-.5;
                float4 g = Texture2DSample(Grain,GrainSampler,(p+float2(0,warp.a*6.))/float2(390.,43.))-.5;
                return float4(.94+.45*warp.a+.72*g.a+.55*g.b,.55+.23*g.a,g.rg*.18);
            )");
            break;
        case Cloth:
            Code = TEXT(R"(
                float2 cm = FabricUV;
                float4 g = Texture2DSample(Grain,GrainSampler,cm/130.)-.5;
                float2 thread = sin(cm*4.4)*saturate(1.-fwidth(cm));
                float2 edge = min(cm,360.-cm);
                float border = min(edge.x,edge.y);
                float hem = 1.-smoothstep(3.,6.,border);
                float stitch = (1.-smoothstep(.5,1.5,abs(border-5.)))*saturate(2.-fwidth(border));
                return float4(.96+g.b*.20+.055*(thread.x+thread.y)-.2*hem+.18*stitch,.79+g.a*.15,g.rg*.13+thread*.025);
            )");
            break;
        case Meadow:
            Code = TEXT(R"(
                float4 a = Texture2DSample(Grain,GrainSampler,Pos.xy/3900.)-.5;
                float4 b = Texture2DSample(Grain,GrainSampler,Pos.xy/960.)-.5;
                float4 grass = Texture2DSample(Grain,GrainSampler,Pos.xy/float2(265.,412.))-.5;
                float trees = smoothstep(7100.,9200.,length(Pos.xy));
                return float4((1.13+a.a*.97+b.a*.68+grass.a*.32+grass.b*.6)*(1.-trees*.29),
                    .86+.17*b.a,grass.rg*.42);
            )");
            break;
        case Paint:
            Code = TEXT(R"(
                float4 g = Texture2DSample(Grain,GrainSampler,Pos.xy/float2(385.,154.))-.5;
                return float4(.93+.5*g.b+.23*g.a,.72+.15*g.a,g.rg*.32);
            )");
            break;
        default: checkNoEntry(); return nullptr;
        }
        auto* Detail = Kind==Cloth ? Graph.Expression(Code,{{TEXT("FabricUV"),Graph.UV(0)},{TEXT("Grain"),MapInput(Graph)}})
            : DetailSample(Graph,Code);
        Detail->OutputType = CMOT_Float4;
        if (Kind==Meadow)
            Graph.Output(MP_BaseColor,TEXT(R"(
                float shade = Texture2DSample(Roots,RootsSampler,P.xy/32768.+.5).g;
                return max(.05,D.x)*Tint.rgb*(.43+.57*shade)*lerp(float3(.71,.91,1.05),float3(1.23,1.03,.72),saturate(D.x-.36));
            )"),{{TEXT("Tint"),Graph.Parameter(TEXT("Color"))},{TEXT("D"),Detail},
                {TEXT("P"),Graph.Node<UMaterialExpressionWorldPosition>()},{TEXT("Roots"),MapInput(Graph,true)}});
        else Graph.Output(MP_BaseColor,
            TEXT("return max(.06,D.x)*Tint.rgb;"),{{TEXT("Tint"),Graph.Parameter(TEXT("Color"))},{TEXT("D"),Detail}});
        Relief(Graph,Detail);
        if (Kind==Metal) Graph.Constant(MP_Metallic,.62f);
        if (Kind==Bank)
        {
            auto* Metalness = Graph.Expression(TEXT("return saturate((.52-D.y)*3.);"),{{TEXT("D"),Detail}});
            Metalness->OutputType = CMOT_Float1;
            Graph.Material->GetExpressionInputForProperty(MP_Metallic)->Connect(0,Metalness);
        }
        return Graph.Finish(false);
    }
}
