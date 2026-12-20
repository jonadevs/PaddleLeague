#include "PaddleCourtStyle.h"

#include "Algo/BinarySearch.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"
#include "PaddleArena.h"
#include "PaddleCar.h"
#include "PaddleBall.h"
#include "Engine/World.h"
#include "PaddleVisuals.h"
#include "PaddleStadiumMaterials.h"
#include "PaddleClubFinish.h"
#include "PaddleGoalShow.h"
#include "PaddleLan.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogPaddleStyle, Log, All);

namespace
{
    using namespace PaddleCourtGeometry;
    constexpr double HalfLength = APaddleArena::HalfLength;
    constexpr double HalfWidth = APaddleArena::HalfWidth;
    constexpr double GoalHeight = APaddleArena::GoalHeight;
    constexpr double GoalDepth = APaddleArena::GoalDepth;
    constexpr double RoofHeight = APaddleArena::RoofHeight;
    constexpr double CornerCut = APaddleArena::CornerCut;
}

bool APaddleCourtStyle::Swap(EPaddleVisualStyle NewStyle, const FPaddleGraphicsDetail& Detail,
    APaddleArena* Arena, TObjectPtr<APaddleCourtStyle>& Active, APaddleCar* Blue, APaddleCar* Orange, APaddleBall* Ball)
{
    const TSubclassOf<APaddleCourtStyle> Class = APaddleCourtStyle::ClassFor(NewStyle);
    if (!Class || !IsValid(Arena)) return false;

    // 1. Build the new style hidden. If anything is missing, the current one stays as it is.
    FActorSpawnParameters SpawnParameters;
    SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    APaddleCourtStyle* Next = Arena->GetWorld()->SpawnActor<APaddleCourtStyle>(Class, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParameters);
    if (!Next) return false;
    if (!Next->Build(*Arena, Detail))
    {
        Next->Destroy();
        return false;
    }

    // 2. Hand over: the old fade puts every part back to opaque, the new style shows and its fade takes over,
    // the cars and the ball take its skins, and the old style goes. Arena, bodies, pads and match are untouched.
    APaddleCourtStyle* Previous = Active.Get();
    if (IsValid(Previous))
    {
        Previous->GetSightFade().Restore();
        Previous->SetActorHiddenInGame(true);
    }
    Active = Next;
    Next->Activate();
    for (APaddleCar* Car : {Blue, Orange})
    {
        if (IsValid(Car) && Car->HasActorBegunPlay()) Next->SkinCar(*Car, Car->IsOrange());
    }
    if (IsValid(Ball) && Ball->HasActorBegunPlay()) Next->SkinBall(*Ball);
    if (IsValid(Previous)) Previous->Destroy();
    return true;
}

const TCHAR* PaddleStyle::GetName(EPaddleVisualStyle Style)
{
    switch (Style)
    {
    case EPaddleVisualStyle::Stadium: return TEXT("Stadium");
    case EPaddleVisualStyle::Classic: return TEXT("Classic");
    case EPaddleVisualStyle::AlpineDusk: return TEXT("Alpine Dusk");
    case EPaddleVisualStyle::Breakwater: return TEXT("Breakwater");
    case EPaddleVisualStyle::Cove: return TEXT("Cove");
    case EPaddleVisualStyle::Glasshouse: return TEXT("Glasshouse");
    case EPaddleVisualStyle::PocketLeague: return TEXT("Pocket League");
    case EPaddleVisualStyle::Soundcheck: return TEXT("Soundcheck");
    case EPaddleVisualStyle::BlueHour: return TEXT("Blue Hour");
    case EPaddleVisualStyle::Kiln: return TEXT("Kiln");
    case EPaddleVisualStyle::PaperValley: return TEXT("Paper Valley");
    case EPaddleVisualStyle::NightMail: return TEXT("Night Mail");
    case EPaddleVisualStyle::Totality: return TEXT("Totality");
    default: return TEXT("Unknown");
    }
}

bool PaddleStyle::Parse(const FString& Text, EPaddleVisualStyle& OutStyle)
{
    const FString Name = Text.TrimStartAndEnd().Replace(TEXT(" "), TEXT(""));
    const FString Key = Name.Equals(TEXT("Alpine"), ESearchCase::IgnoreCase) ? TEXT("AlpineDusk") : Name;
    for (uint8 I = 0; I < uint8(EPaddleVisualStyle::Count); ++I)
    {
        const auto Style = static_cast<EPaddleVisualStyle>(I);
        if (Key.Equals(FString(GetName(Style)).Replace(TEXT(" "), TEXT("")), ESearchCase::IgnoreCase))
        {
            OutStyle = Style;
            return true;
        }
    }
    return false;
}

#if WITH_DEV_AUTOMATION_TESTS
FSoftObjectPath APaddleCourtStyle::ForcedMissingAsset;
#endif

APaddleCourtStyle::APaddleCourtStyle()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("StyleOrigin")));
    GetRootComponent()->SetMobility(EComponentMobility::Static);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    CubeMesh = Cube.Object;
    ColorMaterial = PaddleVisuals::FindColorMaterial();
    GlowMaterial = PaddleVisuals::FindGlowMaterial();
    SightFade.SetFadeMaterial(PaddleVisuals::FindFadeMaterial());
}

TSubclassOf<APaddleCourtStyle> APaddleCourtStyle::ClassFor(EPaddleVisualStyle Style)
{
    switch (Style)
    {
    case EPaddleVisualStyle::Classic: return APaddleStyleClassic::StaticClass();
    case EPaddleVisualStyle::Stadium: return APaddleStadiumSample::StaticClass();
    case EPaddleVisualStyle::AlpineDusk: return APaddleDuskSample::StaticClass();
    case EPaddleVisualStyle::Breakwater: return APaddleBreakwater::StaticClass();
    case EPaddleVisualStyle::Cove: return APaddleCove::StaticClass();
    case EPaddleVisualStyle::Glasshouse: return APaddleGlasshouse::StaticClass();
    case EPaddleVisualStyle::PocketLeague: return APaddlePocketLeague::StaticClass();
    case EPaddleVisualStyle::Soundcheck: return APaddleSoundcheck::StaticClass();
    case EPaddleVisualStyle::BlueHour: return APaddleBlueHour::StaticClass();
    case EPaddleVisualStyle::Kiln: return APaddleKiln::StaticClass();
    case EPaddleVisualStyle::PaperValley: return APaddlePaperValley::StaticClass();
    case EPaddleVisualStyle::NightMail: return APaddleNightMail::StaticClass();
    case EPaddleVisualStyle::Totality: return APaddleTotality::StaticClass();
    default: return nullptr;
    }
}

