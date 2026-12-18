#include "PaddleCourtStyle.h"
#include "PaddleGoalShow.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PaddleArena.h"
#include "PaddleGraphics.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
#include "PaddleSkins.h"
#include "PaddleReshuffle.h"
#include "PaddleGranite.h"
#include "PaddleVisuals.h"

#include "Engine/Texture2D.h"
#include "PaddleAlpineSky.h"
#include "PaddleStadiumMaterials.h"
#include "PaddleSceneryFinish.h"
#include "Materials/Material.h"
#if WITH_EDITOR
#include "UObject/SavePackage.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#endif

namespace
{
    // The stand, roof and flags share a single set of authored coordinates.
    // Keep the relative size of a bay when the playable touchline changes.
    constexpr double StandScale = APaddleArena::HalfLength / 7680.;
    constexpr double StandCenter = APaddleArena::RecessHalfWidth + 500 * StandScale;
    constexpr double TreeRadius = 11300 * StandScale;
    FVector StandPoint(double Side, double X, double Depth, double Height)
    {
        return FVector(0,Side*StandCenter,0) + FVector(X,Side*Depth,Height)*StandScale;
    }

    FLinearColor SampleColor(int32 R, int32 G, int32 B)
    {
        return FLinearColor::FromSRGBColor(FColor(R,G,B));
    }

    [[maybe_unused]] FString OutdoorPath(const TCHAR* Name)
    {
        return FString::Printf(TEXT("/Game/PaddleLeague/Styles/Outdoor/%s.%s"), Name, Name);
    }

#if WITH_EDITOR
    // Normally transient. The packaging commandlet builds the same graphs in named packages.
    bool bCookingCourts = false;
    template<UMaterial* (*Build)()>
    UMaterial* PreviewSurface()
    {
        // Keep compiled graphs while the editor is switching between courts. Allow GC to reclaim unused graphs.
        static TWeakObjectPtr<UMaterial> Surface;
        if (!Surface.IsValid()) Surface = Build();
        return Surface.Get();
    }
    struct FSampleGraph
    {
        UMaterial* Material;
        explicit FSampleGraph(const TCHAR* Name)
        {
            if (bCookingCourts)
            {
                const FString Path = FPackageName::ObjectPathToPackageName(OutdoorPath(Name));
                UPackage* Package = CreatePackage(*Path);
                Package->FullyLoad();
                Material = NewObject<UMaterial>(Package, Name, RF_Public | RF_Standalone);
            }
            else Material = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
        }

        template<typename T> T* Node()
        {
            T* Expression = NewObject<T>(Material);
            Material->GetExpressionCollection().AddExpression(Expression);
            return Expression;
        }

        UMaterialExpression* UV(int32 Channel)
        {
            auto* TextureCoordinate = Node<UMaterialExpressionTextureCoordinate>();
            TextureCoordinate->CoordinateIndex = Channel;
            return TextureCoordinate;
        }

        UMaterialExpression* Parameter(FName Name)
        {
            auto* Param = Node<UMaterialExpressionVectorParameter>();
            Param->ParameterName = Name;
            Param->DefaultValue = FLinearColor::White;
            return Param;
        }

        void Constant(EMaterialProperty Property, float Value)
        {
            auto* Scalar = Node<UMaterialExpressionConstant>();
            Scalar->R = Value;
            Material->GetExpressionInputForProperty(Property)->Connect(0, Scalar);
        }

        UMaterialExpressionCustom* Expression(const TCHAR* Code,
            std::initializer_list<TPair<FName, UMaterialExpression*>> Inputs)
        {
            auto* Shader = Node<UMaterialExpressionCustom>();
            Shader->Code = Code;
            Shader->OutputType = CMOT_Float3;
            Shader->Inputs.Reset();
            for (const auto& Pair : Inputs)
            {
                auto& Pin = Shader->Inputs.AddDefaulted_GetRef();
                Pin.InputName = Pair.Key;
                Pin.Input.Connect(0, Pair.Value);
            }
            return Shader;
        }

        void Output(EMaterialProperty Property, const TCHAR* Code,
            std::initializer_list<TPair<FName, UMaterialExpression*>> Inputs)
        {
            Material->GetExpressionInputForProperty(Property)->Connect(0, Expression(Code, Inputs));
        }

        UMaterial* Finish(bool bUnlit = true)
        {
            if (bUnlit) Material->SetShadingModel(MSM_Unlit);
            Material->PostEditChange();
            if (!bCookingCourts && FApp::CanEverRender()) Material->EnsureIsComplete();
            return Material;
        }
    };

    UMaterial* CelSurface()
    {
        FSampleGraph Graph(TEXT("M_DuskPaint"));
        // Match UVs 2..5 carry RGB, roughness, metallic, emission and team mask.
        // Leave inlays and lamps independent of lighting so the last touch is still readable.
        Graph.Output(MP_EmissiveColor, TEXT(R"(
            float3 baseRGB = float3(RedGreen, BlueRough.x) + TeamTint.rgb * PaintMask.x;
            float key = dot(UnitNormal, normalize(float3(.47,-.82,.33)));
            float3 shade = key > .55 ? float3(1.62,1.31,1.08) :
                (key > -.08 ? float3(.95,.92,1.09) : float3(.55,.57,.81));
            float glint = step(.87,key) * MetalGlow.x * (1.-BlueRough.y);
            return baseRGB * (shade + MetalGlow.y) + float3(.53,.36,.19)*glint;
        )"), {{TEXT("RedGreen"),Graph.UV(2)}, {TEXT("BlueRough"),Graph.UV(3)},
            {TEXT("MetalGlow"),Graph.UV(4)}, {TEXT("PaintMask"),Graph.UV(5)},
            {TEXT("TeamTint"),Graph.Parameter(TEXT("Color"))}, {TEXT("UnitNormal"),Graph.Node<UMaterialExpressionPixelNormalWS>()}});
        return Graph.Finish();
    }

    UMaterial* InkSurface()
    {
        FSampleGraph Graph(TEXT("M_Ink"));
        Graph.Output(MP_WorldPositionOffset, TEXT("return ShellNormal * 1.25;"),
            {{TEXT("ShellNormal"), Graph.Node<UMaterialExpressionVertexNormalWS>()}});
        Graph.Output(MP_EmissiveColor, TEXT("return InkColor.rgb;"), {{TEXT("InkColor"),Graph.Parameter(TEXT("Color"))}});
        return Graph.Finish();
    }
#endif
}

namespace
{
    const TCHAR* FinishName(PaddleStadium::EFinish Kind)
    {
        static constexpr const TCHAR* Names[] = { TEXT("M_StadiumBank"), TEXT("M_StadiumMetal"),
            TEXT("M_StadiumRubber"), TEXT("M_StadiumTimber"), TEXT("M_StadiumCloth"),
            TEXT("M_StadiumMeadow"), TEXT("M_StadiumPaint"), TEXT("M_StadiumLens") };
        static_assert(UE_ARRAY_COUNT(Names)==int32(PaddleStadium::EFinish::Count));
        return Names[int32(Kind)];
    }
}

#if WITH_EDITOR
#include "PaddleStadiumSurfaces.inl"
#include "PaddleScenerySurfaces.inl"
#include "PaddleClubSurfaces.inl"
#endif

UMaterialInterface* PaddleStadium::Material(EFinish Finish)
{
    static TWeakObjectPtr<UMaterialInterface> Surfaces[int32(EFinish::Count)];
    auto& Entry = Surfaces[int32(Finish)];
    if (!Entry.IsValid())
    {
#if WITH_EDITOR
        Entry = FinishSurface(Finish);
#else
        Entry = LoadObject<UMaterial>(nullptr,*OutdoorPath(FinishName(Finish)));
#endif
    }
    return Entry.Get();
}

UMaterialInterface* PaddleScenery::ClubGlassMaterial()
{
#if WITH_EDITOR
    return PreviewSurface<ClubGlassSurface>();
#else
    return LoadObject<UMaterial>(nullptr,*OutdoorPath(TEXT("M_ClubGlass")));
#endif
}

UMaterialInterface* PaddleScenery::ClubBankMaterial()
{
#if WITH_EDITOR
    return PreviewSurface<ClubBankSurface>();
#else
    return LoadObject<UMaterial>(nullptr,*OutdoorPath(TEXT("M_ClubBank")));
#endif
}

UMaterialInterface* PaddleScenery::MotorNetMaterial()
{
#if WITH_EDITOR
    return PreviewSurface<MotorNetSurface>();
#else
    return LoadObject<UMaterial>(nullptr,*OutdoorPath(TEXT("M_MotorNet")));
#endif
}

UMaterialInterface* PaddleScenery::WhaleMaterial()
{
#if WITH_EDITOR
    return PreviewSurface<HumpbackSurface>();
#else
    return LoadObject<UMaterial>(nullptr,*OutdoorPath(TEXT("M_Humpback")));
#endif
}

UProceduralMeshComponent* PaddleScenery::Add(AActor& Owner, const PaddleVisuals::FMesh& Mesh,
    UMaterialInterface* Base, FLinearColor Color, EFinish Finish, PaddleVisuals::EMeshRole Role)
{
    if (Finish==EFinish::Plain) return PaddleVisuals::AddMesh(Owner,Mesh,Base,Color,Role);
#if WITH_EDITOR
    auto* Surface = PreviewSurface<ScenerySurface>();
#else
    static TWeakObjectPtr<UMaterial> Cached;
    if (!Cached.IsValid()) Cached = LoadObject<UMaterial>(nullptr,*OutdoorPath(TEXT("M_Scenery")));
    auto* Surface = Cached.Get();
    // Classic is also the fallback when the packaged materials are missing.
    if (!Surface) return PaddleVisuals::AddMesh(Owner,Mesh,Base,Color,Role);
#endif
    auto* Part = PaddleVisuals::AddMesh(Owner,Mesh,Surface,Color,Role);
    auto* Instance = CastChecked<UMaterialInstanceDynamic>(Part->GetMaterial(0));
    Instance->SetVectorParameterValue(TEXT("Profile"),FLinearColor(float(Finish),Mesh.UV0.Num()==Mesh.Vertices.Num()?1.f:0.f,0.f));
    return Part;
}

