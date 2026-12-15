#include "PaddleCourtStyle.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleGameMode.h"
#include "PaddleSkins.h"
#include "PaddleVisuals.h"

#include "Engine/Texture2D.h"
#include "PaddleAlpineSky.h"
#include "Materials/Material.h"
#if WITH_EDITOR
#include "UObject/SavePackage.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#endif

namespace
{
    constexpr double StandCenter = APaddleArena::RecessHalfWidth + 500;
    constexpr double TreeRadius = 11300;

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

        void Output(EMaterialProperty Property, const TCHAR* Code,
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
            Material->GetExpressionInputForProperty(Property)->Connect(0, Shader);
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

void APaddleOutdoorSample::BuildLighting()
{
    const bool Dusk = IsDusk();
    Palette.Turf = Dusk ? SampleColor(22,107,94) : SampleColor(78,116,43);
    Palette.TurfLight = Dusk ? SampleColor(41,143,108) : SampleColor(106,141,55);
    Palette.Bank = Dusk ? SampleColor(47,54,93) : SampleColor(70,80,83);
    Palette.Apron = Palette.Bank;
    Palette.Post = Palette.Strand = Palette.LidRail = Dusk ? SampleColor(34,39,76) : SampleColor(74,83,86);
    Palette.Mint = SampleColor(54,151,255);
    Palette.Copper = SampleColor(255,123,30);

    auto Attach = [this](USceneComponent* Part)
    {
        AddInstanceComponent(Part);
        Part->SetupAttachment(GetRootComponent());
        Part->SetMobility(EComponentMobility::Movable);
    };
    auto* Sun = NewObject<UDirectionalLightComponent>(this);
    Attach(Sun);
    Sun->SetRelativeRotation(FRotator(-19,120,0));
    Sun->SetLightColor(Dusk ? SampleColor(255,174,124) : SampleColor(255,222,174));
    Sun->SetIntensity(Dusk ? 5.f : 6.5f);
    Sun->SetCastShadows(true);
    Sun->RegisterComponent();

    auto* Fill = NewObject<USkyLightComponent>(this);
    Attach(Fill);
    Fill->SetIntensity(Dusk ? 1.1f : 1.24f);
    Fill->SetLightColor(SampleColor(223,235,255));
    Fill->RegisterComponent();

    // Soft reflected light from the opposite touchline preserves body detail in the goal shadows.
    auto* Bounce = NewObject<UDirectionalLightComponent>(this);
    Attach(Bounce);
    Bounce->SetRelativeRotation(FRotator(-27,-60,0));
    Bounce->SetLightColor(SampleColor(202,225,255));
    Bounce->SetIntensity(Dusk ? .82f : 1.25f);
    Bounce->SetCastShadows(false);
    Bounce->SetSpecularScale(.15f);
    Bounce->RegisterComponent();

    auto* Exposure = NewObject<UPostProcessComponent>(this);
    Attach(Exposure);
    Exposure->bUnbound = true;
    auto& Settings = Exposure->Settings;
    Settings.bOverride_AutoExposureMethod = true;
    Settings.AutoExposureMethod = AEM_Manual;
    Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
    Settings.AutoExposureApplyPhysicalCameraExposure = false;
    Settings.bOverride_AutoExposureBias = true;
    Settings.AutoExposureBias = 0;
    Settings.bOverride_BloomIntensity = true;
    Settings.BloomIntensity = .18f;
    Exposure->RegisterComponent();
}

namespace
{
#if WITH_EDITOR
    UMaterial* SkySurface()
    {
        FSampleGraph Graph(TEXT("M_AlpineSky"));
        Graph.Material->bIsSky = true;
        Graph.Material->TwoSided = true;
        auto* Panorama = Graph.Node<UMaterialExpressionTextureSampleParameter2D>();
        Panorama->ParameterName = TEXT("SkyMap");
        Panorama->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/DefaultTexture.DefaultTexture"));
        Graph.Output(MP_EmissiveColor, TEXT("return Landscape.rgb * 1.28;"), {{TEXT("Landscape"),Panorama}});
        return Graph.Finish();
    }
#endif
}

void APaddleOutdoorSample::BuildSky()
{
    using namespace PaddleAlpineSky;
    // Two immutable panoramas, reused while toggling styles. The material instance keeps its map alive.
    static TWeakObjectPtr<UTexture2D> Maps[2];
    auto& Cached = Maps[IsDusk() ? 1 : 0];
    if (!Cached.IsValid())
    {
        auto Pixels = Paint(IsDusk());
        auto* Texture = UTexture2D::CreateTransient(Width, Height, PF_R8G8B8A8, NAME_None,
            TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Pixels.data()), Pixels.size()*sizeof(Pixel)));
        Texture->SRGB = true;
        Texture->AddressY = TA_Clamp;
        Texture->UpdateResource();
        Cached = Texture;
    }
#if WITH_EDITOR
    auto* SkyMaterial = PreviewSurface<SkySurface>();
#else
    auto* SkyMaterial = LoadObject<UMaterial>(nullptr,*OutdoorPath(TEXT("M_AlpineSky")));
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
            UV.Emplace(U,FMath::Min(1.,V*.5*Width/Height));
            if (I && J)
            {
                const int32 K = Vertices.Num()-1;
                Indices.Append({K-Columns-2,K-1,K,K-Columns-2,K,K-Columns-1});
            }
        }
    }
    auto* Dome = PaddleVisuals::AddMesh(*this, {}, SkyMaterial, FLinearColor::White);
    Dome->CreateMeshSection_LinearColor(0,Vertices,Indices,Normals,UV,{},{},false);
    auto* SkyInstance = Dome->CreateDynamicMaterialInstance(0, SkyMaterial);
    SkyInstance->SetTextureParameterValue(TEXT("SkyMap"), Cached.Get());
}