bool APaddleCourtStyle::Build(APaddleArena& InCourt, const FPaddleGraphicsDetail& Detail)
{
    SetActorHiddenInGame(true);
    TArray<FSoftObjectPath> Assets = RequiredAssets();
#if WITH_DEV_AUTOMATION_TESTS
    if (ForcedMissingAsset.IsValid()) Assets.Add(ForcedMissingAsset);
#endif
    for (const FSoftObjectPath& Path : Assets)
    {
        // Check the package first, so a missing asset is a clean failure rather than a loader warning.
        if (!FPackageName::DoesPackageExist(Path.GetLongPackageName()) || !Path.TryLoad())
        {
            UE_LOG(LogPaddleStyle, Warning, TEXT("Couldn't load %s for the %s style"), *Path.ToString(), PaddleStyle::GetName(GetStyle()));
            return false;
        }
    }
    if (!LoadScenery()) return false;
    Court = &InCourt;
    GraphicsDetail = Detail;
    BuildLighting();
    // Keep fine cable lines and ball seams readable at every quality level.
    // A menu camera can still opt into its own focus distance.
    auto* Post = NewObject<UPostProcessComponent>(this);
    Post->SetupAttachment(GetRootComponent());
    Post->bUnbound = true;
    auto& Settings = Post->Settings;
    Settings.bOverride_BloomIntensity = true;
    Settings.BloomIntensity = .18f;
    Settings.bOverride_LensFlareIntensity = true;
    Settings.LensFlareIntensity = .035f;
    Settings.bOverride_FilmGrainIntensity = true;
    Settings.FilmGrainIntensity = 0.f;
    Settings.bOverride_DepthOfFieldFocalDistance = true;
    Settings.DepthOfFieldFocalDistance = 0.f;
    if (GetStyle() != EPaddleVisualStyle::Classic)
    {
        Settings.bOverride_AutoExposureMethod = true;
        Settings.AutoExposureMethod = AEM_Manual;
        Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
        Settings.AutoExposureApplyPhysicalCameraExposure = false;
        Settings.bOverride_AutoExposureBias = true;
        Settings.AutoExposureBias = 0;
    }
    Post->RegisterComponent();
    if (PaddleStyle::HasGoalShow(GetStyle()))
        GoalShow = MakeShared<FPaddleGoalShow>();
    BuildCourt();
    BuildVenue();
    if (GoalShow) GoalShow->Build(*this, ClubGlass, ColorMaterial, GlowMaterial);
    BuildPads();
    ApplyDetail(Detail);
    SyncPads();
    return true;
}

void APaddleCourtStyle::Activate()
{
    SetActorHiddenInGame(false);
}

void APaddleCourtStyle::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GoalShow) GoalShow->Tick(*GetWorld());
    if (ClubGlass)
    {
        const auto* Ball = PaddleLan::LocalBall(GetWorld());
        const FVector P = IsValid(Ball) ? Ball->GetActorLocation() : FVector::ZeroVector;
        ClubGlass->SetVectorParameterValue(TEXT("BallPosition"), FLinearColor(P.X,P.Y,P.Z));
    }
    SyncPads();
}

void APaddleCourtStyle::SyncPads()
{
    if (!Court) return;
    for (int32 Index = 0; Index < PadIndicators.Num() && Index < Court->NumBoostPads(); ++Index)
    {
        PadIndicators[Index]->SetVisibility(Court->IsPadAvailable(Index));
    }
}

void APaddleCourtStyle::BuildPads()
{
    using namespace PaddleStadium;
    using PaddleVisuals::FMesh;
    // Classic can still serve as the fallback court if a cooked finish is missing.
    auto* Glass = Material(EFinish::Lens);
    if (!Glass) Glass = GlowMaterial ? GlowMaterial.Get() : ColorMaterial.Get();

    // Batch the sockets by finish. Each charge switches off as a single mesh.
    FMesh Rubber, Alloy, Recess, Engraving;
    for (const auto& Spot : PaddleCourtGeometry::BoostPadLayout())
    {
        const double Radius = PadRadius(Spot.bLarge);
        const FVector Origin(Spot.Position,0.);
        FMesh Amber, Lens;
        constexpr int32 Segments = 64;
        for (int32 I=0; I<Segments; ++I)
        {
            auto Axis = [](int32 K)
            {
                const double Angle = K*UE_TWO_PI/Segments;
                return FVector(FMath::Cos(Angle),FMath::Sin(Angle),0);
            };
            const FVector A = Axis(I), B = Axis(I+1);
            // Revolve the profile from the grass towards the centre. The
            // radiused lip and undercut catch highlights at chase height.
            auto Band = [&](FMesh& Mesh, double Outer, double From, double Inner, double To)
            {
                const FVector P = Origin+FVector(0,0,From), Q = Origin+FVector(0,0,To);
                if (Inner==0.) Mesh.AddTriangle(P+A*Outer,P+B*Outer,Q);
                else Mesh.AddFace(P+A*Outer,P+B*Outer,Q+B*Inner,Q+A*Inner);
            };
            Band(Rubber,Radius,0,Radius-2,3);
            Band(Rubber,Radius-2,3,Radius-6,5);
            Band(Alloy,Radius-6,5,Radius-9,6.6);
            Band(Alloy,Radius-9,6.6,Radius-14,6.8);
            Band(Alloy,Radius-14,6.8,Radius-16,5.6);
            Band(Recess,Radius-16,5.6,Radius-19,3.8);
            Band(Rubber,Radius-19,3.8,0,3.8);
            if (I%8==0) Band(Engraving,Radius-9,6.91,Radius-14,6.91);
            // Satin grooves are visible even when the light is out.
            if (I%16>=2 && I%16<14)
            {
                Band(Recess,Radius-34,4.0,Radius-41,4.0);
                Band(Engraving,Radius-34,4.1,Radius-35.5,4.1);
            }
            Band(Amber,Radius-20,4.2,Radius-22,5.2);
            Band(Lens,Radius-22,5.2,Radius-27,5.2);
            Band(Amber,Radius-27,5.2,Radius-29,4.2);
            if (Spot.bLarge)
            {
                Band(Alloy,99,4,94,5);
                Band(Amber,90,4.3,78,4.3);
                Band(Lens,87,4.6,82,4.6);
                Band(Recess,65,4,55,7);
                Band(Amber,52,7,43,9);
                // Suspended rounded beacon with a pale glass waist.
                for (int32 J=-8; J<8; ++J)
                {
                    const double U = J*UE_PI/16, V = (J+1)*UE_PI/16;
                    const double R0 = J==-8 ? 0. : 39.*FMath::Cos(U);
                    const double R1 = J==7 ? 0. : 39.*FMath::Cos(V);
                    auto& Shell = J==-1 || J==0 ? Lens : Amber;
                    if (J==-8)
                    {
                        const FVector Edge = Origin+FVector(0,0,71.+39.*FMath::Sin(V));
                        Shell.AddTriangle(Origin+FVector(0,0,32.),Edge+B*R1,Edge+A*R1);
                    }
                    else Band(Shell,R0,71.+39.*FMath::Sin(U),R1,71.+39.*FMath::Sin(V));
                }
            }
            else
            {
                Band(Alloy,48,4.,44,5.8);
                Band(Amber,43,5.6,35,9);
                Band(Lens,35,9,30,10.6);
                Band(Amber,30,10.6,27,11.3);
                Band(Lens,27,11.3,17,13.4);
                Band(Lens,17,13.4,0,14.);
            }
        }
        auto* Indicator = PaddleVisuals::AddMesh(*this,Amber,Glass,FLinearColor(1.58f,.39f,.016f));
        Lens.WriteTo(*Indicator,false,1);
        PaddleVisuals::SetColor(*Indicator,Glass,FLinearColor(2.45f,1.24f,.24f),1);
        PadIndicators.Add(Indicator);
    }
    auto Part = [&](const FMesh& Mesh, EFinish Finish, FColor Color)
    {
        auto* Surface = Material(Finish);
        PaddleVisuals::AddMesh(*this,Mesh,Surface ? Surface : ColorMaterial.Get(),FLinearColor::FromSRGBColor(Color));
    };
    Part(Rubber,EFinish::Rubber,{45,52,55});
    Part(Alloy,EFinish::Metal,{172,162,136});
    Part(Recess,EFinish::Rubber,{23,27,34});
    Part(Engraving,EFinish::Metal,{66,64,59});
}