void APaddleOutdoorSample::BuildLighting()
{
    const bool Dusk = IsDusk();
    const bool Stadium = GetStyle() == EPaddleVisualStyle::Stadium;
    Palette.Turf = Dusk ? SampleColor(22,107,94) : SampleColor(59,115,62);
    Palette.TurfLight = Dusk ? SampleColor(41,143,108) : SampleColor(74,129,66);
    Palette.Bank = Dusk ? SampleColor(47,54,93) : SampleColor(63,77,87);
    Palette.Apron = Palette.Bank;
    Palette.Post = Palette.Strand = Palette.LidRail = Dusk ? SampleColor(34,39,76) : Stadium ? SampleColor(61,74,81) : SampleColor(74,83,86);
    Palette.Mint = SampleColor(54,151,255);
    Palette.Copper = SampleColor(255,123,30);
    if (IsCoast())
    {
        Palette.Turf = SampleColor(90,112,45);
        Palette.TurfLight = SampleColor(112,132,57);
        Palette.Bank = SampleColor(155,154,143);
        Palette.Apron = SampleColor(120,126,69);
        Palette.Strand = SampleColor(134,148,150);
    }

    if (IsScenic())
    {
        auto Finish = [&](FColor Turf, FColor Bank, FColor Apron, FColor Post, FColor Rail)
        {
            Palette.Turf = FLinearColor::FromSRGBColor(Turf);
            Palette.Bank = FLinearColor::FromSRGBColor(Bank);
            Palette.Apron = FLinearColor::FromSRGBColor(Apron);
            Palette.Post = FLinearColor::FromSRGBColor(Post);
            Palette.Rail = FLinearColor::FromSRGBColor(Rail);
        };
        switch (GetStyle())
        {
        case EPaddleVisualStyle::Cove:
            Finish({86,125,108}, {214,191,163}, {181,152,125}, {62,85,91}, {59,134,181}); break;
        case EPaddleVisualStyle::Glasshouse:
            Finish({181,112,72}, {29,88,72}, {104,124,91}, {55,94,81}, {112,164,119}); break;
        case EPaddleVisualStyle::PocketLeague:
            Finish({104,118,63}, {197,135,81}, {113,64,43}, {88,63,54}, {179,127,69}); break;
        case EPaddleVisualStyle::Soundcheck:
            Finish({74,68,71}, {89,61,51}, {70,48,42}, {37,35,43}, {196,129,73}); break;
        case EPaddleVisualStyle::BlueHour:
            Finish({75,101,108}, {161,164,151}, {65,86,87}, {41,82,94}, {152,196,196}); break;
        case EPaddleVisualStyle::Kiln:
            Finish({148,84,66}, {222,178,134}, {193,142,107}, {93,64,69}, {199,127,82}); break;
        case EPaddleVisualStyle::PaperValley:
            Finish({87,128,121}, {231,211,167}, {174,157,93}, {118,92,67}, {201,156,83}); break;
        case EPaddleVisualStyle::NightMail:
            Finish({40,78,75}, {118,78,58}, {98,68,47}, {51,57,65}, {161,111,63}); break;
        case EPaddleVisualStyle::Totality:
            Finish({116,85,112}, {186,146,132}, {165,109,91}, {67,54,75}, {175,124,111}); break;
        default: checkNoEntry();
        }
        Palette.LidRail = Palette.Post;
        Palette.Strand = SampleColor(122,131,128);
        Palette.LineGlow = 1.65f;
        Palette.TurfLight = Palette.Turf;
    }

    auto Attach = [this](USceneComponent* Part)
    {
        AddInstanceComponent(Part);
        Part->SetupAttachment(GetRootComponent());
        Part->SetMobility(EComponentMobility::Movable);
    };
    using E = EPaddleVisualStyle;
    const bool Hall = GetStyle() == E::NightMail || GetStyle() == E::Soundcheck;
    const bool Sea = GetStyle() == E::BlueHour;
    const bool Eclipse = GetStyle() == E::Totality;
    auto* Sun = NewObject<UDirectionalLightComponent>(this, TEXT("Sun"));
    Attach(Sun);
    Sun->SetForwardShadingPriority(1);
    Sun->SetRelativeRotation(FRotator(Stadium ? -25. : -19.,120,0));
    Sun->SetLightColor(Dusk ? SampleColor(255,174,124) : Stadium ? SampleColor(255,224,182) : SampleColor(255,216,163));
    Sun->SetIntensity(Dusk ? 5.f : Stadium ? 6.35f : 7.1f);
    if (!Dusk)
    {
        // Keep the low sun aligned with the painted sky. Broaden highlights
        // on the car and soften the ends of the long late-afternoon shadows.
        Sun->SetLightSourceAngle(Stadium ? 2.15f : 1.35f);
        Sun->SetLightSourceSoftAngle(Stadium ? 3.2f : 2.5f);
        Sun->SetShadowBias(.35f);
    }
    if (IsScenic())
    {
        const bool Desk = GetStyle() == EPaddleVisualStyle::PocketLeague;
        Sun->SetRelativeRotation(Desk ? FRotator(-56,-46,0) : IsIndoor() ? FRotator(-36,68,0) : FRotator(-18,-156,0));
        Sun->SetLightColor(Desk ? SampleColor(255,199,147) : IsIndoor() ? SampleColor(255,238,199) : SampleColor(255,191,134));
        Sun->SetIntensity(Desk ? 3.6f : IsIndoor() ? 5.5f : 6.4f);
        Sun->SetLightSourceAngle(Desk ? 9.f : GetStyle()==E::Glasshouse ? 5.f : 2.5f);
        Sun->SetSpecularScale(.28f);
        if (Hall || Sea)
        {
            Sun->SetRelativeRotation(FRotator(-64,126,0));
            Sun->SetLightColor(Sea ? SampleColor(224,238,255) : SampleColor(255,209,162));
            Sun->SetIntensity(Sea ? 3.75f : 4.15f);
            Sun->SetLightSourceAngle(8.f);
        }
        else if (Eclipse || GetStyle() == E::Kiln)
        {
            Sun->SetLightColor(SampleColor(255,171,143));
            Sun->SetIntensity(Eclipse ? 4.65f : 5.3f);
            if (Eclipse) Sun->SetRelativeRotation(FRotator(-27,-156,0));
        }
    }
    Sun->SetCastShadows(true);
    Sun->RegisterComponent();

    auto* Fill = NewObject<USkyLightComponent>(this);
    Attach(Fill);
    Fill->SetIntensity(Hall || Sea || Eclipse || GetStyle() == E::PocketLeague ? .75f : Dusk ? 1.1f : Stadium ? 1.68f : 1.42f);
    Fill->SetLightColor(SampleColor(223,235,255));
    Fill->RegisterComponent();

    // Soft reflected light from the opposite touchline preserves body detail in the goal shadows.
    auto* Bounce = NewObject<UDirectionalLightComponent>(this, TEXT("Bounce"));
    Attach(Bounce);
    Bounce->SetAtmosphereSunLight(false);
    Bounce->SetRelativeRotation(Dusk ? FRotator(-27,-60,0) : FRotator(Stadium ? -26 : -20,-38,0));
    Bounce->SetLightColor(SampleColor(202,225,255));
    Bounce->SetIntensity(GetStyle() == EPaddleVisualStyle::PocketLeague ? 1.22f : Dusk ? .82f : Stadium ? 1.9f : 1.65f);
    Bounce->SetCastShadows(false);
    Bounce->SetSpecularScale(Dusk ? .15f : .06f);
    if (Sea || Hall || Eclipse)
    {
        Bounce->SetLightColor(Sea ? SampleColor(196,227,255) : SampleColor(177,192,255));
        Bounce->SetIntensity(Hall ? 2.1f : Eclipse ? 2.35f : 1.6f);
    }
    if (GetStyle() == EPaddleVisualStyle::PocketLeague)
        Bounce->SetRelativeRotation(FRotator(-27,144,0));
    Bounce->RegisterComponent();

    // Diffuse, local pools of light. Avoid secondary shadows across the ball.
    auto Accent = [&](FVector P, float Radius, float Power, FLinearColor Color)
    {
        auto* Light = NewObject<UPointLightComponent>(this);
        Attach(Light);
        Light->SetRelativeLocation(P);
        Light->SetUseInverseSquaredFalloff(false);
        Light->SetLightFalloffExponent(3.f);
        Light->SetAttenuationRadius(Radius);
        Light->SetIntensity(Power);
        Light->SetLightColor(Color);
        Light->SetCastShadows(false);
        Light->SetSpecularScale(.07f);
        Light->RegisterComponent();
    };
    if (Hall)
    {
        for (double D : {-1.,1.})
        {
            Accent({250*D,3870*D,2260},6920,9.f,SampleColor(255,192,119));
            Accent({5470*D,-3230*D,2170},6680,7.8f,SampleColor(255,197,135));
        }
    }
    else if (Sea || Eclipse || GetStyle() == E::Kiln)
    {
        if (Eclipse)
        {
            Accent({6900,-6600,2500},8110,6.8f,SampleColor(255,169,112));
            Accent({-3480,-6450,2740},6000,6.f,SampleColor(255,186,121));
            Accent({-4510,3800,1580},5690,3.8f,SampleColor(255,179,93));
        }
        Accent({5100,5100,1240},4100,5.f,SampleColor(255,187,94));
        Accent({-1340,-5400,1210},4900,4.3f,SampleColor(255,179,93));
    }
    else if (GetStyle() == EPaddleVisualStyle::PocketLeague)
    {
        Accent({3300,-5980,2580},5300,3.2f,SampleColor(255,196,111));
        Accent({3130,3200,2540},8050,3.8f,SampleColor(255,207,152));
        Accent({-4200,0,2250},9040,3.1f,SampleColor(248,215,181));
    }
    else if (GetStyle() == EPaddleVisualStyle::Cove)
    {
        Accent({2970,-4850,950},4070,2.7f,SampleColor(255,184,99));
        Accent({4460,4450,1240},4280,2.7f,SampleColor(255,184,99));
    }
}