void APaddleOutdoorSample::BuildGrandstand(double Side, double End)
{
    // Mirrored bays flank both goal ends. Leave the corner open to the valley.
    const FLinearColor Frame = IsDusk() ? SampleColor(31,35,73) : SampleColor(42,52,61);
    const double Y = Side*StandCenter;
    const double X = End*2780;
    const auto Box = [&](double DX, double DY, double Z, double L, double W, double H, FLinearColor Color)
    {
        return AddBox({X+DX*End,Y+Side*DY,Z},{L,W,H},Color);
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
            const FVector Center(X+Seat*63,Y+Side*D,Z+81+Random.FRandRange(-6,6));
            Fans[Random.RandRange(0,3)].AddBox(Center,FQuat::Identity,{21,15,37});
            Fans[4].AddBox(Center+FVector(0,0,49),FQuat::Identity,{13,12,14});
        }
    }
    const FLinearColor Colors[] = {Palette.Copper,Palette.Mint,Palette.Chalk,SampleColor(108,99,132),SampleColor(209,154,112)};
    for (int32 I=0; I<5; ++I) Crowd.Add(PaddleVisuals::AddMesh(*this,Fans[I],ColorMaterial,Colors[I]));
    for (int32 Bay=-3; Bay<=3; ++Bay)
    {
        Box(Bay*820,960,598,30,30,1196,Frame);
        for (int32 Bulb=-2; Bulb<=2; ++Bulb)
        {
            auto* Lamp = Box(Bay*820+Bulb*58,-421,1135,42,38,34,Palette.Chalk);
            if (auto* Light = Lamp->CreateDynamicMaterialInstance(0, GlowMaterial)) Lamps.Add(Light);
        }
    }

    // Swiss cross on a square banner, visible from the pitch.
    Box(2390,10,1510,10,10,650,Frame);
    Banners.Add(Box(2200,10,1650,360,9,360,SampleColor(221,33,38)));
    Banners.Add(Box(2200,3,1650,220,7,66,FLinearColor::White));
    Banners.Add(Box(2200,2,1650,66,8,220,FLinearColor::White));
}

void APaddleOutdoorSample::RevealLamps(float Amount)
{
    if (FMath::IsNearlyEqual(Amount,LastReveal)) return;
    LastReveal = Amount;
    for (int32 Index = 0; Index < Lamps.Num(); ++Index)
    {
        const float Intensity = FMath::Clamp(Amount * 1.65f - (Index / 5 % 7) * .1f, 0.f, 1.f);
        Lamps[Index]->SetVectorParameterValue(TEXT("Color"), FLinearColor(7.f,3.8f,1.5f) * Intensity);
    }
}