void APaddleCourtStyle::AddTurf(const PaddleVisuals::FMesh& Mesh, const FLinearColor& Color)
{
    PaddleScenery::Add(*this,Mesh,ColorMaterial,Color,PaddleScenery::EFinish::Rubber);
}

void APaddleCourtStyle::BuildCourt()
{
    const auto Finish = PaddleClub::Finish(GetStyle());
    auto* Glass = PaddleScenery::ClubGlassMaterial();
    auto* ClubBank = PaddleScenery::ClubBankMaterial();
    if (Glass && ClubBank && PaddleScenery::MotorNetMaterial())
    {
        ClubGlass = UMaterialInstanceDynamic::Create(Glass,this);
        ClubGlass->SetVectorParameterValue(TEXT("Color"),PaddleClub::Linear(Finish.Glass)*1.62f);
        ClubGlass->SetVectorParameterValue(TEXT("Fittings"),FLinearColor(float(Finish.Joint),Finish.ThreadWidth,
            GetStyle()==EPaddleVisualStyle::Breakwater ? 1.f : 0.f));
    }
    constexpr int32 StripeCount = 12;
    const FPaddleStylePalette& P = Palette;
    const auto Walls = WallSegments(Court->GetMap());

    // The apron: the floor beyond the cables out to the recessed walls (and past them, so no edge is ever seen).
    // It sits a centimetre under the turf, so the turf covers it everywhere inside.
    auto* Apron = AddBox(FVector(0, 0, -31), FVector(2 * (APaddleArena::RecessHalfLength + 200), 2 * (APaddleArena::RecessHalfWidth + 200), 60), P.Apron);
    // Keep the strip in front of the trees free of the low sun's reflection too.
    if (GetStyle()==EPaddleVisualStyle::Stadium)
        PaddleVisuals::SetColor(*Apron,PaddleStadium::Material(PaddleStadium::EFinish::Meadow),FLinearColor::FromSRGBColor(FColor(62,95,63)));
    else if (GetStyle() != EPaddleVisualStyle::Classic && GlowMaterial)
        PaddleVisuals::SetColor(*Apron, GlowMaterial, P.Apron * .55f);
    // The turf follows the playing outline, so no turf shows in the corners beyond the diagonal walls.
    {
        const TArray<FHalfPlane> Outline = CourtPlanes();
        const auto Floor = [&](PaddleVisuals::FMesh& Mesh, const TArray<FVector2D>& Polygon, double Height)
        {
            for (int32 Index = 1; Index + 1 < Polygon.Num(); ++Index)
            {
                Mesh.AddTriangle(FVector(Polygon[0], Height), FVector(Polygon[Index], Height), FVector(Polygon[Index + 1], Height));
            }
        };
        PaddleVisuals::FMesh Base, Light;
        // Keep adjacent Stadium bands flush so the bank toe stays continuous.
        const bool bFlush = GetStyle()==EPaddleVisualStyle::Stadium;
        if (!bFlush) Floor(Base, ClipPolygon({{-HalfLength, -HalfWidth}, {HalfLength, -HalfWidth}, {HalfLength, HalfWidth}, {-HalfLength, HalfWidth}}, Outline), 0.0);
        // Raised pockets have their own floor above the pitch.
        for (const FWallSegment& Wall : Walls)
        {
            if (!Wall.bGoalLine || Wall.Goal.Base > 0) continue;
            const double Near = Wall.A.X > 0.0 ? HalfLength : -HalfLength - GoalDepth;
            const double Far = Near + GoalDepth;
            const double Left = Wall.Goal.CenterY - Wall.Goal.HalfWidth;
            const double Right = Wall.Goal.CenterY + Wall.Goal.HalfWidth;
            Floor(Base, {{Near, Left}, {Far, Left}, {Far, Right}, {Near, Right}}, 0.0);
        }
        // Polygons run counter clockwise seen from above, so the faces look up.
        const double StripeSpan = 2 * HalfLength / StripeCount;
        for (int32 Index = bFlush ? 0 : 1; Index < StripeCount; Index += bFlush ? 1 : 2)
        {
            const double From = -HalfLength + Index * StripeSpan;
            Floor(Index%2 ? Light : Base, ClipPolygon({{From, -HalfWidth}, {From + StripeSpan, -HalfWidth}, {From + StripeSpan, HalfWidth}, {From, HalfWidth}}, Outline), bFlush ? 0. : 1.);
        }
        AddTurf(Base, P.Turf);
        AddTurf(Light, P.TurfLight);
    }

    struct FBankPaint
    {
        PaddleVisuals::FMesh Rail, Copper, Mint, Ticks;
        PaddleVisuals::FMesh& Line(const FWallSegment& Wall)
        {
            return Wall.bGoalLine ? (Wall.A.X > 0.0 ? Copper : Mint) : Rail;
        }
    };
    FBankPaint Lower, Upper;
    FCableSpec Turn;
    for (const FWallSegment& Wall : Walls)
    {
        const double BaseZ = Wall.Goal.Base;
        const FVector2D& A = Wall.A;
        const FVector2D& B = Wall.B;
        // Fade patches two bays wide, split at the top of the goal frame and below the upper trim.
        // Each goal end adds three columns across the goal and splits the pocket from its mouth.
        const FVector2D Along = (B - A).GetSafeNormal();
        const auto Position = [&](const FVector2D& Point) { return FVector2D::DotProduct(Point - A, Along); };
        const auto AddBayCuts = [](double From, double To, TArray<double>& Cuts)
        {
            const int32 Bays = FMath::Max(1, FMath::RoundToInt((To - From) / 460.0));
            for (int32 Bay = 2; Bay < Bays - 1; Bay += 2) Cuts.Add(FMath::Lerp(From, To, static_cast<double>(Bay) / Bays));
        };
        TArray<double> Columns;
        if (Wall.bGoalLine)
        {
            AddBayCuts(0.0, Position(Wall.PostA), Columns);
            AddBayCuts(Position(Wall.PostB), (B - A).Size(), Columns);
            const double W = Wall.Goal.HalfWidth;
            const double Split = Wall.Goal.CenterY == 0. ? W / 3. : 0.;
            for (const double Across : {W + 46.0, Split, -Split, -W - 46.0})
            {
                Columns.AddUnique(Position(FVector2D(A.X, Wall.Goal.CenterY + Across)));
            }
        }
        else
        {
            AddBayCuts(0.0, (B - A).Size(), Columns);
        }
        Grid = MakeWallGrid(A, B, Columns);
        if (Wall.bGoalLine)
        {
            Grid->Cuts[1] = {-640.0, -20.0};
            // The threshold must not fade the lintel when sight lines pass through an empty goal.
            Grid->Cuts[2] = {BaseZ + GoalHeight, BaseZ + WallHeight, 2000.0};
            if (BaseZ > 0) Grid->Cuts[2].Insert(BaseZ, 0);
        }

        // Where the cable plane stands: a few centimetres into the wall, mitred like the banks.
        const auto Plane = [](const FVector2D& Point, const FVector2D& Mitre) { return Point + Mitre * (WallThickness * 0.5 - CableSetback); };
        const FLinearColor& Trim = Wall.bGoalLine ? (A.X > 0.0 ? P.Copper : P.Mint) : P.Rail;
        PaddleVisuals::FMesh& LineMesh = Lower.Line(Wall);
        // The line along the bank and its distance marks, on the ceiling bank and the floor bank.
        AddBankLine(Upper.Line(Wall), Upper.Ticks, A, B, Wall.InsetA, Wall.InsetB, true);
        if (Wall.bGoalLine)
        {
            if (BaseZ > 0)
            {
                AddBankLine(LineMesh, Lower.Ticks, A, B, Wall.InsetA, Wall.InsetB, false);
                AddCableWall(Plane(Wall.PostA, Wall.Inside), Plane(Wall.PostB, Wall.Inside), 0.0, BaseZ - GoalPostWidth, Trim, true);
            }
            else
            {
                // Stop the stripe where the bank begins to narrow.
                const FVector2D Taper = (B - A).GetSafeNormal() * PostTaper;
                AddBankLine(LineMesh, Lower.Ticks, A, Wall.PostA - Taper, Wall.InsetA, Wall.Inside, false);
                AddBankLine(LineMesh, Lower.Ticks, Wall.PostB + Taper, B, Wall.Inside, Wall.InsetB, false);
            }
            AddCableWall(Plane(A, Wall.InsetA), Plane(Wall.PostA, Wall.Inside), 0.0, RoofHeight, Trim, true);
            AddCableWall(Plane(Wall.PostB, Wall.Inside), Plane(B, Wall.InsetB), 0.0, RoofHeight, Trim, false);
            // Above the goal opening the cables start at the top of the goal frame.
            AddCableWall(Plane(Wall.PostA, Wall.Inside), Plane(Wall.PostB, Wall.Inside), BaseZ + WallHeight, RoofHeight, Trim, true);
            BuildGoal(FMath::Sign(A.X), Wall.Goal, Trim);
            if (Court->GetMap() == EPaddleMap::SplitGoals)
            {
                // Dark rebound panel and a pair of outward chevrons per bay.
                // Keep them in this half's fade grid for camera passes through the wall.
                const double Face = FMath::Sign(A.X) * HalfLength;
                const double Out = FMath::Sign(Wall.Goal.CenterY);
                const double Width = FMath::Abs(Wall.Goal.CenterY) - Wall.Goal.HalfWidth - GoalPostWidth;
                AddBox({Face, Out * Width * .5, WallHeight * .5}, {6, Width, WallHeight}, P.Slate * .55f);
                for (double Across : {230., 435.})
                for (double Up : {-1., 1.})
                    AddBox({Face - FMath::Sign(A.X) * 7., Out * Across, 464. + Up * 57.},
                        {6, 175, 30}, Trim * 1.8f, FRotator(0, 0, Out * Up * 45.));
            }
        }
        else
        {
            AddBankLine(LineMesh, Lower.Ticks, A, B, Wall.InsetA, Wall.InsetB, false);
            if (Wall.TurnStep == INDEX_NONE)
                AddCableWall(Plane(A, Wall.InsetA), Plane(B, Wall.InsetB), 0.0, RoofHeight, Trim, false);
            else
            {
                // A whole blend is one bay. Subdividing the simulation must
                // not add a fence post or a new fade patch at every sample.
                if (Wall.TurnStep == 0) Turn.Turn.Add(Plane(A,Wall.InsetA));
                Turn.Turn.Add(Plane(B,Wall.InsetB));
                if (Wall.TurnStep == TurnSteps-1)
                {
                    Turn.Origin = FVector(Turn.Turn[0],0.);
                    Turn.U = FVector((Turn.Turn.Last()-Turn.Turn[0]).GetSafeNormal(),0.);
                    Turn.UCuts = {0., (Turn.Turn[1]-Turn.Turn[0]).Size()*TurnSteps};
                    for (int32 J=0; J<=4; ++J) Turn.VCuts.Add(RoofHeight*J/4.);
                    Turn.Rail = Trim * .7f;
                    Turn.bTopRail = true;
                    AddCablePanel(MoveTemp(Turn));
                    Turn = {};
                }
            }
        }
    }
    Grid.Reset();
    // The banks the cars drive on: the arena's collision mesh, drawn here.
    auto* BankSurface = GetStyle()==EPaddleVisualStyle::Stadium ?
        PaddleStadium::Material(PaddleStadium::EFinish::Bank) : ColorMaterial.Get();
    if (ClubGlass) BankSurface = ClubBank;
    for (const auto& Mesh : BankMeshes(Court->GetMap()))
    {
        auto* Bank = PaddleVisuals::AddMesh(*this, Mesh, BankSurface, P.Bank, PaddleVisuals::EMeshRole::Shaded);
        if (ClubGlass)
        {
            const auto Goal = APaddleArena::GoalAt(Court->GetMap(),1.);
            Bank->ComponentTags.Add(TEXT("ClubBank"));
            auto* Paint = CastChecked<UMaterialInstanceDynamic>(Bank->GetMaterial(0));
            Paint->SetVectorParameterValue(TEXT("RailTint"),PaddleClub::Linear(Finish.Rail));
            Paint->SetVectorParameterValue(TEXT("CourtSize"),FLinearColor(RoofHeight,APaddleArena::BankRadius,HalfLength));
            Paint->SetVectorParameterValue(TEXT("Opening"),FLinearColor(FMath::Abs(Goal.CenterY),
                Goal.HalfWidth+GoalPostWidth*.5,Goal.Base > 0. ? -PostTaper : PostTaper));
        }
    }
    // The camera can look back through the ceiling bank. Its paint must be
    // single-sided like the bank itself or a bright stripe passes over the ball.
    const auto Paint = [&](const FBankPaint& Lines, bool bCeiling)
    {
        auto* Material = bCeiling || !GlowMaterial ? ColorMaterial.Get() : GlowMaterial.Get();
        const auto Mark = [&](const PaddleVisuals::FMesh& Mesh, const FLinearColor& Color)
        {
            auto* Part = PaddleVisuals::AddMesh(*this, Mesh, Material, Color * P.LineGlow);
            if (bCeiling) Part->ComponentTags.Add(TEXT("CeilingBankMark"));
        };
        Mark(Lines.Rail, P.Rail);
        Mark(Lines.Copper, P.Copper);
        Mark(Lines.Mint, P.Mint);
        Mark(Lines.Ticks, P.BankMarks);
    };
    Paint(Lower, false);
    Paint(Upper, true);

    AddStrip(FVector2D(0, -HalfWidth * 0.91), FVector2D(0, HalfWidth * 0.91), 3, 10, 1, P.Chalk);
    for (const FWallSegment& Wall : Walls)
    {
        if (!Wall.bGoalLine) continue;
        const double End = FMath::Sign(Wall.A.X);
        const double Front = End * (HalfLength - 1110.0);
        const double Back = End * (HalfLength - 115.0);
        const double MarkWidth = Wall.Goal.HalfWidth + 340.0;
        const double Y = Wall.Goal.CenterY;
        AddStrip({Front, Y - MarkWidth}, {Front, Y + MarkWidth}, 2, 10, 1, P.Chalk);
        for (const double Side : {-1.0, 1.0})
            AddStrip({Front, Y + Side * MarkWidth}, {Back, Y + Side * MarkWidth}, 2, 10, 1, P.Chalk);
    }
    for (const double End : {-1.0, 1.0})
    {
        for (const double Side : {-1.0, 1.0})
        {
            const FLinearColor Team = End > 0 ? P.Copper : P.Mint;
            AddStrip(FVector2D(End * 25, Side * (HalfWidth - 690)), FVector2D(End * (HalfLength - CornerCut), Side * (HalfWidth - 690)), 2, 14, 1, Team);
            AddStrip(FVector2D(End * (HalfLength - CornerCut), Side * (HalfWidth - 690)), FVector2D(End * (HalfLength - 690), Side * (HalfWidth - CornerCut)), 2, 14, 1, Team);
            for (int32 TickIndex = 0; TickIndex < 7; ++TickIndex)
            {
                AddBox(FVector(End * (250 + 475 * TickIndex) * APaddleArena::LayoutX, Side * (HalfWidth - 760), 2), FVector(14, 85, 1), Team);
            }
        }
    }

    constexpr int32 CircleSegments = 36;
    constexpr double CircleRadius = 515.0;
    for (int32 Index = 0; Index < CircleSegments; ++Index)
    {
        const double StartAngle = 2.0 * UE_PI * Index / CircleSegments;
        const double EndAngle = 2.0 * UE_PI * (Index + 1) / CircleSegments;
        const FVector2D A(FMath::Cos(StartAngle), FMath::Sin(StartAngle));
        const FVector2D B(FMath::Cos(EndAngle), FMath::Sin(EndAngle));
        AddStrip(A * CircleRadius, B * CircleRadius, 4, 12, 1, P.Chalk, false, 2);
        AddStrip(A * 565, B * 565, 3, 21, 1, (A.X + B.X > 0 ? P.Copper : P.Mint) * 0.62f);
    }
}