namespace
{
#if WITH_EDITOR
    UMaterial* SkySurface()
    {
        FSampleGraph Graph(TEXT("M_AlpineSky"));
        Graph.Material->bIsSky = true;
        Graph.Material->TwoSided = true;
        const auto Map = [&Graph](FName Name)
        {
            auto* Texture = Graph.Node<UMaterialExpressionTextureObjectParameter>();
            Texture->ParameterName = Name;
            Texture->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture"));
            return Texture;
        };
        Graph.Output(MP_EmissiveColor, TEXT(R"(
            float4 land = Texture2DSample(Horizon, HorizonSampler, SkyUV);
            float2 uv = SkyUV - float2(Clock * Drift.x, 0.);
            float4 bank = Texture2DSample(Clouds, CloudsSampler, uv);
            float3 sky = lerp(land.rgb, bank.rgb, land.a * bank.a) * 1.28;
            // Keep the curtains behind the painted ridges and clouds. Use
            // integer harmonics so the folds meet across the east meridian.
            if (Curtain.x > 0. && land.a > 0.)
            {
                float a = SkyUV.x * 6.2831853;
                float t = Curtain.y;
                float h = 1.5707963 - SkyUV.y * 1.8325957;
                float x = sin(a*5.+t*3.) + .42*sin(a*12.-t*4.) + .23*sin(a*23.+t);
                float y = h - .18 - .057*x - .07*t;
                float rays = .78 + .14*sin(214.*a+x*12.) + .08*sin(731.*a+x*47.);
                float veil = smoothstep(-.03,.024,y)*exp(-6.*abs(y))*rays;
                float3 high = Curtain.z > 0. ? float3(.19,.28,1.4) : float3(1.3,.24,.08);
                float3 tint = lerp(float3(.025,1.12,.64),high,smoothstep(.01,.27,y));
                float intensity = Curtain.x * veil * land.a * (1.-.7*bank.a) * (1.-smoothstep(.72,1.1,h));
                // Keep the green edge distinct against the warm sunset.
                sky = lerp(sky,sky*.23+tint,saturate(intensity));
            }
            return sky;
        )"), {{TEXT("Horizon"), Map(TEXT("SkyMap"))}, {TEXT("Clouds"), Map(TEXT("CloudMap"))},
            {TEXT("SkyUV"), Graph.UV(0)}, {TEXT("Clock"), Graph.Node<UMaterialExpressionTime>()},
            {TEXT("Curtain"), Graph.Parameter(TEXT("Aurora"))},
            {TEXT("Drift"), Graph.Parameter(TEXT("Drift"))}});
        return Graph.Finish();
    }

    UMaterial* CoastSurface()
    {
        FSampleGraph Graph(TEXT("M_BreakwaterSky"));
        Graph.Material->bIsSky = true;
        Graph.Material->TwoSided = true;
        auto* Map = Graph.Node<UMaterialExpressionTextureObjectParameter>();
        Map->ParameterName = TEXT("SkyMap");
        Map->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture"));
        // The coastal painting spans half a turn. Mirror it over the inland hills.
        // Lift the horizon just above the banks. Fade to a common colour at the poles.
        Graph.Output(MP_EmissiveColor, TEXT(R"(
            float elevation = 1.5707963 - SkyUV.y * 3.14159265;
            float depth = .097 - elevation;
            float sea = .675 + min(depth,0.) * 1.65 + .319 * (1.-exp(-3.2*max(depth,0.)));
            float t = Clock * Drift.x;
            float u = SkyUV.x + .25 - t * smoothstep(.16, .45, elevation);
            float x = 1. - abs(frac(u)*2. - 1.);
            float wave = sin(89.*x + 163.*sea + 1710.*t) * sin(74.*sea - 920.*t);
            sea += .0028 * wave * smoothstep(.70,.86,sea) * saturate(Drift.x*3000.);
            float2 uv = clamp(float2(x,sea),.002,.998);
            float3 rgb = Texture2DSample(Horizon,HorizonSampler,uv).rgb;
            rgb = lerp(rgb,float3(.065,.24,.53),smoothstep(.38,.54,elevation));
            // Project the closer whitecaps onto sea level so they keep their
            // scale when looking down from a wall or the ceiling.
            if (elevation < -.018)
            {
                float a = SkyUV.x * 6.2831853;
                float2 waterXY = Eye.xy + float2(cos(a),sin(a))*(Eye.z + 650.)/tan(-elevation);
                float2 p = waterXY.yx * float2(.000018,.000086) + float2(t*.48,t*3.);
                p.y += .035*sin(p.x*53. + t*810.);
                float2 tile = 1. - abs(frac(p)*2. - 1.);
                float2 nearUV = float2(.04+.92*tile.x, .716+.164*tile.y);
                float3 water = Texture2DSample(Horizon,HorizonSampler,nearUV).rgb;
                float3 teal = float3(.025,.12,.15);
                rgb = lerp(rgb,lerp(teal,water,.60),smoothstep(.018,.09,-elevation));
            }
            return rgb*1.52;
        )"), {{TEXT("Horizon"), Map}, {TEXT("SkyUV"), Graph.UV(0)},
            {TEXT("Eye"), Graph.Node<UMaterialExpressionCameraPositionWS>()},
            {TEXT("Clock"), Graph.Node<UMaterialExpressionTime>()}, {TEXT("Drift"), Graph.Parameter(TEXT("Drift"))}});
        return Graph.Finish();
    }

    UMaterial* GraniteSurface()
    {
        FSampleGraph Graph(TEXT("M_AlpineGranite"));
        Graph.Output(MP_BaseColor, PaddleReshuffle::GraniteShader,
            {{TEXT("StoneXY"), Graph.UV(0)}, {TEXT("StoneZSeed"), Graph.UV(1)}, {TEXT("Blaze"), Graph.UV(2)}});
        // The pale turf stripes sit 1 cm above the physics floor. Clear them
        // at the shallow ramp lips without adding a step to the collision mesh.
        Graph.Output(MP_WorldPositionOffset, TEXT("return float3(0.,0.,1.1*saturate(1.-StoneZSeed.x/16.));"),
            {{TEXT("StoneZSeed"), Graph.UV(1)}});
        Graph.Constant(MP_Roughness, .89f);
        return Graph.Finish(false);
    }

    // The local architecture is geometry. These three distant views share a
    // mirrored panorama, with a different elevation range and motion for each.
    UMaterial* VenueSurface()
    {
        FSampleGraph Graph(TEXT("M_VenueSky"));
        Graph.Material->bIsSky = true;
        Graph.Material->TwoSided = true;
        auto* Map = Graph.Node<UMaterialExpressionTextureObjectParameter>();
        Map->ParameterName = TEXT("SkyMap");
        Map->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture"));
        Graph.Output(MP_EmissiveColor, TEXT(R"(
            float e = (0.5 - SkyUV.y) * 3.14159265;
            float t = Clock * Drift.x;
            float u = 1. - abs(frac(SkyUV.x + .25)*2. - 1.);
            if (Drift.y < 1.5)
            {
                // Cove. Keep the sail and the distant headlands still.
                u = lerp(u,.5-.5*cos(3.14159265*u),.58);
                float v = .563 - (e - .092) * 1.17;
                float waves = sin(313.*v+112.*u+550.*t) * sin(38.*u-720.*t);
                v += waves * .003 * smoothstep(.625,.76,v) * saturate(Drift.x*3000.);
                float2 uv = clamp(float2(u,v),.002,.998);
                float3 c = Texture2DSample(Horizon,HorizonSampler,uv).rgb;
                c = lerp(c,float3(.08,.14,.42),smoothstep(.42,.78,e));
                c = lerp(c,float3(.035,.105,.23),smoothstep(.81,1.04,v));
                // No second sunset on the village side.
                float inland = smoothstep(.0,.62,-cos(SkyUV.x*6.2831853));
                c = lerp(c, lerp(float3(.79,.42,.4),float3(.08,.14,.42),smoothstep(.06,.68,e)),inland);
                if (e < -.08)
                {
                    float a = SkyUV.x * 6.2831853;
                    float2 xy = Eye.xy + float2(cos(a),sin(a))*(Eye.z + 540.)/tan(-e);
                    float2 tile = xy.yx*float2(.000056,.00024) + t*float2(.2,1.9);
                    tile.y += sin(tile.x*17.+t*120.)*.011;
                    float2 waterUV = float2(.018,.689) + float2(.375,.29)*(1.-abs(frac(tile)*2.-1.));
                    float3 water = Texture2DSample(Horizon,HorizonSampler,waterUV).rgb;
                    float3 bay = lerp(float3(.042,.136,.224),water,.29);
                    c = lerp(c,bay,smoothstep(.08,.31,-e));
                }
                return c*1.48;
            }
            if (Drift.y < 2.5)
            {
                float2 uv = float2(u, clamp(.88-e*1.02,.002,.998));
                float3 c = Texture2DSample(Horizon,HorizonSampler,uv).rgb;
                return lerp(c,float3(.52,.75,.91),smoothstep(.57,1.08,e))*1.36;
            }
            if (Drift.y > 3.5)
            {
                // The water plate is empty. The whale is a separate world-space mesh.
                float a = SkyUV.x * 6.2831853;
                float v = .785-e*1.14;
                if (Drift.y < 4.5) v = .94-e*.87; // Soundcheck
                else if (Drift.y < 5.5)
                {
                    v = .786-e*1.06;
                    u = lerp(u,.5+.5*sin(a),.24);
                    v += sin(u*23.+t*58.)*.0025*saturate(Drift.x*2300.);
                    float3 sea = Texture2DSample(Horizon,HorizonSampler,clamp(float2(u,v),.002,.998)).rgb;
                    return lerp(sea*1.16,float3(.12,.68,.81),smoothstep(.55,.86,e));
                }
                else if (Drift.y < 6.5) v = .762-e*1.24; // Kiln
                else if (Drift.y < 7.5) v = .82-e*1.18; // Paper Valley
                else if (Drift.y < 8.5) v = .805-e*1.16; // Night Mail
                else v = .786-e*1.68;
                float3 paint = Texture2DSample(Horizon,HorizonSampler,clamp(float2(u,v),.002,.998)).rgb;
                float3 sky = Texture2DSample(Horizon,HorizonSampler,float2(.5,.006)).rgb;
                paint = lerp(paint,sky,smoothstep(.07,.37,-v));
                float3 ground = Texture2DSample(Horizon,HorizonSampler,float2(.5,.986)).rgb;
                paint = lerp(paint,ground*.67,smoothstep(.95,1.12,v));
                if (Drift.y < 8.5)
                {
                    if (Drift.y > 7.5)
                    {
                        // Only the two long walls frost over. Intersect the actual
                        // casements so the edge stays on the steel as the car moves.
                        float3 dir = -Parameters.CameraVector;
                        float3 hit = Eye + dir*((7500.-sign(dir.y)*Eye.y)/max(abs(dir.y),.0001));
                        float2 pane = abs(frac(hit.xz/float2(400.,800.)+.5)-.5);
                        float fleck = sin(dot(hit.xz,float2(.041,.135)))+sin(dot(hit.xz,float2(.113,.079)));
                        float frost = 1.-smoothstep(.012,.14+.024*fleck,min(pane.x,pane.y*2.));
                        float mask = step(abs(hit.x),8950.)*step(1390.,hit.z)*step(hit.z,7400.);
                        paint = lerp(paint,float3(.41,.66,.85),frost*mask*.18);
                    }
                    return paint*1.33;
                }
                // The eclipse sits above the mesas, to the right of the orange goal.
                float2 q = float2(atan2(sin(a-.493),cos(a-.493))*cos(.322),e-.322);
                float r = length(q);
                float ray = sin(17.*atan2(q.y,q.x)+r*16.);
                float halo = exp(-max(0.,r-.049)*(43.+ray*8.));
                float ring = 3.4*exp(-abs(r-.049)*450.);
                float3 corona = float3(1.,.84,.77)*(halo*.86+ring);
                // The disk stays eclipsed as the corona throws off a fading front.
                if (Flare.x>0. && r<.52)
                {
                    float theta = atan2(q.y,q.x);
                    float d = max(0.,r-.049);
                    float curl = theta+Flare.y*.38+sin(11.*theta-17.*d)*.054;
                    float jets = pow(saturate(.51+.32*sin(13.*curl)+.27*sin(23.*curl+4.*Flare.y)),3.);
                    float strands = .66+.34*sin(73.*curl+15.*d);
                    float plume = exp(-d*(25.-17.*jets))*strands*(1.-smoothstep(.24,.45,d));
                    float front = exp(-abs(d-.29*Flare.y-.005*sin(6.*theta))*155.)*(1.-smoothstep(.18,.95,Flare.y));
                    float3 fire = Flare.z>0. ? float3(.19,.62,1.8) : float3(1.9,.47,.09);
                    corona += Flare.x*(fire*(plume*(1.+3.*jets)+.45*front)+float3(2.,1.4,.85)*exp(-d*68.));
                }
                return lerp(float3(.003,.004,.014),paint*1.15+corona,smoothstep(.045,.049,r));
            }
            // Pocket League. Falling drops refract the apartment lights.
            float2 uv = float2(u, .71-e*1.05);
            float lane = floor(u*168.);
            float rate = frac(lane*.61803);
            float y = frac(uv.y*.84 + rate*13. - t*(14.+rate*35.));
            float d = length(float2(frac(u*168.)-.5,(y-.5)*18.));
            float drop = (1.-smoothstep(.025,.16,d))*saturate(Drift.x*2300.);
            uv.y += drop*.023;
            float3 c = Texture2DSample(Horizon,HorizonSampler,clamp(uv,.002,.998)).rgb;
            float fade = max(smoothstep(.49,.74,e),smoothstep(.19,.42,-e));
            return lerp(c*1.85+drop*float3(.07,.12,.17),float3(.012,.019,.036),fade);
        )"), {{TEXT("Horizon"), Map}, {TEXT("SkyUV"), Graph.UV(0)},
            {TEXT("Flare"),Graph.Parameter(TEXT("SolarPulse"))},
            {TEXT("Eye"), Graph.Node<UMaterialExpressionCameraPositionWS>()},
            {TEXT("Clock"), Graph.Node<UMaterialExpressionTime>()}, {TEXT("Drift"), Graph.Parameter(TEXT("Drift"))}});
        return Graph.Finish();
    }

    UMaterial* HazeSurface()
    {
        FSampleGraph Graph(TEXT("M_LampHaze"));
        Graph.Material->TwoSided = true;
        Graph.Material->BlendMode = BLEND_Additive;
        Graph.Output(MP_EmissiveColor, TEXT(R"(
            float x = Cone.x / (.54 + .46 * Cone.y);
            float edge = saturate(1. - x*x);
            float falloff = smoothstep(0., .08, Cone.y) * pow(saturate(1. - Cone.y), 2.);
            float power = saturate(Lamps.x * 1.65 - Bay.x * .1);
            return float3(1., .64, .31) * power * Lamps.y * falloff * edge * edge;
        )"), {{TEXT("Cone"), Graph.UV(0)}, {TEXT("Bay"), Graph.UV(1)},
            {TEXT("Lamps"), Graph.Parameter(TEXT("Lamps"))}});
        return Graph.Finish();
    }
#endif
}

UMaterialInterface* PaddleReshuffle::GraniteMaterial()
{
#if WITH_EDITOR
    return FApp::CanEverRender() ? PreviewSurface<GraniteSurface>() : nullptr;
#else
    return LoadObject<UMaterial>(nullptr, *OutdoorPath(TEXT("M_AlpineGranite")));
#endif
}

const TCHAR* APaddleOutdoorSample::SkyAsset() const
{
    return IsScenic() ? TEXT("M_VenueSky") : IsCoast() ? TEXT("M_BreakwaterSky") : TEXT("M_AlpineSky");
}