// Broken tree line behind the goal. Batch the branch tiers by shade so the forest
// has three draw sections and never casts shadows through the enclosure.
void APaddleOutdoorSample::BuildTreeLine()
{
    PaddleVisuals::FMesh Trees[3];
    FRandomStream Random(728);
    for (int32 I=0; I<1220; ++I)
    {
        const double Angle = Random.FRandRange(-UE_PI,UE_PI);
        const double Distance = Random.FRandRange(TreeRadius,16900.);
        const double Height = Random.FRandRange(480,1190) + FMath::Abs(FMath::Sin(Angle))*980.;
        const FVector Center(Distance*FMath::Cos(Angle),Distance*FMath::Sin(Angle),-100);
        for (int32 Tier=0; Tier<6; ++Tier)
        {
            auto& Mesh = Trees[Random.RandRange(0,2)];
            const FVector Tip = Center + FVector(0,0,(.35+.13*Tier)*Height);
            FVector First, Previous;
            for (int32 J=0; J<=12; ++J)
            {
                const double A = J*UE_TWO_PI/12 + Tier*.27;
                const double Radius = (.153-.019*Tier)*Height*Random.FRandRange(.76f,1.2f);
                const FVector Point = J==12 ? First : Center + FVector(Radius*FMath::Cos(A),Radius*FMath::Sin(A),
                    (.03+.13*Tier)*Height + Random.FRandRange(-57,57));
                if (J==0) First = Point;
                else Mesh.AddTriangle(Previous,Point,Tip);
                Previous = Point;
            }
        }
    }
    const FLinearColor Fir[] = {SampleColor(27,56,48),SampleColor(45,76,62),SampleColor(68,95,71)};
    const FLinearColor Blue[] = {SampleColor(21,37,77),SampleColor(26,55,92),SampleColor(47,76,109)};
    for (int32 I=0; I<3; ++I) Forest.Add(PaddleVisuals::AddMesh(*this,Trees[I],ColorMaterial,IsDusk() ? Blue[I] : Fir[I]));
}

#if WITH_EDITOR
static UMaterial* GrassSurface()
{
    FSampleGraph Graph(TEXT("M_CourtGrass"));
    Graph.Material->TwoSided = true;
    Graph.Output(MP_BaseColor,TEXT("return lerp(float3(.08,.15,.024),float3(.25,.38,.07),BladeUV.x);"),
        {{TEXT("BladeUV"),Graph.UV(0)}});
    // A sliding 32 m window of blades. Wrap the roots in world coordinates, so moving
    // the window never moves a visible blade. Shrink the outside ring before recycling it.
    Graph.Output(MP_EmissiveColor,TEXT("return float3(.018,.034,.005) * BladeUV.x;"),
        {{TEXT("BladeUV"),Graph.UV(0)}});
    Graph.Output(MP_WorldPositionOffset, TEXT(R"(
        float2 localRoot = (frac((RootXY-WindowCenter.xy)/3200.+.5)-.5)*3200.;
        float2 worldRoot = localRoot + WindowCenter.xy;
        float2 p = abs(worldRoot);
        float edge = min(7280.-p.x,min(5744.-p.y,11490.-p.x-p.y));
        float stripe = fmod(floor((worldRoot.x+7680.)/1280.),2.);
        float coverage = saturate((WindowCenter.z-length(localRoot))/300.) * saturate(edge/45.);
        float mark = min(abs(length(p)-515.),abs(length(p)-565.));
        if (mark<14. || p.x<7. || BladeUV.x>Density.x) coverage=0.;
        float2 offset = float2(0,0);
        float sink = 0;
        float3 movers[3] = { BluePos.rgb, OrangePos.rgb, BallPos.rgb };
        for(int i=0;i<3;i++){
            float2 d = worldRoot - movers[i].xy;
            float range = i==2 ? 55.0 : 105.0;
            float contact = saturate(1.-length(d)/range)*saturate(1.-movers[i].z/40.);
            offset += d/max(1.,length(d))*contact*6.;
            sink = max(sink,contact);
        }
        float dz = stripe - (1.-coverage)*9. - sink*4.*BladeUV.y;
        return float3(localRoot-RootXY + offset*BladeUV.y, dz);
    )"), {{TEXT("Density"),Graph.Parameter(TEXT("Density"))}, {TEXT("WindowCenter"),Graph.Parameter(TEXT("Patch"))}, {TEXT("RootXY"),Graph.UV(1)}, {TEXT("BladeUV"),Graph.UV(0)},
        {TEXT("BluePos"),Graph.Parameter(TEXT("Blue"))}, {TEXT("OrangePos"),Graph.Parameter(TEXT("Orange"))},
        {TEXT("BallPos"),Graph.Parameter(TEXT("Orbit"))}});
    return Graph.Finish(false);
}
#endif