void APaddleCourtStyle::BuildGoal(double Side, const FPaddleGoal& Goal, const FLinearColor& Accent)
{
    constexpr double PostWidth = GoalPostWidth;
    const FLinearColor& Slate = Palette.Slate;
    const double Mouth = Side * HalfLength;
    const double Back = Side * (HalfLength + GoalDepth);
    const double PocketCenter = (Mouth + Back) * 0.5;
    const double FullWidth = (Goal.HalfWidth + PostWidth) * 2.0;
    const FLinearColor Pocket = FMath::Lerp(Slate, Accent, 0.045f);
    const FLinearColor NetLine = FMath::Lerp(Slate, Accent, 0.45f);

    TArray<FGoalSection> Sections;
    const double Base = Goal.Base;
    const double Y = Goal.CenterY;
    GoalFrame(Side, Goal, &Sections);
    const bool bMotor = ClubGlass != nullptr;
    const auto Finish = PaddleClub::Finish(GetStyle());
    auto* TrimSurface = GetStyle()==EPaddleVisualStyle::Stadium ?
        PaddleStadium::Material(PaddleStadium::EFinish::Metal) : ColorMaterial.Get();
    const auto Alloy = bMotor ? PaddleClub::Linear(Finish.Body) : FMath::Lerp(Slate, Palette.Post, .5f);
    const auto FrameMesh = [&](const PaddleVisuals::FMesh& Mesh)
    {
        const auto Surface = bMotor && GetStyle()!=EPaddleVisualStyle::Stadium ?
            Finish.Shell : PaddleScenery::EFinish::Plain;
        return PaddleScenery::Add(*this,Mesh,TrimSurface,Alloy,Surface,PaddleVisuals::EMeshRole::Shaded);
    };
    const auto Lamp = bMotor ? Accent * 4.5f + FLinearColor(.48f,.38f,.25f,0.f) : Accent * 2.2f;
    for (int32 Index = 0; Index < Sections.Num(); ++Index)
    {
        const auto& Section = Sections[Index];
        const FGoalTrim Trim = bMotor ? BuildMotorTrim(Side, Goal, Index) : FGoalTrim{};
        for (const FGoalSlice& Slice : GoalSlices(Goal,Index))
        {
            const int32 Patch = SightFade.AddPatch(FTransform::Identity);
            SightFade.AddPart(Patch, FrameMesh(Slice.Clip(Section.Frame)));
            SightFade.AddPart(Patch, PaddleVisuals::AddMesh(*this, Slice.Clip(Section.Paint), ColorMaterial, Accent, PaddleVisuals::EMeshRole::Shaded));
            auto* Light = PaddleVisuals::AddMesh(*this, Slice.Clip(Section.Light), GlowMaterial ? GlowMaterial.Get() : ColorMaterial.Get(), Lamp);
            SightFade.AddPart(Patch, Light);
            if (GoalShow) GoalShow->AddLamp(Side, Goal, *Light, Lamp);
            if (bMotor) AddMotorTrim(Side, Goal, Trim, Patch, Slice, Accent);
        }
        if (!Section.Return.Vertices.IsEmpty())
        {
            SightFade.AddPart(SightFade.AddPatch(FTransform::Identity),
                FrameMesh(Section.Return));
        }
    }
    const double WallX = Mouth + Side * WallThickness * .5;
    if (!bMotor)
    {
        AddBox(FVector(WallX, Y, Base + (GoalHeight + PostWidth + WallHeight) * 0.5),
            FVector(WallThickness, FullWidth, WallHeight - GoalHeight - PostWidth), Slate, FRotator::ZeroRotator, true);
        AddBox(FVector(WallX, Y, Base + WallHeight + 8), FVector(WallThickness + 16, FullWidth, 16), Accent);
    }
    const double FaceX = Mouth - Side * 6;
    const double Badge = Base > 0 ? 1640.0 : 1400.0;
    if (!bMotor && GetStyle() == EPaddleVisualStyle::Classic)
    {
        const double Scale = Base > 0 ? 0.5 : 1.0;
        AddBox(FVector(FaceX, Y, Base + WallHeight + 340 * Scale), FVector(10, FullWidth, 680 * Scale), Slate * 0.28f);
        AddBox(FVector(FaceX - Side * 8, Y, Badge), FVector(12, 410 * Scale, 410 * Scale), Accent, FRotator(0, 0, 45));
        AddBox(FVector(FaceX - Side * 16, Y, Badge), FVector(12, 292 * Scale, 292 * Scale), Slate * 0.4f, FRotator(0, 0, 45));
        AddBox(FVector(FaceX - Side * 24, Y, Badge), FVector(12, 108 * Scale, 108 * Scale), Palette.Chalk, FRotator(0, 0, 45));
    }
    if (Base > 0)
    {
        AddBox(FVector(PocketCenter + Side * GoalReturn * .5, Y, Base - 14),
            FVector(GoalDepth - GoalReturn, FullWidth, 28), Pocket, FRotator::ZeroRotator, true);
    }
    else
    {
        // Ground-level turf and the goal line cannot obstruct a view from below.
        // Keep them out of the wall fade grid, even when the adjacent post fades.
        MakeBox(FVector(PocketCenter, Y, 1.5), FVector(GoalDepth, 2 * Goal.HalfWidth, 3), Pocket, FRotator::ZeroRotator, false);
        MakeBox(FVector(Mouth, Y, 3.5), FVector(20, 2 * Goal.HalfWidth, 2), Accent, FRotator::ZeroRotator, false);
    }

    for (const double End : {-1.0, 1.0})
    {
        for (int32 Line = 0; Line < 3 && !bMotor && GetStyle() == EPaddleVisualStyle::Classic; ++Line)
        {
            const double Width = (Line == 1 ? 600. : 430.) * Goal.HalfWidth / APaddleArena::GoalHalfWidth;
            AddBox(FVector(FaceX - Side * 9, Y + End * (Goal.HalfWidth - 30 - Width * 0.5), Badge + (Line - 1) * 90),
                FVector(10, Width, 28), Accent);
        }
    }

    // Cable panels on the pocket's inner faces: the back, both sides and the roof. They stand a few centimetres
    // into the collision, like the walls'. The curved back bank and the net stay in front of them.
    {
        // Half the pocket's width between the side slabs' inner faces, and where the panels start behind the frame.
        const double Wide = Goal.HalfWidth;
        const double Start = Side * GoalReturn;
        FCableSpec Spec;
        Spec.bGoalNet = true;
        Spec.Rail = Accent * 0.7f;
        Spec.bEndPost = true;
        Spec.bTopRail = true;
        Spec.Pitch = 100.0;
        Spec.StrandWidth = 8.0;
        Spec.StrandDepth = 4.0;
        Spec.PostWidth = 20.0;
        Spec.PostDepth = 24.0;
        Spec.RailWidth = 12.0;
        Spec.RailDepth = 18.0;
        // Back: across the pocket, from the floor to the roof.
        Spec.Origin = FVector(Back + Side * CableSetback, Y - Wide, Base);
        Spec.U = FVector::RightVector;
        Spec.V = FVector::UpVector;
        Spec.UCuts = {0.0, Wide, 2.0 * Wide};
        Spec.VCuts = {0.0, GoalHeight};
        AddCablePanel(Spec);
        // Sides, from the goal frame to the back.
        const double Run = GoalDepth - GoalReturn;
        for (const double End : {-1.0, 1.0})
        {
            Spec.Origin = FVector(Mouth + Start, Y + End * (Wide + CableSetback), Base);
            Spec.U = FVector(Side, 0, 0);
            Spec.UCuts = {0.0, Run};
            Spec.VCuts = {0.0, GoalHeight};
            AddCablePanel(Spec);
        }
        // Roof, between the sides.
        Spec.Origin = FVector(Mouth + Start, Y - Wide, Base + GoalHeight + CableSetback);
        Spec.U = FVector(Side, 0, 0);
        Spec.V = FVector::RightVector;
        Spec.UCuts = {0.0, Run};
        Spec.VCuts = {0.0, Wide, 2.0 * Wide};
        AddCablePanel(Spec);
    }
    if (bMotor)
    {
        AddMotorBacking(Side, Goal, Accent);
        return;
    }
    // The curves at the back: the arena's collision mesh, drawn here. One-sided and inward facing, so the curves
    // never block a view from behind the goal.
    PaddleVisuals::AddMesh(*this, GoalCurves(Side, Goal), ColorMaterial, Pocket, PaddleVisuals::EMeshRole::Shaded);

    const double NetX = Back - Side * 6.0;
    for (int32 Line = -7; Line <= 7; ++Line)
    {
        AddBox(FVector(NetX, Y + Line * (Goal.HalfWidth / 8.0), Base + GoalHeight * 0.5), FVector(5, 9, GoalHeight), NetLine);
    }
    for (int32 Line = 1; Line < 5; ++Line)
    {
        AddBox(FVector(NetX, Y, Base + Line * (GoalHeight / 5.0)), FVector(5, 2 * Goal.HalfWidth, 9), NetLine);
    }
}