void APaddleOutdoorSample::BuildSky()
{
    using namespace PaddleAlpineSky;
    // Keep only weak references outside the active material so unused maps can be reclaimed.
    static TWeakObjectPtr<UTexture2D> Maps[2], Clouds[2];
    const int32 Index = IsDusk() ? 1 : 0;
    auto MakeMap = [](int32 W, int32 H, const std::vector<Pixel>& Pixels)
    {
        auto* Texture = UTexture2D::CreateTransient(W, H, PF_R8G8B8A8, NAME_None,
            TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Pixels.data()), Pixels.size()*sizeof(Pixel)));
        Texture->SRGB = true;
        Texture->AddressX = TA_Wrap;
        Texture->AddressY = TA_Clamp;
        Texture->UpdateResource();
        return Texture;
    };
    const bool bPanorama = IsCoast() || IsScenic();
    if (!bPanorama)
    {
        if (!Maps[Index].IsValid()) Maps[Index] = MakeMap(Width, Height, Paint(IsDusk()));
        if (!Clouds[Index].IsValid()) Clouds[Index] = MakeMap(CloudWidth, CloudHeight, PaintClouds(IsDusk()));
    }
#if WITH_EDITOR
    auto* SkyMaterial = IsScenic() ? PreviewSurface<VenueSurface>() : IsCoast() ? PreviewSurface<CoastSurface>() : PreviewSurface<SkySurface>();
#else
    auto* SkyMaterial = LoadObject<UMaterial>(nullptr,*OutdoorPath(SkyAsset()));
#endif

    // Indexed sphere with a duplicated meridian for wrapping. Close the underside for sky reflections.
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UV;
    TArray<int32> Indices;
    constexpr int32 Columns = 192, Rows = 96;
    for (int32 J=0; J<=Rows; ++J)
    {
        const double V = double(J)/Rows;
        const double Angle = Tau*(.25-.5*V);
        for (int32 I=0; I<=Columns; ++I)
        {
            const double U = double(I)/Columns;
            const FVector Ray(FMath::Cos(Angle)*FMath::Cos(U*Tau), FMath::Cos(Angle)*FMath::Sin(U*Tau), FMath::Sin(Angle));
            Vertices.Add(Ray * 1200000.);
            Normals.Add(-Ray);
            UV.Emplace(U,bPanorama ? V : FMath::Min(1.,V*.5*Width/Height));
            if (I && J)
            {
                const int32 K = Vertices.Num()-1;
                Indices.Append({K-Columns-2,K-1,K,K-Columns-2,K,K-Columns-1});
            }
        }
    }
    auto* Dome = PaddleVisuals::AddMesh(*this, {}, SkyMaterial, FLinearColor::White);
    Dome->CreateMeshSection_LinearColor(0,Vertices,Indices,Normals,UV,{},{},false);
    SkyInstance = Dome->CreateDynamicMaterialInstance(0, SkyMaterial);
    SkyInstance->SetTextureParameterValue(TEXT("SkyMap"), bPanorama ? CoastMap.Get() : Maps[Index].Get());
    if (!bPanorama) SkyInstance->SetTextureParameterValue(TEXT("CloudMap"), Clouds[Index].Get());
}

void APaddleOutdoorSample::BuildLampHaze()
{
#if WITH_EDITOR
    auto* Surface = PreviewSurface<HazeSurface>();
#else
    auto* Surface = LoadObject<UMaterial>(nullptr,*OutdoorPath(TEXT("M_LampHaze")));
#endif
    // All 28 banks share one additive mesh. The soft cones end outside the
    // camera recess and follow the same staggered reveal as their five lamps.
    TArray<FVector> Vertices;
    TArray<FVector2D> UV, Bays;
    TArray<int32> Indices;
    for (double Side : {-1.,1.})
    for (double End : {-1.,1.})
    for (int32 Bay=-3; Bay<=3; ++Bay)
    {
        const int32 K = Vertices.Num();
        const FVector Top = StandPoint(Side, End*(2780+Bay*820), -480, 1164);
        const FVector Bottom = Top + FVector(0,-Side*200,-475)*StandScale;
        const FVector Half(330*StandScale,0,0);
        Vertices.Append({Top-Half, Top+Half, Bottom+Half, Bottom-Half});
        UV.Append({{-1,0},{1,0},{1,1},{-1,1}});
        for (int32 I=0; I<4; ++I) Bays.Emplace(Bay+3,0);
        Indices.Append({K,K+1,K+2,K,K+2,K+3});
    }
    LampHaze = PaddleVisuals::AddMesh(*this, {}, Surface, FLinearColor::White);
    LampHaze->CreateMeshSection_LinearColor(0,Vertices,Indices,{},UV,Bays,{},{},{},{},false);
    HazeMaterial = LampHaze->CreateDynamicMaterialInstance(0,Surface);
}

void APaddleOutdoorSample::UpdateBirds(double Time)
{
    // Alternate distant touchlines. A short crossing every minute keeps the
    // flock out of the goal sightline. Simulation time stops in the pause menu.
    const double T = FMath::Fmod(Time, 60.);
    if (IsIndoor() || GetStyle() == EPaddleVisualStyle::Totality || GetDetail().Environment < 2 || T <= 0. || T >= 20.)
    {
        if (Birds && Birds->IsVisible()) Birds->SetVisibility(false);
        return;
    }
    const double Side = FMath::Fmod(Time, 120.) < 60. ? 1. : -1.;
    const double Scale = FMath::SmoothStep(0., 2., FMath::Min(T,20.-T));
    // AddMesh initially registers an empty section. Populate its indices on the
    // first crossing, then only the positions and normals need to change.
    const bool bFirstFrame = Flock.Vertices.IsEmpty();
    Flock.Vertices.Reset();
    Flock.Normals.Reset();
    Flock.Triangles.Reset();
    const auto Panel = [this](FVector A, FVector B, FVector C)
    {
        Flock.AddTriangle(A,B,C);
        Flock.AddTriangle(A,C,B);
    };
    for (int32 I=0; I<5; ++I)
    {
        const double Phase = T*.82 + I*1.7;
        const FVector Center(Side*((T-10.)*1580.-I*450.), Side*(22800.+I*320.+650.*FMath::Sin(Phase*.3)),
            6450.+I*105.+180.*FMath::Sin(Phase*.5));
        const FVector Forward = FVector(Side,0,0)*Scale;
        const FVector Up = FVector::UpVector*Scale;
        const FVector Across = FVector(0,Side,0)*Scale;
        // A brief series of wingbeats followed by a longer banked glide.
        const double Beat = FMath::Sin(T*(GetStyle() == EPaddleVisualStyle::Stadium ? 11.+I*.65 : 14.)+I*2.)*FMath::Max(0.,FMath::Sin(Phase));
        const double Bank = .38*FMath::Sin(Phase*.62);
        Panel(Center+Forward*46., Center-Forward*58.+Up*7., Center-Up*14.);
        for (double Wing : {-1.,1.})
        {
            const double Angle = .23 + Wing*Bank + Beat*.74;
            const FVector Elbow = Center + Across*(Wing*FMath::Cos(Angle)*53.) + Up*(FMath::Sin(Angle)*53.);
            const FVector Tip = Elbow + Across*(Wing*FMath::Cos(Angle-.36)*61.)
                + Up*(FMath::Sin(Angle-.36)*61.) - Forward*38.;
            const FVector Lead = Elbow + Forward*17., Trail = Elbow - Forward*21.;
            Panel(Center+Forward*21., Lead, Trail);
            Panel(Center+Forward*21., Trail, Center-Forward*29.);
            Panel(Lead, Tip, Trail);
        }
    }
    if (bFirstFrame)
        Flock.WriteTo(*Birds, false);
    else
        Birds->UpdateMeshSection_LinearColor(0, Flock.Vertices, Flock.Normals, {}, {}, {});
    if (!Birds->IsVisible()) Birds->SetVisibility(true);
}

void APaddleOutdoorSample::BuildGrandstand(double Side, double End)
{
    // Mirrored bays flank both goal ends. Leave the corner open to the valley.
    const FLinearColor Frame = IsDusk() ? SampleColor(31,35,73) : SampleColor(42,52,61);
    const double X = End*2780;
    const auto Box = [&](double DX, double DY, double Z, double L, double W, double H, FLinearColor Color)
    {
        return AddBox(StandPoint(Side,X+DX*End,DY,Z),FVector(L,W,H)*StandScale,Color);
    };
    Box(0,270,141,5220,1050,290,Frame);
    Box(0,-267,172,5220,26,44,End>0 ? Palette.Copper : Palette.Mint);
    Box(0,404,1200,5320,1720,67,Frame)->SetCastShadow(true);
    Box(0,-461,1190,5320,24,24,Palette.Chalk);
    PaddleVisuals::FMesh Fans[5];
    FRandomStream Random(461);
    for (int32 Row=0; Row<10; ++Row)
    {
        const double Z = 310+Row*62;
        const double D = -156+Row*108;
        Box(0,D,Z,5210,111,85,Frame);
        for (int32 Seat=-40; Seat<=40; ++Seat)
        {
            if (Seat%14==0 || Random.FRand()<.11f) continue;
            const FVector Center = StandPoint(Side,X+Seat*63,D,Z+81+Random.FRandRange(-6,6));
            if (IsDusk())
            {
                Fans[Random.RandRange(0,3)].AddBox(Center,FQuat::Identity,FVector(21,15,37)*StandScale);
                Fans[4].AddBox(Center+FVector(0,0,49*StandScale),FQuat::Identity,FVector(13,12,14)*StandScale);
                continue;
            }

            // Tapered shoulders and low-poly heads share the existing five
            // crowd batches. Stagger heights and lean to break up the rows.
            auto& Jersey = Fans[Random.RandRange(0,3)];
            const double Shoulder = Random.FRandRange(13.f,26.f);
            const double Lean = Random.FRandRange(-6.f,6.f);
            auto P = [&](int32 K, double Radius, double Height)
            {
                const double Angle = K*UE_TWO_PI/6.;
                return Center + FVector(Radius*FMath::Cos(Angle)+Lean*(Height+36.)/90.,
                    Radius*.78*FMath::Sin(Angle),Height)*StandScale;
            };
            for (int32 K=0; K<6; ++K)
            {
                Jersey.AddFace(P(K,17,-39),P(K+1,17,-39),P(K+1,23,Shoulder),P(K,23,Shoulder));
                Jersey.AddFace(P(K,23,Shoulder),P(K+1,23,Shoulder),P(K+1,10,Shoulder+11),P(K,10,Shoulder+11));
                Fans[4].AddFace(P(K,11,Shoulder+10),P(K+1,11,Shoulder+10),P(K+1,13,Shoulder+29),P(K,13,Shoulder+29));
                Fans[4].AddTriangle(P(K,13,Shoulder+29),P(K+1,13,Shoulder+29),P(K,0,Shoulder+35));
            }
        }
    }
    const FLinearColor Colors[] = {Palette.Copper,Palette.Mint,Palette.Chalk,SampleColor(108,99,132),SampleColor(209,154,112)};
    const FLinearColor Daylight[] = {SampleColor(179,107,63),SampleColor(61,110,159),SampleColor(182,185,173),
        SampleColor(59,76,94),SampleColor(159,119,96)};
    for (int32 I=0; I<5; ++I) Crowd.Add(PaddleVisuals::AddMesh(*this,Fans[I],ColorMaterial,IsDusk() ? Colors[I] : Daylight[I]));
    for (int32 Bay=-3; Bay<=3; ++Bay)
    {
        Box(Bay*820,960,598,30,30,1196,Frame);
        for (int32 Bulb=-2; Bulb<=2; ++Bulb)
        {
            auto* Lamp = Box(Bay*820+Bulb*58,-421,1135,42,38,34,Palette.Chalk);
            if (auto* Light = Lamp->CreateDynamicMaterialInstance(0, GlowMaterial)) Lamps.Add(Light);
        }
    }

    if (!IsDusk())
    {
        // Glulam roof braces and a timber fascia above the lamps. Batch all
        // bays of this stand, including the handrail along the front row.
        PaddleVisuals::FMesh Wood, Steel;
        auto P = [&](double DX, double D, double Z) { return StandPoint(Side,X+DX,D,Z); };
        auto Beam = [](PaddleVisuals::FMesh& Mesh, FVector A, FVector B, double W, double H)
        {
            const FVector Span = B-A;
            Mesh.AddBox((A+B)*.5,Span.Rotation().Quaternion(),{Span.Size()*.5,W*StandScale,H*StandScale});
        };
        Beam(Wood,P(-2655,-449,1248),P(2655,-449,1248),13,42);
        Beam(Steel,P(-2655,-449,1300),P(2655,-449,1300),25,9);
        Beam(Steel,P(-2600,-248,393),P(2600,-248,393),6,6);
        for (int32 Bay=-3; Bay<=3; ++Bay)
        {
            const double DX = Bay*820;
            // Shadow gaps below the roof and individual recessed lamp cowls.
            for (int32 Slat=0; Slat<5; ++Slat)
            {
                const double Depth = -260.+Slat*299.;
                Beam(Wood,P(DX-401,Depth,1153),P(DX+401,Depth,1153),28,12);
            }
            Beam(Steel,P(DX-165,-395,1135),P(DX+165,-395,1135),13,29);
            Beam(Steel,P(DX-167,-418,1162),P(DX+167,-418,1162),33,5);
            for (double S : {-1.,1.})
                Beam(Steel,P(DX+S*157,-418,1110),P(DX+S*157,-418,1163),24,6);
            Beam(Wood,P(DX,995,827),P(DX,203,1165),22,20);
            Beam(Wood,P(DX,-420,1160),P(DX,1180,1160),24,15);
            for (double S : {-1.,1.})
            {
                const double Edge = DX+S*205;
                Beam(Steel,P(Edge,-248,284),P(Edge,-248,393),5,5);
                Beam(Steel,P(DX,-463,1216),P(DX+S*392,-463,1286),4,5);
            }
        }
        PaddleVisuals::AddMesh(*this,Wood,PaddleStadium::Material(PaddleStadium::EFinish::Timber),SampleColor(150,90,54));
        PaddleVisuals::AddMesh(*this,Steel,PaddleStadium::Material(PaddleStadium::EFinish::Metal),SampleColor(157,171,174));
    }

    // The hoist is on the inside of the mast. Both colours use the same moving surface.
    const double Mast = IsDusk() ? 650. : 905.;
    auto* Pole = Box(2390,10,1185+Mast*.5,10,10,Mast,Frame);
    if (!IsDusk()) PaddleVisuals::SetColor(*Pole,PaddleStadium::Material(PaddleStadium::EFinish::Metal),SampleColor(164,172,175));
    FlagPoles.Add(StandPoint(Side,X+End*2385,10,IsDusk() ? 1650 : 1810));
}