void APaddleOutdoorSample::BuildGrass()
{
#if WITH_EDITOR
    auto* Surface = PreviewSurface<GrassSurface>();
#else
    auto* Surface = LoadObject<UMaterial>(nullptr,*OutdoorPath(TEXT("M_CourtGrass")));
#endif
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> Blade, Roots;
    TArray<int32> Indices;
    FRandomStream Random(819);
    // A fixed vertex budget independent of court area.
    for (int32 I=0; I<165000; ++I)
    {
        const FVector2D Root(Random.FRandRange(-1600,1600),Random.FRandRange(-1600,1600));
        const double Angle = Random.FRand()*UE_TWO_PI;
        const FVector Across(FMath::Cos(Angle)*.72,FMath::Sin(Angle)*.72,0);
        const FVector Base(Root,0.);
        const int32 K = Vertices.Num();
        Vertices.Append({Base-Across,Base+Across,Base+FVector(-Across.Y*3,Across.X*3,Random.FRandRange(2.4f,4.1f))});
        const float Tone = Random.FRandRange(.44f,1.f);
        Blade.Append({{Tone,0},{Tone,0},{Tone,1}});
        Roots.Append({Root,Root,Root});
        Normals.Append({FVector::UpVector,FVector::UpVector,FVector::UpVector});
        Indices.Append({K,K+1,K+2});
    }
    auto* Patch = PaddleVisuals::AddMesh(*this,{},Surface,FLinearColor::White);
    Patch->CreateMeshSection_LinearColor(0,Vertices,Indices,Normals,Blade,Roots,{},{},{},{},false);
    TurfPatch = Patch;
    Patch->SetBoundsScale(1.05f);
    Grass = Patch->CreateDynamicMaterialInstance(0,Surface);
    FocusGrass(FVector(-2100,0,0));
}

void APaddleOutdoorSample::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GetDetail().Environment == 2)
    {
        const double Time = GetWorld()->GetTimeSeconds();
        for (int32 I = 0; I < Crowd.Num(); ++I)
            Crowd[I]->SetRelativeLocation(FVector(0, 0, 4 * FMath::Sin(Time * 2.4 + I / 5)));
        for (int32 I = 0; I < Banners.Num(); ++I)
        {
            const double Wave = FMath::Sin(Time * 1.8 + I / 3);
            // The banner meshes share a centre. Keep the cross against the fabric.
            Banners[I]->SetRelativeRotation(FRotator(2.5 * Wave, 6 * Wave, 0));
        }
    }
    if (!Grass) return;
    auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>();
    auto* Player = GetWorld()->GetFirstPlayerController();
    const auto Set = [this](FName Name, const AActor* Actor, double Height)
    {
        FVector P = IsValid(Actor) ? Actor->GetActorLocation() : FVector(0,0,10000);
        Grass->SetVectorParameterValue(Name,FLinearColor(P.X,P.Y,P.Z-Height));
    };
    if (Player && Player->GetPawn()) FocusGrass(Player->GetPawn()->GetActorLocation());
    Set(TEXT("Blue"),Player ? Player->GetPawn() : nullptr,APaddleCar::RideHeight);
    Set(TEXT("Orange"),Game ? Game->GetBot() : nullptr,APaddleCar::RideHeight);
    Set(TEXT("Orbit"),Game ? Game->GetBall() : nullptr,APaddleBall::Radius);
}