void APaddleCourtStyle::AddCablePanel(FCableSpec Spec)
{
    // Classic keeps real cords on the sides, back and roof of the goal only.
    if (ClubGlass && Spec.bGoalNet && GetStyle()==EPaddleVisualStyle::Classic)
    {
        Spec.Pitch = 64.;
        Spec.StrandWidth = Spec.StrandDepth = 3.4;
        Spec.PostWidth = Spec.PostDepth = 7.;
        Spec.RailWidth = Spec.RailDepth = 6.;
    }
    else if (ClubGlass)
    {
        AddClubPanels(Spec);
        return;
    }
    if (GetStyle() != EPaddleVisualStyle::Classic)
    {
        Spec.StrandWidth = 2.4;
        // Looking across the court the distant ceiling is almost edge-on.
        // Give the strands enough depth to keep their profile between pixels.
        Spec.StrandDepth = Spec.Origin.Z == LidHeight ? 3.6 : 1.8;
        Spec.PostWidth = 6;
        Spec.PostDepth = 7;
        Spec.RailWidth = 6;
        Spec.RailDepth = 7;
    }
    // Panel (u, v) maps to patch-local X and Z, and the patch's Y is the depth of the lattice.
    const FQuat Turn = FRotationMatrix::MakeFromXZ(Spec.U, Spec.V).ToQuat();
    for (int32 I = 0; I + 1 < Spec.UCuts.Num(); ++I)
    for (int32 J = 0; J + 1 < Spec.VCuts.Num(); ++J)
    {
        const double U0 = Spec.UCuts[I], U1 = Spec.UCuts[I + 1], V0 = Spec.VCuts[J], V1 = Spec.VCuts[J + 1];
        TArray<FHalfPlane> Inside = Spec.Region;
        Inside.Append({{1, 0, U1}, {-1, 0, -U0}, {0, 1, V1}, {0, -1, -V0}});

        PaddleVisuals::FMesh Strands, Posts, Rails;
        // A prism between two panel points, clipped to the region, as part of the mesh. Depth runs through the panel.
        const auto Emit = [&](PaddleVisuals::FMesh& Mesh, const FVector2D& From, const FVector2D& To, double Width, double Depth,
            double Offset, TConstArrayView<FHalfPlane> Region, bool bEnds)
        {
            double T0, T1;
            if (!ClipToRegion(From, To, Region, T0, T1)) return;
            const FVector2D Start = From + (To - From) * T0;
            const FVector2D End = From + (To - From) * T1;
            const double Length = (End - Start).Size();
            if (Length < 8.0) return;
            if (!Spec.Turn.IsEmpty())
            {
                const double Step = U1 / (Spec.Turn.Num()-1);
                const bool Vertical = Start.X == End.X;
                const int32 First = FMath::Clamp(FMath::FloorToInt(Start.X / Step), 0, Spec.Turn.Num()-2);
                for (int32 K=First; K+1<Spec.Turn.Num(); ++K)
                {
                    const FVector2D Edge = Spec.Turn[K+1] - Spec.Turn[K];
                    const FVector2D XY = Vertical ? Spec.Turn[K] + Edge*(Start.X/Step-K) : Spec.Turn[K] + Edge*.5;
                    const FQuat Local = Turn.Inverse() * FRotationMatrix::MakeFromXZ(FVector(Edge,0.), Spec.V).ToQuat();
                    FVector Centre = Turn.UnrotateVector(FVector(XY,(Start.Y+End.Y)*.5-V0) - Spec.Origin);
                    Centre += Local.GetRightVector() * Offset;
                    const FVector Size = Vertical ? FVector(Width,Depth,Length) : FVector(Edge.Size()+.3,Depth,Width);
                    Mesh.AddBox(Centre, Local, Size*.5, bEnds);
                    if (Vertical) break;
                }
                return;
            }
            const FVector2D Along = (End - Start) / Length;
            const FVector2D Middle = (Start + End) * 0.5;
            const FQuat Orientation = FRotationMatrix::MakeFromXY(FVector(Along.X, 0, Along.Y), FVector(-Along.Y, 0, Along.X)).ToQuat();
            Mesh.AddBox(FVector(Middle.X - U0, Offset, Middle.Y - V0), Orientation, FVector(Length, Width, Depth) * 0.5, bEnds);
        };

        // The lattice: strands along u and along v, at steps of the pitch in panel coordinates so patches match up.
        // One family sits in front of the other, so no faces share a plane. Square, because a level view
        // keeps rows and columns of pixels and a diagonal weave aliases into moire at distance.
        for (const bool bAcross : {false, true})
        {
            const double Low = bAcross ? U0 : V0;
            const double High = bAcross ? U1 : V1;
            // Adjacent patches must never draw the same boundary strand twice.
            const bool bLast = bAcross ? I+2 == Spec.UCuts.Num() : J+2 == Spec.VCuts.Num();
            for (double C = FMath::CeilToDouble(Low / Spec.Pitch) * Spec.Pitch; C < High || (bLast && C == High); C += Spec.Pitch)
            {
                const FVector2D From = bAcross ? FVector2D(C, V0 - 1.0) : FVector2D(U0 - 1.0, C);
                const FVector2D To = bAcross ? FVector2D(C, V1 + 1.0) : FVector2D(U1 + 1.0, C);
                Emit(Strands, From, To, Spec.StrandWidth, Spec.StrandDepth, bAcross ? Spec.StrandDepth * 0.5 : -Spec.StrandDepth * 0.5, Inside, false);
            }
        }

        // Posts on the left border of each patch, and one more at the end of the panel.
        Emit(Posts, FVector2D(U0, V0), FVector2D(U0, V1), Spec.PostWidth, Spec.PostDepth, 0.0, Spec.Region, true);
        if (Spec.bEndPost && I + 2 == Spec.UCuts.Num()) Emit(Posts, FVector2D(U1, V0), FVector2D(U1, V1), Spec.PostWidth, Spec.PostDepth, 0.0, Spec.Region, true);
        // Rails along the bottom of each tier and, if asked, the top of the panel. Keep the one on the floor above it.
        // Only upright panels start at the floor. Lid V is signed court Y.
        const double RailLow = Spec.V.Z > .99 ? FMath::Max(V0, Spec.RailWidth * .5) : V0;
        Emit(Rails, FVector2D(U0, RailLow), FVector2D(U1, RailLow), Spec.RailWidth, Spec.RailDepth, 0.0, Spec.Region, true);
        if (Spec.bTopRail && J + 2 == Spec.VCuts.Num())
        {
            Emit(Rails, FVector2D(U0, V1 + 1.0), FVector2D(U1, V1 + 1.0), Spec.RailWidth, Spec.RailDepth, 0.0, Spec.Region, true);
        }
        if (Strands.Vertices.IsEmpty() && Posts.Vertices.IsEmpty() && Rails.Vertices.IsEmpty()) continue;

        const FTransform Frame(Turn, Spec.Origin + Spec.U * U0 + Spec.V * V0);
        UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
        AddInstanceComponent(Mesh);
        Mesh->SetupAttachment(GetRootComponent());
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetRelativeTransform(Frame);
        Mesh->SetCollisionProfileName(TEXT("NoCollision"));
        Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        int32 Section = 0;
        const auto Add = [&](const PaddleVisuals::FMesh& Source, const FLinearColor& Color)
        {
            if (Source.Vertices.IsEmpty()) return;
            Source.WriteTo(*Mesh, false, Section);
            PaddleVisuals::SetColor(*Mesh, ColorMaterial, Color, Section);
            ++Section;
        };
        Add(Strands, ClubGlass ? Palette.Chalk : Palette.Strand);
        Add(Posts, Palette.Post);
        Add(Rails, Spec.Rail);
        Mesh->RegisterComponent();
        SightFade.AddPart(SightFade.AddPatch(Frame), Mesh);
    }
}