void APaddleOutdoorSample::UpdateFlags(double Time)
{
    if (IsScenic()) return;
    if (IsCoast()) UpdateWindsocks(Time);
    else UpdateCrossFlags(Time);
    WriteCloth();
}

void APaddleOutdoorSample::UpdateCrossFlags(double Time)
{
    // Five vertical bands put the edges of the cross on the fabric grid. Front and
    // back share the same positions, including at the seam between red and white.
    for (auto& Panel : Cloth)
    {
        Panel.Vertices.Reset();
        Panel.Normals.Reset();
        Panel.Triangles.Reset();
    }
    constexpr double Edges[] = {0, 70, 147, 213, 290, 360};
    for (const FVector& Pole : FlagPoles)
    {
        const double Phase = Time * (IsDusk() ? 3.8 : 2.65) + Pole.X * .0007 + Pole.Y * .0003;
        const double Along = -FMath::Sign(Pole.X);
        const auto Point = [&](double X, double Z)
        {
            const double U = X / 360.;
            const double Wave = Phase - U * 7. + Z * .002;
            const double Ripple = IsDusk() ? 31.*FMath::Sin(Wave)+7.*FMath::Sin(2.*Wave-Time)
                : 24.*FMath::Sin(Wave)+4.*FMath::Sin(2.*Wave-Time)+2.*FMath::Sin(3.*Wave+Z*.009);
            return Pole + FVector(Along * X * .97, U * Ripple,
                Z - 180. + U * (8. * FMath::Sin(Wave + .8) - 17. * U))*StandScale*(IsDusk() ? 1. : 1.43);
        };
        for (int32 Col = 0; Col < 5; ++Col)
        {
            for (int32 Strip = 0; Strip < 3; ++Strip)
            {
                const double X0 = FMath::Lerp(Edges[Col], Edges[Col+1], Strip / 3.);
                const double X1 = FMath::Lerp(Edges[Col], Edges[Col+1], (Strip+1) / 3.);
                FVector A = Point(X0, 0), B = Point(X1, 0);
                for (int32 Row = 0; Row < 5; ++Row)
                {
                    const FVector C = Point(X1, Edges[Row+1]), D = Point(X0, Edges[Row+1]);
                    const bool bCross = FMath::Abs(Col-2) + FMath::Abs(Row-2) <= 1;
                    auto& Panel = Cloth[bCross ? 1 : 0];
                    Panel.AddFace(A, B, C, D);
                    Panel.AddFace(D, C, B, A);
                    if (!Flags && !IsDusk())
                    {
                        const FVector2D L(X0,Edges[Row]), R(X1,Edges[Row]), T(X1,Edges[Row+1]), Corner(X0,Edges[Row+1]);
                        Panel.UV0.Append({L,R,T,Corner,Corner,T,R,L});
                    }
                    A = D;
                    B = C;
                }
            }
        }
    }
}

void APaddleOutdoorSample::WriteCloth()
{
    if (!Flags)
    {
        auto* Fabric = GetStyle() != EPaddleVisualStyle::Stadium ? ColorMaterial.Get() : PaddleStadium::Material(PaddleStadium::EFinish::Cloth);
        Flags = PaddleVisuals::AddMesh(*this, Cloth[0], Fabric, IsCoast() ? SampleColor(236,76,23) : SampleColor(221,33,38));
        Cloth[1].WriteTo(*Flags, false, 1);
        PaddleVisuals::SetColor(*Flags, Fabric, FLinearColor::White, 1);
    }
    else
    {
        for (int32 I = 0; I < 2; ++I)
            Flags->UpdateMeshSection_LinearColor(I, Cloth[I].Vertices, Cloth[I].Normals, {}, {}, {});
    }
}

void APaddleOutdoorSample::RevealLamps(float Amount)
{
    if (!HazeMaterial) return;
    if (FMath::IsNearlyEqual(Amount,LastReveal)) return;
    LastReveal = Amount;
    HazeMaterial->SetVectorParameterValue(TEXT("Lamps"), FLinearColor(Amount, GetDetail().Environment * .085f, 0));
    for (int32 Index = 0; Index < Lamps.Num(); ++Index)
    {
        const float Intensity = FMath::Clamp(Amount * 1.65f - (Index / 5 % 7) * .1f, 0.f, 1.f);
        Lamps[Index]->SetVectorParameterValue(TEXT("Color"), FLinearColor(7.f,3.8f,1.5f) * (Intensity*(IsDusk() ? 1.f : .53f)));
    }
}

// Batch the painted boughs by shade without casting shadows through the enclosure.
void APaddleDuskSample::BuildTreeLine(double InnerRadius)
{
    // Each quality layer adds complete trees. Keep the lower saddle behind
    // either goal and vary the skyline in groves, with paler firs in the distance.
    constexpr int Tones = 4;
    PaddleVisuals::FMesh Trees[3][Tones];
    FRandomStream Random(728);
    for (int I=0; I<980; ++I)
    {
        const double A = Random.FRandRange(-UE_PI,UE_PI);
        const double Depth = Random.FRand();
        const double Distance = FMath::Lerp(InnerRadius,16900.*StandScale,Depth);
        const double Grove = .77+.21*FMath::Cos(A*17.)+.13*FMath::Sin(A*33.);
        const double Height = Grove*(Random.FRandRange(580,1260)+FMath::Abs(FMath::Sin(A))*1160.)*StandScale;
        const FVector Center(Distance*FMath::Cos(A),Distance*FMath::Sin(A),-100*StandScale);
        const FVector Lean = FVector(Random.FRandRange(-.054,.054),Random.FRandRange(-.04,.04),1.)*Height;
        for (int Tier=0; Tier<6; ++Tier)
        {
            const FVector Tip = Center+Lean*(.35+.13*Tier);
            const FVector Base = Center+Lean*(.03+.13*Tier);
            const int Tone = Depth>.59 ? 2 : Tier%2;
            FVector First = Base, Previous = Base;
            for (int J=0; J<=14; ++J)
            {
                const double Angle = J*UE_TWO_PI/14+Tier*.31;
                const double Radius = (.178-.021*Tier)*Height*(J%2 ? .72 : 1.)*Random.FRandRange(.82f,1.22f);
                const FVector Point = J==14 ? First : Base+FVector(Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle),
                    Height*((J%2 ? .049 : -.028)+Random.FRandRange(-.034,.034)));
                if (J==0) First = Point;
                else
                {
                    const bool Sun = Tier>=4 && I%7==0 && FMath::Cos(Angle-A)<-.97;
                    Trees[I%3][Sun ? 3 : Tone].AddTriangle(Previous,Point,Tip);
                }
                Previous = Point;
            }
        }
    }
    const FLinearColor Paint[] = {SampleColor(22,35,76),SampleColor(36,52,98),
        SampleColor(74,76,131),SampleColor(210,133,126)};
    for (auto& Layer : Trees)
    {
        auto* Part = PaddleVisuals::AddMesh(*this,Layer[0],ColorMaterial,Paint[0]);
        for (int I=1; I<Tones; ++I)
        {
            Layer[I].WriteTo(*Part,false,I);
            PaddleVisuals::SetColor(*Part,ColorMaterial,Paint[I],I);
        }
        Forest.Add(Part);
    }
}

#if WITH_EDITOR
// The base and blades receive the same near-ground occlusion. The sun still
// projects the full moving shadows. This term only closes the gap at contact.
static void LightTurf(FSampleGraph& Graph, UMaterialExpression* Albedo)
{
    Graph.Constant(MP_Roughness, .89f);
    Graph.Constant(MP_Specular, .18f);
    Graph.Output(MP_BaseColor, TEXT(R"(
        float2 delta = SurfacePos.xy - BallPos.xy;
        float ball = saturate(1. - dot(delta,delta) / (Footprint.z * Footprint.z));
        float occlusion = .67 * ball * ball * saturate(1. - max(0.,BallPos.z) / Footprint.z);
        float3 cars[2] = { BluePos.rgb, OrangePos.rgb };
        float3 axes[2] = { BlueAxis.rgb, OrangeAxis.rgb };
        [unroll] for (int i=0; i<2; ++i) {
            float2 d = SurfacePos.xy - cars[i].xy;
            if (dot(d,d) > 14400. || cars[i].z > 55.) continue;
            float2 f = axes[i].xy;
            float2 p = abs(float2(dot(d,f), dot(d,float2(-f.y,f.x))));
            float2 outside = max(0.,p - Footprint.xy * .66) / float2(45.,36.);
            float body = saturate(1. - dot(outside,outside));
            float2 tread = (p - float2(dot(d,f)>0. ? axes[i].z : Bank.y, Bank.z)) / float2(24.,16.);
            float tyre = saturate(1. - dot(tread,tread)) * saturate(1. - abs(cars[i].z)/16.);
            float shade = .54 * body * body * saturate(1. - max(0.,cars[i].z)/55.);
            occlusion = max(occlusion, shade + .39 * tyre * tyre);
        }
        return Pigment.rgb * (1. - occlusion);
    )"), {{TEXT("Pigment"),Albedo}, {TEXT("SurfacePos"),Graph.Node<UMaterialExpressionWorldPosition>()},
        {TEXT("Footprint"),Graph.Parameter(TEXT("Footprint"))}, {TEXT("Bank"),Graph.Parameter(TEXT("Bank"))},
        {TEXT("BlueAxis"),Graph.Parameter(TEXT("BlueAxis"))}, {TEXT("OrangeAxis"),Graph.Parameter(TEXT("OrangeAxis"))},
        {TEXT("BluePos"),Graph.Parameter(TEXT("Blue"))}, {TEXT("OrangePos"),Graph.Parameter(TEXT("Orange"))},
        {TEXT("BallPos"),Graph.Parameter(TEXT("Orbit"))}});
}