void APaddleOutdoorSample::BuildVenue()
{
    BuildCableLid();
    AddBox({0,0,-94},{38000,38000,60},Palette.Turf);
    for (double Side : {-1.,1.})
    {
        for (double End : {-1.,1.}) BuildGrandstand(Side,End);
        // Steel ridgeline outside the camera clearance. No part participates in physics.
        for (int32 Bay=-3; Bay<=3; ++Bay)
        {
            const double X = 1580.*Bay;
            const double Height = 3270. + 140.*FMath::Cos(Bay*UE_PI);
            AddBox({X,Side*StandCenter,Height*.5},{28,32,Height},Palette.Post);
            for (double S : {-1.,1.})
                AddBox({X+395*S,Side*StandCenter,Height-141},{848,26,22},Palette.Post,
                    FRotator(-S*19.65,0,0));
        }
    }
    for (UPrimitiveComponent* Part : Banners) Part->SetMobility(EComponentMobility::Movable);
    RevealLamps(1);
    BuildTreeLine();
    BuildSky();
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
    else if (!FParse::Param(FCommandLine::Get(),TEXT("NoSampleGrass"))) BuildGrass();
}

void APaddleOutdoorSample::FocusGrass(const FVector& Position)
{
    if (!Grass) return;
    PatchCenter = FVector2D(Position);
    TurfPatch->SetWorldLocation(FVector(PatchCenter,0.));
    Grass->SetVectorParameterValue(TEXT("Patch"), FLinearColor(Position.X,Position.Y,GetDetail().Grass==2 ? 1520.f : 980.f));
}

void APaddleOutdoorSample::ApplyDetail(const FPaddleGraphicsDetail& Detail)
{
    Super::ApplyDetail(Detail);
    for (UPrimitiveComponent* Part : Crowd)
    {
        Part->SetVisibility(Detail.Environment > 0);
        if (Detail.Environment < 2) Part->SetRelativeLocation(FVector::ZeroVector);
    }
    if (Detail.Environment < 2)
        for (UPrimitiveComponent* Part : Banners) Part->SetRelativeRotation(FRotator::ZeroRotator);
    for (int32 I=0; I<Forest.Num(); ++I) Forest[I]->SetVisibility(I<=Detail.Environment);
    if (Grass)
    {
        TurfPatch->SetVisibility(Detail.Grass>0);
        Grass->SetVectorParameterValue(TEXT("Density"), FLinearColor(Detail.Grass==2 ? 1.f : .66f,0,0));
        FocusGrass(FVector(PatchCenter,0.));
    }
}

TArray<FSoftObjectPath> APaddleOutdoorSample::RequiredAssets() const
{
    TArray<FSoftObjectPath> Paths;
#if !WITH_EDITOR
    Paths.Emplace(OutdoorPath(TEXT("M_AlpineSky")));
    if (IsDusk())
    {
        Paths.Emplace(OutdoorPath(TEXT("M_DuskPaint")));
        Paths.Emplace(OutdoorPath(TEXT("M_Ink")));
    }
    else Paths.Emplace(OutdoorPath(TEXT("M_CourtGrass")));
#endif
    return Paths;
}

int32 UPaddleMaterialsCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    TGuardValue<bool> Cooking(bCookingCourts,true);
    for (auto Make : {&CelSurface,&InkSurface,&SkySurface,&GrassSurface})
    {
        UMaterial* Mat = Make();
        const FString File = FPackageName::LongPackageNameToFilename(Mat->GetOutermost()->GetName(),
            FPackageName::GetAssetPackageExtension());
        FSavePackageArgs Save;
        Save.TopLevelFlags = RF_Public | RF_Standalone;
        if (!UPackage::SavePackage(Mat->GetOutermost(),Mat,*File,Save)) return 1;
    }
    return 0;
#else
    return 1;
#endif
}

double APaddleOutdoorSample::ViewMargin(const FVector& Eye) const
{
    // Bound the near edge of the roof fascia (473 cm) and the widest lower branches.
    return FMath::Min(StandCenter - 473. - FMath::Abs(Eye.Y), TreeRadius - 430. - Eye.Size2D());
}

FPaddleSkinAssets APaddleOutdoorSample::MatchAssets() const
{
    return {ColorMaterial, GlowMaterial, CubeMesh, CylinderMesh, ConeMesh, SphereMesh, Cel, Ink};
}