void APaddleCourtStyle::AddCableWall(const FVector2D& P, const FVector2D& Q, double Low, double High, const FLinearColor& Rail, bool bEndPost)
{
    const double Length = (Q - P).Size();
    const FVector2D Along = (Q - P) / Length;
    FCableSpec Spec;
    Spec.Origin = FVector(P, 0.0);
    Spec.U = FVector(Along, 0.0);
    Spec.V = FVector::UpVector;
    Spec.Rail = Rail * 0.7f;
    Spec.bEndPost = bEndPost;
    Spec.bTopRail = true;
    // Two bays across and tiers of about 8 m.
    const int32 Patches = FMath::Max(1, FMath::RoundToInt(FMath::Max(1, FMath::RoundToInt(Length / 460.0)) * 0.5));
    for (int32 Index = 0; Index <= Patches; ++Index) Spec.UCuts.Add(Length * Index / Patches);
    const int32 Tiers = FMath::Max(1, FMath::RoundToInt((High - Low) / PatchTier));
    for (int32 Index = 0; Index <= Tiers; ++Index) Spec.VCuts.Add(FMath::Lerp(Low, High, static_cast<double>(Index) / Tiers));
    AddCablePanel(Spec);
}

void APaddleCourtStyle::BuildCableLid()
{
    // Across the whole playable ceiling, cut like the beams above it and clipped to the court's outline.
    FCableSpec Spec;
    Spec.Origin = FVector(0, 0, LidHeight);
    Spec.U = FVector::ForwardVector;
    Spec.V = FVector::RightVector;
    Spec.Rail = Palette.LidRail;
    // Match the outdoor wall spacing. Classic retains its wider roof grid.
    Spec.Pitch = GetStyle() == EPaddleVisualStyle::Classic ? 200. : 140.;
    Spec.StrandWidth = 14.0;
    Spec.StrandDepth = 6.0;
    Spec.PostWidth = Spec.RailWidth = 10.0;
    Spec.PostDepth = Spec.RailDepth = 12.0;
    Spec.Region = CourtPlanes();
    Spec.UCuts.Add(-HalfLength);
    for (double X = 500.0; X < HalfLength; X += 1000.0) Spec.UCuts.Append({-X, X});
    Spec.UCuts.Add(HalfLength);
    Spec.UCuts.Sort();
    Spec.VCuts.Add(-HalfWidth);
    for (double Y = 700.0; Y < HalfWidth; Y += 1400.0) Spec.VCuts.Append({-Y, Y});
    Spec.VCuts.Add(HalfWidth);
    Spec.VCuts.Sort();
    AddCablePanel(Spec);
}