static UMaterial* CoastTurfSurface()
{
    FSampleGraph Graph(TEXT("M_BreakwaterTurf"));
    auto* Profile = Graph.Parameter(TEXT("Finish"));
    // Break up the flat stripe colour with fixed patches and short, fine fibres.
    // Fade the grain once a pixel spans several centimetres to avoid distant shimmer.
    auto* Pigment = Graph.Expression(TEXT(R"(
        float2 p = SurfacePos.xy;
        float variation = sin(dot(p,float2(.009,.013))) * sin(dot(p,float2(.016,-.004)));
        float2 uv = p * float2(.56,1.3);
        float2 cell = floor(uv);
        float2 blend = smoothstep(0.,1.,frac(uv));
        // Blend the four corner values to avoid a visible grid at tyre height.
        float4 x = cell.x + float4(0.,1.,0.,1.);
        float4 y = cell.y + float4(0.,0.,1.,1.);
        float4 h = frac(x*.1031 + y*.0973);
        h *= h + 33.33;
        h = frac(h*(h+h));
        float2 rows = lerp(h.xz,h.yw,blend.x);
        float grain = lerp(rows.x,rows.y,blend.y) - .5;
        float2 width = fwidth(uv);
        float weight = 1. - smoothstep(.35,1.6,max(width.x,width.y));
        if (Finish.x > 1.5 && Finish.x < 2.5)
        {
            // Stagger the short ends of oak boards and vary the grain per plank.
            float row = floor(p.y/44.);
            float seed = frac(sin(row*91.73)*4781.);
            float2 board = float2(p.x/375. + seed, p.y/44.);
            float tone = frac(sin(dot(floor(board),float2(31.3,17.7)))*1263.);
            float2 edge = (.5 - abs(frac(board)-.5))/max(.0001,fwidth(board));
            float joint = saturate(min(edge.x,edge.y)*2.)*.18 + .82;
            float fiber = sin(p.y*1.8 + 4.*sin(p.x*.028+seed*9.) + sin(p.y*.35+p.x*.03));
            return Stripe.rgb * joint * (.91+.18*tone+.04*variation+.06*fiber*weight+.14*grain*weight);
        }
        if (Finish.x > 3.5)
        {
            float fleck = grain*weight;
            float mottle = sin(p.x*.026 + 1.8*sin(p.y*.012))*sin(p.y*.032+p.x*.018);
            // Rubber, underwater light, terracotta, pressed paper, varnished spruce and slate.
            if (Finish.x < 4.5) return Stripe.rgb * (1.+.065*mottle+.26*fleck);
            if (Finish.x < 5.5)
            {
                float2 w = p*.016 + .67*sin(p.yx*.021) + .46*cos(p*.038+variation);
                float bands = sin(w.x)+cos(w.y)+.65*sin(w.x-w.y);
                float caustic = exp(-abs(bands)*4.) * (.56 + .44*sin(p.x*.008 + mottle)*cos(p.y*.012));
                return Stripe.rgb * (.95+.08*variation+.05*mottle+.14*fleck)
                    + float3(.048,.068,.071)*caustic;
            }
            if (Finish.x < 6.5) return Stripe.rgb*(1.+.065*variation+.05*mottle+.46*fleck);
            if (Finish.x < 7.5) return Stripe.rgb*(1.+.034*variation+.33*fleck);
            if (Finish.x < 8.5)
            {
                float plank = p.y/66.;
                float seed = frac(sin(floor(plank)*73.4)*1561.);
                float joint = smoothstep(.0,.04,.5-abs(frac(plank)-.5));
                float wood = sin(p.y*.73+2.*sin(p.x*.012+seed)+mottle);
                return Stripe.rgb*(.82+.14*seed+.12*joint+.04*wood*weight+.21*fleck);
            }
            return Stripe.rgb*(1.+.07*variation+.32*fleck+.036*mottle);
        }
        if (Finish.x > 2.5)
        {
            // A warm pool of light on the felt beneath the desk lamp.
            float2 q = (p-float2(3800.,-3800.))/4500.;
            return Stripe.rgb * (.66+.67*exp(-dot(q,q)) + .07*variation + .45*grain*weight);
        }
        return Stripe.rgb * (1. + .05*variation + .36*grain*weight);
    )"), {{TEXT("Stripe"),Graph.Parameter(TEXT("Color"))}, {TEXT("Finish"),Profile}, {TEXT("SurfacePos"),Graph.Node<UMaterialExpressionWorldPosition>()}});
    // Keep the older pitch profiles untouched. The two wooden courts use
    // long grain parallel to X. Fine slopes filter out at grazing angles.
    auto* Finish = Graph.Expression(TEXT(R"(
        float kind = Style.x;
        if (kind<.5 || abs(kind-3.)<.1 || abs(kind-6.)<.1) return float4(1,.89,0,0);
        bool oak = abs(kind-2.)<.1;
        bool spruce = abs(kind-8.)<.1;
        bool wood = oak || spruce;
        float2 p = Pos.xy;
        if (wood)
        {
            float row = floor(p.y/(oak ? 44. : 66.));
            p.x += 274.*sin(row*92.);
            p.y += 1.8*sin(p.x*.018+row);
        }
        float4 g = Texture2DSample(Grain,GrainSampler,p/(wood ? float2(880.,83.) : float2(196.,217.)))-.5;
        float strength = wood ? .16 : kind>8.5 ? .27 : .19;
        float gloss = oak ? .57 : spruce ? .63 : kind>8.5 ? .76 : .82;
        return float4(1.+(wood ? .56 : .17)*g.a+.28*g.b,gloss+.17*g.a,g.rg*strength);
    )"),{{TEXT("Style"),Profile},{TEXT("Pos"),Graph.Node<UMaterialExpressionWorldPosition>()},
        {TEXT("Grain"),MapInput(Graph)}});
    Finish->OutputType = CMOT_Float4;
    LightTurf(Graph,Graph.Expression(TEXT("return Surface.rgb*D.x;"),{{TEXT("Surface"),Pigment},{TEXT("D"),Finish}}));
    Relief(Graph,Finish);
    return Graph.Finish(false);
}

static UMaterial* TurfSurface()
{
    FSampleGraph Graph(TEXT("M_StadiumTurf"));
    // The same relief is present past the blade window and at flat grass
    // quality. Broad colour variation crosses the mowing band boundaries.
    auto* Detail = DetailSample(Graph,TEXT(R"(
        float2 p = Pos.xy;
        float4 patch = Texture2DSample(Grain,GrainSampler,p/3050.)-.5;
        float4 tuft = Texture2DSample(Grain,GrainSampler,p/float2(690.,550.))-.5;
        float4 cut = Texture2DSample(Grain,GrainSampler,p/float2(395.,167.))-.5;
        float4 fine = Texture2DSample(Grain,GrainSampler,float2(p.x+p.y*.41,p.y-p.x*.21)/135.)-.5;
        float stripe = frac((p.x+5120.)*3./5120.);
        float lean = tanh(sin(stripe*6.283185)*9.);
        float colour = 1.+patch.a*.31+tuft.a*.34+cut.a*.36+cut.b*.51+fine.b*.56;
        return float4(colour,.78+.18*tuft.a+.12*patch.a,
            cut.rg*.36+fine.rg*.31+float2(lean*.054,0));
    )"));
    auto* Pigment = Graph.Expression(TEXT(R"(
        float2 p = SurfacePos.xy;
        float2 edge = abs(p);
        float inset = min(min(5120.-edge.x,4096.-edge.y),(8064.-edge.x-edge.y)*.707107);
        float wear = 1.-smoothstep(230.,485.,inset);
        float socket = Texture2DSample(Sockets,SocketsSampler,p/12288.+.5).r;
        float shadow = .45+.55*smoothstep(.43,.69,socket);
        float3 tint = lerp(Stripe.rgb, Stripe.rgb*float3(1.19,.90,.77),wear);
        return max(.25,D.x)*tint*shadow*lerp(float3(.82,.95,1.08),float3(1.12,1.04,.87),saturate((D.x-.75)*2.));
    )"), {{TEXT("Stripe"),Graph.Parameter(TEXT("Color"))}, {TEXT("SurfacePos"),Graph.Node<UMaterialExpressionWorldPosition>()},
        {TEXT("D"),Detail},{TEXT("Sockets"),MapInput(Graph,true)}});
    LightTurf(Graph, Pigment);
    Relief(Graph,Detail);
    return Graph.Finish(false);
}

static UMaterial* GrassSurface()
{
    FSampleGraph Graph(TEXT("M_CourtGrass"));
    Graph.Material->TwoSided = true;
    // Both sides catch the light from above. Flipping the normal on the reverse
    // side makes half of the blades turn black when the camera orbits the car.
    Graph.Material->bTangentSpaceNormal = false;
    Graph.Output(MP_Normal, TEXT("return float3(0.,0.,1.);"), {});
    LightTurf(Graph, Graph.Expression(TEXT("return lerp(float3(.04,.11,.025),float3(.21,.36,.078),BladeUV.x)*(.44+.78*BladeUV.y);"),
        {{TEXT("BladeUV"),Graph.UV(0)}}));
    // Two overlapping windows concentrate fine blades at tyre height. Wrap the
    // roots in world coordinates and sink the outer ring before recycling it.
    Graph.Output(MP_WorldPositionOffset, TEXT(R"(
        float span = RootNoise.y;
        float2 localRoot = (frac((RootXY-WindowCenter.xy)/span+.5)-.5)*span;
        float2 worldRoot = localRoot + WindowCenter.xy;
        float2 p = abs(worldRoot);
        float edge = min(Pitch.x-p.x,min(Pitch.y-p.y,(Pitch.z-p.x-p.y)*.7071)) - Bank.x;
        float coverage = saturate((WindowCenter.z/3200.-length(localRoot)/span)*10.) * saturate(edge/45.);
        float socket = Texture2DSampleLevel(Sockets,SocketsSampler,worldRoot/12288.+.5,0.).r;
        // Only Stadium has flush stripes and circular sockets.
        coverage *= lerp(1.,smoothstep(.5,.60,socket),Density.z);
        float mark = min(abs(length(p)-515.),abs(length(p)-565.));
        if (mark<14. || p.x<7. || RootNoise.x>Density.x) coverage=0.;
        // The gust crosses the field in world space. Only the tips move.
        float gust = sin(dot(worldRoot,float2(.014,.007))-Clock*2.7)
                   + .4*sin(dot(worldRoot,float2(.023,-.017))-Clock*4.1);
        float2 offset = float2(.52,.21)*gust*Density.y;
        float2 fromBall = worldRoot - BallPos.xy;
        float ballDist = length(fromBall);
        float sink = saturate(1.-ballDist/55.)*saturate(1.-BallPos.z/40.);
        offset += fromBall/max(1.,ballDist)*sink*5.;
        // Fold the car's local quadrants together to find the nearest tyre.
        float3 cars[2] = { BluePos.rgb, OrangePos.rgb };
        float3 axles[2] = { BlueAxis.rgb, OrangeAxis.rgb };
        for(int i=0;i<2;i++){
            float2 d = worldRoot - cars[i].xy;
            if (dot(d,d)>14400. || cars[i].z>28.) continue;
            float2 forward = axles[i].xy;
            float2 side = float2(-forward.y,forward.x);
            float2 local = float2(dot(d,forward),dot(d,side));
            float2 tread = abs(local)-float2(local.x>0. ? axles[i].z : Bank.y, Bank.z);
            float pressure = saturate(1.-length(tread/float2(19.,11.)))*saturate(1.-abs(cars[i].z)/19.);
            offset += side*sign(local.y)*clamp(tread.y*.15,-1.,1.)*pressure*6.;
            sink = max(sink,pressure);
        }
        float stripe = (1.-Density.z)*fmod(floor((worldRoot.x+Pitch.x)*6./Pitch.x),2.);
        float dz = stripe - (1.-coverage)*9. - sink*4.3*BladeUV.y;
        return float3(localRoot-RootXY + offset*BladeUV.y, dz);
    )"), {{TEXT("Density"),Graph.Parameter(TEXT("Density"))}, {TEXT("WindowCenter"),Graph.Parameter(TEXT("Patch"))}, {TEXT("RootXY"),Graph.UV(1)}, {TEXT("BladeUV"),Graph.UV(0)},
        {TEXT("Sockets"),MapInput(Graph,true)}, {TEXT("Clock"),Graph.Node<UMaterialExpressionTime>()}, {TEXT("RootNoise"),Graph.UV(2)},
        {TEXT("Pitch"),Graph.Parameter(TEXT("Pitch"))}, {TEXT("Bank"),Graph.Parameter(TEXT("Bank"))},
        {TEXT("BlueAxis"),Graph.Parameter(TEXT("BlueAxis"))}, {TEXT("OrangeAxis"),Graph.Parameter(TEXT("OrangeAxis"))},
        {TEXT("BluePos"),Graph.Parameter(TEXT("Blue"))}, {TEXT("OrangePos"),Graph.Parameter(TEXT("Orange"))},
        {TEXT("BallPos"),Graph.Parameter(TEXT("Orbit"))}});
    return Graph.Finish(false);
}
#endif

void APaddleOutdoorSample::AddTurf(const PaddleVisuals::FMesh& Mesh, const FLinearColor& Color)
{
    if (IsDusk())
    {
        PaddleScenery::Add(*this,Mesh,ColorMaterial,Color,PaddleScenery::EFinish::Gouache);
        return;
    }
#if WITH_EDITOR
    auto* Surface = (IsCoast() || IsScenic()) ? PreviewSurface<CoastTurfSurface>() : PreviewSurface<TurfSurface>();
#else
    auto* Surface = LoadObject<UMaterial>(nullptr,*OutdoorPath((IsCoast() || IsScenic()) ? TEXT("M_BreakwaterTurf") : TEXT("M_StadiumTurf")));
#endif
    auto* Band = PaddleVisuals::AddMesh(*this, Mesh, Surface, Color);
    auto* Material = CastChecked<UMaterialInstanceDynamic>(Band->GetMaterial(0));
    if (IsCoast() || IsScenic()) Material->SetVectorParameterValue(TEXT("Finish"), FLinearColor(VenueFinish(),0,0));
    TurfMaterials.Add(Material);
}

void APaddleOutdoorSample::BuildGrass()
{
#if WITH_EDITOR
    auto* Surface = PreviewSurface<GrassSurface>();
#else
    auto* Surface = LoadObject<UMaterial>(nullptr,*OutdoorPath(TEXT("M_CourtGrass")));
#endif
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> Blade, Roots, Noise;
    TArray<int32> Indices;
    FRandomStream Random(819);
    constexpr int32 BladeCount = 165000;
    Vertices.Reserve(BladeCount*3);
    Normals.Reserve(BladeCount*3);
    Indices.Reserve(BladeCount*3);
    Blade.Reserve(BladeCount*3);
    Roots.Reserve(BladeCount*3);
    Noise.Reserve(BladeCount*3);
    for (int32 I=0; I<BladeCount; ++I)
    {
        const bool bClose = I < 72000;
        const float HalfSpan = bClose ? 400.f : 1600.f;
        const FVector2D Root(Random.FRandRange(-HalfSpan,HalfSpan),Random.FRandRange(-HalfSpan,HalfSpan));
        const double Angle = Random.FRand()*UE_TWO_PI;
        const FVector Across = FVector(FMath::Cos(Angle),FMath::Sin(Angle),0) * (bClose ? .24 : .39);
        const FVector Base(Root,0.);
        const int32 K = Vertices.Num();
        Vertices.Append({Base-Across,Base+Across,Base+FVector(-Across.Y*3,Across.X*3,Random.FRandRange(2.4f,4.1f))});
        const float Tone = Random.FRand();
        const FVector2D Seed(Random.FRand(),HalfSpan*2.);
        Noise.Append({Seed,Seed,Seed});
        Blade.Append({{Tone,0},{Tone,0},{Tone,1}});
        Roots.Append({Root,Root,Root});
        Normals.Append({FVector::UpVector,FVector::UpVector,FVector::UpVector});
        Indices.Append({K,K+1,K+2});
    }
    auto* Patch = PaddleVisuals::AddMesh(*this,{},Surface,FLinearColor::White);
    Patch->CreateMeshSection_LinearColor(0,Vertices,Indices,Normals,Blade,Roots,Noise,{},{},{},false);
    TurfPatch = Patch;
    Patch->SetBoundsScale(1.05f);
    Grass = Patch->CreateDynamicMaterialInstance(0,Surface);
    TurfMaterials.Add(Grass);
    Grass->SetVectorParameterValue(TEXT("Pitch"), FLinearColor(APaddleArena::HalfLength, APaddleArena::HalfWidth,
        APaddleArena::HalfLength + APaddleArena::HalfWidth - APaddleArena::CornerCut));
    PositionGrass(FVector(-1400,0,0));

    // A single, bounded instance pool shared by both cars. Its transforms are
    // in world space so the grass stays behind when the driver turns or jumps.
    Clippings = NewObject<UInstancedStaticMeshComponent>(this, TEXT("GrassClippings"));
    AddInstanceComponent(Clippings);
    Clippings->SetupAttachment(GetRootComponent());
    Clippings->SetMobility(EComponentMobility::Movable);
    Clippings->SetStaticMesh(CubeMesh);
    Clippings->SetCollisionProfileName(TEXT("NoCollision"));
    Clippings->SetCollisionResponseToAllChannels(ECR_Ignore);
    Clippings->SetGenerateOverlapEvents(false);
    Clippings->SetCanEverAffectNavigation(false);
    Clippings->SetCastShadow(false);
    PaddleVisuals::SetColor(*Clippings, ColorMaterial, SampleColor(139,174,66));
    Clippings->SetVisibility(false);
    Clippings->RegisterComponent();
    GrassTransforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), 64);
    Clippings->AddInstances(GrassTransforms, false, true);
    FlyingGrass.Reserve(GrassTransforms.Num());
}

void APaddleOutdoorSample::SprayGrass(const FTransform& Pose, const FVector& Velocity, double Slide, double Dt, int32 Driver)
{
    const FVector P = Pose.GetLocation();
    const FVector Right = Pose.GetUnitAxis(EAxis::Y);
    const double Slip = Velocity.Dot(Right);
    const double Limit = APaddleArena::BankRadius + APaddleCar::HalfLength;
    if (Slide <= 0. || FMath::Abs(Slip) < 180. || Pose.GetUnitAxis(EAxis::Z).Z < .97
        || FMath::Abs(P.Z - APaddleCar::RideHeight) > 10.
        || FMath::Abs(P.X) > APaddleArena::HalfLength - Limit || FMath::Abs(P.Y) > APaddleArena::HalfWidth - Limit
        || FMath::Abs(P.X) + FMath::Abs(P.Y) > APaddleArena::HalfLength + APaddleArena::HalfWidth
            - APaddleArena::CornerCut - UE_SQRT_2 * Limit) return;

    double& Credit = SprayRemainder[Driver];
    Credit += FMath::Min(Dt, .05) * Slide * FMath::Min(72., FMath::Abs(Slip) * .09);
    while (Credit >= 1.)
    {
        Credit -= 1.;
        if (FlyingGrass.Num() >= GrassTransforms.Num()) continue;
        const double Side = GrassRandom.RandRange(0,1) ? 1. : -1.;
        FClipping& Piece = FlyingGrass.AddDefaulted_GetRef();
        Piece.Start = Pose.TransformPositionNoScale({-TreadOffset.X, Side * TreadOffset.Y, 0});
        Piece.Start.Z = 3.;
        Piece.Velocity = Velocity * .13 - Right * FMath::Sign(Slip) * GrassRandom.FRandRange(60,160);
        Piece.Velocity.Z = GrassRandom.FRandRange(90,185);
        Piece.Spin = GrassRandom.FRandRange(-24,24);
    }
}

void APaddleOutdoorSample::UpdateClippings(double Dt)
{
    if (FlyingGrass.IsEmpty() && !Clippings->IsVisible()) return;
    for (int32 I = FlyingGrass.Num()-1; I >= 0; --I)
    {
        FClipping& Piece = FlyingGrass[I];
        Piece.Age += Dt;
        const double T = Piece.Age;
        const FVector P = Piece.Start + Piece.Velocity*T + FVector(0,0,.5*GetWorld()->GetGravityZ()*T*T);
        if (P.Z <= 1. || T >= .42)
        {
            FlyingGrass.RemoveAtSwap(I, 1, EAllowShrinking::No);
            if (I < FlyingGrass.Num()) GrassTransforms[I] = GrassTransforms[FlyingGrass.Num()];
            continue;
        }
        const FQuat Rotation(FVector(0, .6, .8), Piece.Spin*(1.+T));
        const double Fade = FMath::Clamp((.42-T)*10.,0.,1.);
        GrassTransforms[I] = FTransform(Rotation, P, FVector(.045,.009,.004)*Fade);
    }
    Clippings->SetVisibility(!FlyingGrass.IsEmpty());
    if (FlyingGrass.IsEmpty()) return;
    for (int32 I = FlyingGrass.Num(); I < GrassTransforms.Num(); ++I)
        GrassTransforms[I].SetScale3D(FVector::ZeroVector);
    Clippings->BatchUpdateInstancesTransforms(0, GrassTransforms, true, true, true);
}

void APaddleOutdoorSample::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GetDetail().Environment == 2)
    {
        const double Time = GetWorld()->GetTimeSeconds();
        for (int32 I = 0; I < Crowd.Num() && !IsCoast() && GetStyle() != EPaddleVisualStyle::PocketLeague && GetStyle() != EPaddleVisualStyle::PaperValley; ++I)
            Crowd[I]->SetRelativeLocation(FVector(0, 0, 4 * FMath::Sin(Time * 2.4 + (IsScenic() ? 0 : I / 5))));
        if (Flames.Num() && Time >= NextFireUpdate)
        {
            NextFireUpdate = Time + 1./30.;
            for (int32 Layer=0; Layer<Flames.Num(); ++Layer)
            {
                TArray<FVector> Points = FlameRest[Layer];
                for (auto& V : Points)
                {
                    const double Weight = FMath::SmoothStep(540.,925.,V.Z);
                    const double Wave = 7.3*Time + V.X*.025 - V.Z*.013;
                    V.X += 17.*Weight*FMath::Sin(Wave);
                    V.Z += Weight*(22.*FMath::Sin(Wave*.73) + 10.*FMath::Sin(Wave*1.72));
                }
                Flames[Layer]->UpdateMeshSection_LinearColor(0,Points,{},{},{},{});
            }
        }
        UpdateFlags(Time);
        UpdateBirds(Time);
    }
    if (TurfMaterials.IsEmpty()) return;
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
    auto* Player = GetWorld()->GetFirstPlayerController();
    UpdateTurfContacts(Player ? Player->GetPawn() : nullptr);
    if (Grass && GetDetail().Grass && GetDetail().Environment > 0)
    {
        const APaddleCar* Cars[] = { Player ? Cast<APaddleCar>(Player->GetPawn()) : nullptr, Game ? Game->GetRivalCar() : Lan ? Lan->Cars[0].Get() : nullptr };
        for (int32 I=0; I<2; ++I)
        {
            const APaddleCar* Car = Cars[I];
            if (IsValid(Car) && !Car->IsHidden() && Car->IsDriving())
                SprayGrass(Car->GetActorTransform(), Car->GetVelocity(), Car->GetSlideBlend(), DeltaSeconds, I);
        }
        UpdateClippings(DeltaSeconds);
    }
}