UStaticMeshComponent* APaddleCourtStyle::AddBox(const FVector& Center, const FVector& Size, const FLinearColor& Color,
    const FRotator& Rotation, bool bShadow)
{
    if (Grid)
    {
        AddFadingBox(Center, Size, Color, Rotation, bShadow);
        return nullptr;
    }
    return MakeBox(Center, Size, Color, Rotation, bShadow);
}

void APaddleCourtStyle::AddStrip(const FVector2D& From, const FVector2D& To, double Height, double Width,
    double Thickness, const FLinearColor& Color, bool bShadow, double Overlap)
{
    const FVector2D Center = (From + To) * 0.5;
    const FVector2D Delta = To - From;
    const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
    auto* Strip = AddBox(FVector(Center.X, Center.Y, Height), FVector(Delta.Size() + Overlap, Width, Thickness), Color, FRotator(0, Yaw, 0), bShadow);
    if (Strip && GetStyle()==EPaddleVisualStyle::Stadium && Height<=4)
        PaddleVisuals::SetColor(*Strip,PaddleStadium::Material(PaddleStadium::EFinish::Paint),Color);
}

UStaticMeshComponent* APaddleCourtStyle::MakeBox(const FVector& Center, const FVector& Size, const FLinearColor& Color,
    const FRotator& Rotation, bool bShadow)
{
    UStaticMeshComponent* Box = NewObject<UStaticMeshComponent>(this);
    AddInstanceComponent(Box);
    Box->SetupAttachment(GetRootComponent());
    Box->SetMobility(EComponentMobility::Static);
    Box->SetStaticMesh(CubeMesh);
    Box->SetRelativeLocationAndRotation(Center, Rotation);
    Box->SetRelativeScale3D(Size / 100.0);
    Box->SetCollisionProfileName(TEXT("NoCollision"));
    Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    Box->SetGenerateOverlapEvents(false);
    Box->SetCanEverAffectNavigation(false);
    Box->SetCastShadow(bShadow);
    PaddleVisuals::SetColor(*Box, ColorMaterial, Color);
    Box->RegisterComponent();
    return Box;
}