void APaddleOutdoorSample::BuildStands()
{
    // At ceiling height the low sun reflects off the ground behind the stands.
    // Match the distant painted foothills with a low, constant unlit colour.
    const FLinearColor ForestFloor = IsDusk() ? SampleColor(21,32,63) : SampleColor(26,52,47);
    auto* Ground = AddBox({0,0,-94},{38000,38000,60},ForestFloor);
    if (!IsDusk()) PaddleVisuals::SetColor(*Ground, PaddleStadium::Material(PaddleStadium::EFinish::Meadow), SampleColor(62,95,63));
    else if (GlowMaterial) PaddleVisuals::SetColor(*Ground, GlowMaterial, ForestFloor);
    for (double Side : {-1.,1.})
    {
        for (double End : {-1.,1.}) BuildGrandstand(Side,End);
        // Steel ridgeline outside the camera clearance. No part participates in physics.
        for (int32 Bay=-3; Bay<=3; ++Bay)
        {
            const double X = 1580.*Bay;
            const double Height = 3270. + 140.*FMath::Cos(Bay*UE_PI);
            AddBox(StandPoint(Side,X,0,Height*.5),FVector(28,32,Height)*StandScale,Palette.Post);
            // Adjacent summits differ in height. Meet at a shared saddle so the
            // ends connect even when viewed from the wall or from above.
            const FVector Peak = StandPoint(Side,X,0,Height);
            for (double S : {-1.,1.})
            {
                const FVector Valley = StandPoint(Side,X+790*S,0,2850.);
                const FVector Span = Valley-Peak;
                AddBox((Peak+Valley)*.5,{Span.Size()+8.*StandScale,26*StandScale,22*StandScale},Palette.Post,Span.Rotation());
            }
        }
    }
    BuildLampHaze();
    RevealLamps(1);
    BuildTreeLine(TreeRadius);
}

void APaddleOutdoorSample::BuildVenue()
{
    BuildCableLid();
    if (IsScenic()) BuildScenery();
    else if (IsCoast()) BuildBreakwater();
    else BuildStands();
    BuildSky();
    if (GetStyle()==EPaddleVisualStyle::Totality) GoalShow->SetSky(*SkyInstance);
    if (!IsScenic() && !IsCoast()) SkyInstance->SetVectorParameterValue(TEXT("Aurora"),FLinearColor::Black);
    if (GetStyle()==EPaddleVisualStyle::AlpineDusk) GoalShow->SetAurora(*SkyInstance);
    Birds = PaddleVisuals::AddMesh(*this, {}, ColorMaterial, SampleColor(54,63,77));
    Birds->SetVisibility(false);
    if (IsDusk())
    {
#if WITH_EDITOR
        Cel = PreviewSurface<CelSurface>();
        if (!FParse::Param(FCommandLine::Get(),TEXT("NoSampleInk"))) Ink = PreviewSurface<InkSurface>();
#else
        Cel = LoadObject<UMaterial>(nullptr,*OutdoorPath(TEXT("M_DuskPaint")));
        Ink = LoadObject<UMaterial>(nullptr,*OutdoorPath(TEXT("M_Ink")));
#endif
    }
    else if (PaddleGraphics::HasGrass(GetStyle()) && !FParse::Param(FCommandLine::Get(),TEXT("NoSampleGrass"))) BuildGrass();
    SetWheelLayout(PaddleSkins::Equipped(GetWorld()).Layout);
    for (UMaterialInstanceDynamic* Material : TurfMaterials)
    {
        Material->SetVectorParameterValue(TEXT("Footprint"), FLinearColor(float(APaddleCar::HalfLength),
            float(APaddleCar::HalfWidth), float(APaddleBall::Radius * .85)));
    }
    if (!IsDusk())
    {
        auto* Player = GetWorld()->GetFirstPlayerController();
        UpdateTurfContacts(Player ? Player->GetPawn() : nullptr);
    }
}

void APaddleOutdoorSample::SetGrassContact(FName Name, const AActor* Actor, double Height, FName Axis)
{
    const bool bVisible = IsValid(Actor) && !Actor->IsHidden();
    const FVector P = bVisible ? Actor->GetActorLocation() : FVector(0,0,10000);
    FVector Forward = FVector::ForwardVector;
    if (bVisible && !Axis.IsNone())
    {
        Forward = Actor->GetActorForwardVector().GetSafeNormal2D();
        if (Forward.IsNearlyZero()) Forward = FVector::ForwardVector;
    }
    for (UMaterialInstanceDynamic* Material : TurfMaterials)
    {
        Material->SetVectorParameterValue(Name, FLinearColor(P.X,P.Y,P.Z-Height));
        if (!Axis.IsNone()) Material->SetVectorParameterValue(Axis, FLinearColor(Forward.X,Forward.Y,FrontTreadX));
    }
}

void APaddleOutdoorSample::UpdateTurfContacts(const AActor* Driver)
{
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto* Lan = GetWorld()->GetGameState<APaddleLanState>();
    if (IsValid(Driver)) PositionGrass(Driver->GetActorLocation());
    // Fade the four tyre marks when SHIFT-01 is upright, retaining soft body shade.
    const auto* Car = Cast<APaddleCar>(Driver);
    const double Clearance = Car && Car->IsShiftActive() ? 20. : 0.;
    SetGrassContact(TEXT("Blue"), Driver, APaddleCar::RideHeight - Clearance, TEXT("BlueAxis"));
    SetGrassContact(TEXT("Orange"), Game ? Game->GetRivalCar() : Lan ? Lan->Cars[0].Get() : nullptr, APaddleCar::RideHeight, TEXT("OrangeAxis"));
    SetGrassContact(TEXT("Orbit"), PaddleLan::LocalBall(GetWorld()), APaddleBall::Radius);
}

void APaddleOutdoorSample::SetWheelLayout(const FPaddleCarLayout& Layout)
{
    FrontTreadX = Layout.AxleX(1.) * APaddleCar::VisualScale;
    TreadOffset = FVector2D(-Layout.AxleX(-1.), Layout.TrackHalf) * APaddleCar::VisualScale;
    for (UMaterialInstanceDynamic* Material : TurfMaterials)
        Material->SetVectorParameterValue(TEXT("Bank"), FLinearColor(APaddleArena::BankRadius + 16., TreadOffset.X, TreadOffset.Y));
}

void APaddleOutdoorSample::FocusGrass(const AActor& Car)
{
    // The parked car and paused court swaps need tyre contact even while Tick is suspended.
    if (!TurfMaterials.IsEmpty()) UpdateTurfContacts(&Car);
}

void APaddleOutdoorSample::PositionGrass(const FVector& Position)
{
    if (!Grass) return;
    PatchCenter = FVector2D(Position);
    TurfPatch->SetWorldLocation(FVector(PatchCenter,0.));
    Grass->SetVectorParameterValue(TEXT("Patch"), FLinearColor(Position.X,Position.Y,GetDetail().Grass==2 ? 1520.f : 980.f));
}

void APaddleOutdoorSample::ApplyDetail(const FPaddleGraphicsDetail& Detail)
{
    Super::ApplyDetail(Detail);
    SkyInstance->SetVectorParameterValue(TEXT("Drift"), FLinearColor(Detail.Environment * .00048f,VenueFinish(),0));
    if (LampHaze)
    {
        LampHaze->SetVisibility(Detail.Environment > 0);
        HazeMaterial->SetVectorParameterValue(TEXT("Lamps"), FLinearColor(LastReveal, Detail.Environment * .085f, 0));
    }
    for (UPrimitiveComponent* Part : Crowd)
    {
        Part->SetVisibility(Detail.Environment > 0);
        if (Detail.Environment < 2) Part->SetRelativeLocation(FVector::ZeroVector);
    }
    UpdateFlags(Detail.Environment == 2 ? GetWorld()->GetTimeSeconds() : 0.);
    UpdateBirds(GetWorld()->GetTimeSeconds());
    for (int32 I=0; I<Forest.Num(); ++I) Forest[I]->SetVisibility(I<=Detail.Environment);
    if (Grass)
    {
        if (!Detail.Grass || !Detail.Environment)
        {
            FlyingGrass.Reset();
            SprayRemainder[0] = SprayRemainder[1] = 0.;
            Clippings->SetVisibility(false);
        }
        TurfPatch->SetVisibility(Detail.Grass>0);
        Grass->SetVectorParameterValue(TEXT("Density"), FLinearColor(Detail.Grass==2 ? 1.f : .4f,Detail.Environment * .5f,IsCoast() ? 0.f : 1.f));
        PositionGrass(FVector(PatchCenter,0.));
    }
}

TArray<FSoftObjectPath> APaddleOutdoorSample::RequiredAssets() const
{
    TArray<FSoftObjectPath> Paths;
#if !WITH_EDITOR
    using PaddleStadium::EFinish;
    Paths.Emplace(OutdoorPath(TEXT("T_StadiumGrain")));
    for (EFinish Finish : {EFinish::Metal, EFinish::Rubber, EFinish::Lens})
        Paths.Emplace(OutdoorPath(FinishName(Finish)));
    Paths.Emplace(OutdoorPath(SkyAsset()));
    Paths.Emplace(OutdoorPath(TEXT("M_Scenery")));
    Paths.Emplace(OutdoorPath(TEXT("M_ClubGlass")));
    Paths.Emplace(OutdoorPath(TEXT("M_MotorNet")));
    Paths.Emplace(OutdoorPath(TEXT("M_ClubBank")));
    if (GetStyle()==EPaddleVisualStyle::BlueHour) Paths.Emplace(OutdoorPath(TEXT("M_Humpback")));
    if (!IsCoast() && !IsScenic()) Paths.Emplace(OutdoorPath(TEXT("M_LampHaze")));
    if (IsDusk())
    {
        Paths.Emplace(OutdoorPath(TEXT("M_DuskPaint")));
        Paths.Emplace(OutdoorPath(TEXT("M_Ink")));
    }
    else
    {
        if (GetStyle() == EPaddleVisualStyle::Stadium)
        {
            for (EFinish Finish : {EFinish::Bank, EFinish::Timber, EFinish::Cloth, EFinish::Meadow, EFinish::Paint})
                Paths.Emplace(OutdoorPath(FinishName(Finish)));
        }
        Paths.Emplace(OutdoorPath(TEXT("T_StadiumSockets")));
        Paths.Emplace(OutdoorPath((IsCoast() || IsScenic()) ? TEXT("M_BreakwaterTurf") : TEXT("M_StadiumTurf")));
        if (PaddleGraphics::HasGrass(GetStyle())) Paths.Emplace(OutdoorPath(TEXT("M_CourtGrass")));
    }
#endif
    return Paths;
}

int32 UPaddleMaterialsCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    TGuardValue<bool> Cooking(bCookingCourts,true);
    auto SaveAsset = [](UObject* Asset)
    {
        const FString File = FPackageName::LongPackageNameToFilename(Asset->GetOutermost()->GetName(),
            FPackageName::GetAssetPackageExtension());
        FSavePackageArgs Save;
        Save.TopLevelFlags = RF_Public | RF_Standalone;
        return UPackage::SavePackage(Asset->GetOutermost(),Asset,*File,Save);
    };
    if (!SaveAsset(StadiumMap(false)) || !SaveAsset(StadiumMap(true))) return 1;
    for (int32 I=0; I<int32(PaddleStadium::EFinish::Count); ++I)
        if (!SaveAsset(FinishSurface(PaddleStadium::EFinish(I)))) return 1;
    for (auto Make : {&CelSurface,&InkSurface,&SkySurface,&CoastSurface,&VenueSurface,&CoastTurfSurface,&HazeSurface,&GrassSurface,&TurfSurface,&GraniteSurface,&ScenerySurface,&HumpbackSurface,&ClubGlassSurface,&MotorNetSurface,&ClubBankSurface})
        if (!SaveAsset(Make())) return 1;
    return 0;
#else
    return 1;
#endif
}

double APaddleOutdoorSample::ViewMargin(const FVector& Eye) const
{
    // Bound the near edge of the roof fascia (473 cm) and the widest lower branches.
    return FMath::Min(StandCenter - 473.*StandScale - FMath::Abs(Eye.Y), TreeRadius - 430.*StandScale - Eye.Size2D());
}

FPaddleSkinAssets APaddleOutdoorSample::MatchAssets() const
{
    return {ColorMaterial, GlowMaterial, CubeMesh, CylinderMesh, ConeMesh, SphereMesh, Cel, Ink};
}