APaddleCourtStyle::FFadeGrid APaddleCourtStyle::MakeWallGrid(const FVector2D& A, const FVector2D& B, TArray<double> AlongCuts)
{
    // X runs along the wall, Y into the court and Z up.
    FFadeGrid Wall;
    Wall.Frame = FTransform(FRotationMatrix::MakeFromXZ(FVector((B - A).GetSafeNormal(), 0.0), FVector::UpVector).ToQuat(),
        FVector(A, 0.0));
    AlongCuts.Sort();
    Wall.Cuts[0] = MoveTemp(AlongCuts);
    Wall.Cuts[2] = {WallHeight, 2000.0};
    return Wall;
}

void APaddleCourtStyle::AddFadingBox(const FVector& Center, const FVector& Size, const FLinearColor& Color,
    const FRotator& Rotation, bool bShadow)
{
    // Split the visible box where a cut crosses an edge it shares with the grid. Short boxes stay whole, and
    // no piece is shorter than half a metre, so trims and posts fade with the patch around their middle.
    constexpr double ShortestSplit = 300.0;
    constexpr double ShortestPiece = 50.0;
    const FQuat Turn = Rotation.Quaternion();
    const FVector Middle = Grid->Frame.InverseTransformPositionNoScale(Center);
    TArray<double> Edges[3];
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        const double Half = Size[Axis] * 0.5;
        Edges[Axis] = {-Half, Half};
        if (Size[Axis] < ShortestSplit) continue;
        const FVector Direction = Axis == 0 ? Turn.GetAxisX() : Axis == 1 ? Turn.GetAxisY() : Turn.GetAxisZ();
        for (int32 GridAxis = 0; GridAxis < 3; ++GridAxis)
        {
            const double Dot = FVector::DotProduct(Direction, Grid->Frame.GetUnitAxis(static_cast<EAxis::Type>(GridAxis + 1)));
            if (FMath::Abs(Dot) < 0.9999) continue;
            for (const double Cut : Grid->Cuts[GridAxis])
            {
                const double Local = (Cut - Middle[GridAxis]) * FMath::Sign(Dot);
                if (Local > -Half + ShortestPiece && Local < Half - ShortestPiece) Edges[Axis].Add(Local);
            }
        }
        Edges[Axis].Sort();
    }

    for (int32 I = 0; I + 1 < Edges[0].Num(); ++I)
    for (int32 J = 0; J + 1 < Edges[1].Num(); ++J)
    for (int32 K = 0; K + 1 < Edges[2].Num(); ++K)
    {
        const FVector Low(Edges[0][I], Edges[1][J], Edges[2][K]);
        const FVector High(Edges[0][I + 1], Edges[1][J + 1], Edges[2][K + 1]);
        const FVector PieceCenter = Center + Turn.RotateVector((Low + High) * 0.5);
        UStaticMeshComponent* Piece = MakeBox(PieceCenter, High - Low, Color, Rotation, bShadow);
        const FVector InGrid = Grid->Frame.InverseTransformPositionNoScale(PieceCenter);
        const FIntVector Cell(Algo::UpperBound(Grid->Cuts[0], InGrid.X), Algo::UpperBound(Grid->Cuts[1], InGrid.Y),
            Algo::UpperBound(Grid->Cuts[2], InGrid.Z));
        int32 Patch;
        if (const int32* Found = Grid->Cells.Find(Cell)) Patch = *Found;
        else Patch = Grid->Cells.Add(Cell, SightFade.AddPatch(Grid->Frame));
        SightFade.AddPart(Patch, Piece);
    }
}
