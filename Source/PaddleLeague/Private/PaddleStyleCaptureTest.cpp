#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DynamicRHI.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PaddleSkins.h"
#include "PaddleBoost.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PaddleArena.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddleGraphics.h"
#include "PaddlePlayerController.h"
#include "RenderTimer.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

namespace PaddleBaseline
{
    // Fixed lenses and actor poses so materials can be compared without camera smoothing or input.
    struct FPose
    {
        const TCHAR* Name;
        FVector Car, Ball, Eye, Aim;
        bool bWall = false;
        double Lock = 0.0;
        bool bRollingBoost = false;
        int32 PadIndex = INDEX_NONE;
        bool bCollectPad = false;
        int32 GrassLevel = INDEX_NONE;
    };

    static const FVector ProbeOrigin(500, 500, 0);

    // Check the saved packages independently of the editor importer and the source FBX.
    static AStaticMeshActor* SpawnProbe(UWorld& World)
    {
        auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/PaddleLeague/Styles/DevProbe/SM_ScaleProbe.SM_ScaleProbe"));
        auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PaddleLeague/Styles/DevProbe/M_ProbeBlue.M_ProbeBlue"));
        if (!Mesh || !Material || Mesh->GetStaticMaterials().Num() != 1 ||
            Mesh->GetStaticMaterials()[0].MaterialSlotName != FName(TEXT("M_ProbeBlue")) ||
            Mesh->GetMaterial(0) != Material) return nullptr;

        const FBox Bounds = Mesh->GetBoundingBox();
        if (!Bounds.Min.Equals(FVector(-20, -10, 0), 0.001) ||
            !Bounds.Max.Equals(FVector(80, 50, 40), 0.001)) return nullptr;

        auto* Actor = World.SpawnActor<AStaticMeshActor>(ProbeOrigin, FRotator::ZeroRotator);
        if (!Actor) return nullptr;
        auto* Component = Actor->GetStaticMeshComponent();
        Component->SetMobility(EComponentMobility::Movable);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetCanEverAffectNavigation(false);
        // A cold checkout can otherwise capture the default checkerboard.
        Material->EnsureIsComplete();
        Component->SetStaticMesh(Mesh);
        return Actor;
    }

    static TArray<FPose> Poses(const APaddleCar& Driver, EPaddleVisualStyle Venue, bool bTiming, bool bProbe, bool bFit = false)
    {
        constexpr double H = APaddleCar::RideHeight, R = APaddleBall::Radius;
        constexpr double Side = APaddleArena::HalfWidth;
        const FVector Start = APaddleCar::PlacementFor(FVector(-1400.,0.,APaddleCar::RestMassHeight),0.).GetLocation();
        if (!bTiming && FParse::Param(FCommandLine::Get(),TEXT("GoalShowFilm")))
        {
            // Frame the goal alongside its venue reaction. Show the kiln terrace
            // from across the pitch and the radio dishes against the eclipse.
            const FVector Shot(3510,-275,210);
            if (Venue==EPaddleVisualStyle::Kiln)
                return {{TEXT("Celebration"),Start,Shot,{440,3660,520},{2510,-3980,820}}};
            if (Venue==EPaddleVisualStyle::Glasshouse)
                return {{TEXT("Celebration"),Start,Shot,{440,3660,520},{2430,-3980,1290}}};
            if (Venue==EPaddleVisualStyle::AlpineDusk)
                return {{TEXT("Celebration"),Start,Shot,{490,-130,240},{6500,0,1510}}};
            if (Venue==EPaddleVisualStyle::Totality)
                return {{TEXT("Celebration"),Start,Shot,{-870,120,480},{6850,-420,1770}}};
            return {{TEXT("Celebration"),Start,Shot,{1160,-130,240},{6500,0,710}}};
        }
        const FVector Carry(.60*APaddleArena::HalfLength, .66*Side, H);
        const FVector Wheel = Start + FVector(Driver.ShownAxleX(1.), -Driver.ShownTrackHalf(),
            Driver.ShownWheelRadius() - H);
        // Close-up offsets were composed in the same design coordinates as the car mesh.
        const auto Detail = [](double X, double Y, double Z) { return FVector(X,Y,Z)*APaddleCar::VisualScale; };
        if (!bTiming && FParse::Param(FCommandLine::Get(), TEXT("CarReview")))
        {
            const FVector Aim = Start + Detail(-6, 0, -21);
            const FVector Ball(0, 0, R);
            return {{TEXT("Front"), Start, Ball, Aim + Detail(320, -218, 48), Aim},
                {TEXT("Rear"), Start, Ball, Aim + Detail(-316, -218, 49), Aim},
                {TEXT("Side"), Start, Ball, Aim + Detail(0, -420, 22), Aim},
                {TEXT("AboveFront"), Start, Ball, Aim + Detail(350, -265, 260), Aim},
                {TEXT("AboveRear"), Start, Ball, Aim + Detail(-350, -265, 260), Aim},
                {TEXT("Orange"), Start, Ball, Aim + Detail(320, -218, 48), Aim}};
        }
        if (bFit)
        {
            // Car and ball fit previews (Tools/FitChecks.md): the parked car from each side, a wheel at tyre height,
            // the ball resting on the roof and on the ground. The ball waits at the centre spot for the car views.
            const FVector Ball(0,0,R);
            return {{TEXT("FitFront"), Start, Ball, Start + Detail(320, 0, 40), Start},
                {TEXT("FitSide"), Start, Ball, Start + Detail(0, -350, 15), Start},
                {TEXT("FitRear"), Start, Ball, Start + Detail(-320, 0, 40), Start},
                {TEXT("FitElevated"), Start, Ball, Start + Detail(-190, -220, 230), Start},
                {TEXT("FitTurn"), Start, Ball, Start + Detail(166, -154, 57), Start, false, 28.0},
                {TEXT("FitHatch"), Start, Ball, Start + Detail(-172, 142, 64), Start, false, -28.0},
                {TEXT("FitBoost"), Start + Detail(0, 0, 350), Ball, Start + Detail(-355, 167, 432),
                    Start + Detail(-78, 0, 350), false, 0.0, true},
                {TEXT("FitFrontWheel"), Start, Ball, Wheel + Detail(70, -150, 5), Wheel},
                {TEXT("FitRoofCarry"), Carry, Carry + FVector(0, 0, APaddleCar::RoofHeight + R + 0.5), Carry + Detail(0, -620, 150), Carry + Detail(0, 0, 110)},
                {TEXT("FitBallGround"), Start, Ball, Ball + Detail(0, -430, -100), Ball + Detail(0, 0, -60)}};
        }
        if (bProbe)
        {
            return {{TEXT("Probe"), Start, {0, 0, R},
                ProbeOrigin + FVector(135, -88, 85), ProbeOrigin + FVector(30, 20, 20)}};
        }
        const FPose Kickoff{TEXT("Kickoff"), Start, {0, 0, R},
            Start + FVector(-610, 0, 254) * FPaddlePreferences::CameraScale,
            Start + FVector(445, 0, -8) * FPaddlePreferences::CameraScale};
        const FPose Wall{TEXT("Wall"), {2000, Side-H, 627}, {2360, Side-R, 693},
            {1693, Side-233, 727}, {2360, Side-R, 693}, true};
        const bool bLighting = FParse::Param(FCommandLine::Get(), TEXT("StyleLighting"));
        // Lobby stills use a higher sideline view for scenery and a shared end-on view for goal layouts.
        if (!bTiming && FParse::Param(FCommandLine::Get(), TEXT("LobbyPreviews")))
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("ClubReview")))
                return {{TEXT("Venue"), {-1850,-1100,H}, {0,0,R}, {-3720,-2910,1220}, {900,300,840}}};
            if (FParse::Param(FCommandLine::Get(), TEXT("Reshuffle")))
                return {{TEXT("Layout"), Start, {0,0,R}, {-4560,0,1800}, {400,0,45}}};
            return {{TEXT("Layout"), {3210,-520,H}, {4210,950,R}, {2180,0,550}, {5120,0,520}}};
        }
        if (!bTiming && FParse::Param(FCommandLine::Get(), TEXT("SplitGoals")))
        {
            return {Kickoff,
                {TEXT("GoalFront"), {3160,-520,H}, {4230,970,R}, {2250,0,500}, {5120,0,410}},
                {TEXT("GoalAngle"), {-3750,-1070,H}, {-4540,-1310,R}, {-2940,-2430,670}, {-5120,-360,360}}};
        }
        if (!bTiming && FParse::Param(FCommandLine::Get(), TEXT("RaisedGoals")))
        {
            return {Kickoff,
                {TEXT("GoalFront"), {3600,-420,H}, {4800,390,950}, {2810,0,375}, {5120,0,830}},
                {TEXT("GoalAngle"), {-3890,250,H}, {-4940,-240,320}, {-3110,-1860,550}, {-5120,-130,765}}};
        }
        const FPose Front{TEXT("GoalFront"), {3990,-390,H}, {4820,520,R}, {3710,0,182}, {5120,0,316}};
        const FPose Angle{TEXT("GoalAngle"), {-4240,480,H}, {-4970,-640,R}, {-4430,-1530,290}, {-5180,-440,363}};
        if (!bTiming && FParse::Param(FCommandLine::Get(),TEXT("ClubReview")))
            return {{TEXT("Chase"), {-2070,0,H}, {-1300,419,R}, {-2490,0,191}, {5050,0,450}}, Front, Angle, Wall};
        if (bTiming && !bLighting)
        {
            return {Kickoff, {TEXT("Grass"), Start, {0, 0, R},
                Start + Detail(-173, 131, 43), Start + Detail(5, 40, -20)}, Wall};
        }
        TArray<FPose> Shots = {Kickoff, {TEXT("LowDribble"), Carry, Carry + FVector(0, 0, APaddleCar::RoofHeight+R+0.5),
                Carry + Detail(-410, 278, 256), Carry + Detail(0, 0, 123)}, Wall,
            {TEXT("BallSky"), Start, {-600, 0, 1227}, {-1593, 0, 73}, {-600, 0, 1227}},
            {TEXT("BallShadow"), {4793, -120, H}, {5187, 160, R}, {4493, -247, 227}, {5127, 67, R}}};
        if (bLighting)
        {
            if (bTiming) Shots.Reset();
            // Same small pad layout on opposite touchlines. The south roof
            // shades the entire group, unlike the partially lit goal mouth.
            const TCHAR* Sun[] = {TEXT("SunFlat"), TEXT("SunSparse"), TEXT("SunDense")};
            const TCHAR* Shade[] = {TEXT("ShadeFlat"), TEXT("ShadeSparse"), TEXT("ShadeDense")};
            for (int32 Level = 0; Level < 3; ++Level)
            {
                for (double SideSign : {1., -1.})
                {
                    const FVector Pad(-2484., SideSign * 3584., 0.);
                    FPose Group{SideSign > 0 ? Sun[Level] : Shade[Level],
                        Pad + FVector(-235,-65,H), Pad + FVector(0,225,R),
                        Pad + FVector(-550,84,216), Pad + FVector(-60,84,56)};
                    Group.GrassLevel = Level;
                    Shots.Add(Group);
                }
            }
            if (bTiming) return Shots;
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("StyleReview")))
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("VenueReview")))
            {
                if (Venue==EPaddleVisualStyle::BlueHour && FParse::Param(FCommandLine::Get(),TEXT("WhaleReview")))
                    return {{TEXT("Chase"), {-2070,0,H}, {-1300,419,R}, {-2490,0,191}, {5050,0,450}}};
                // Close views of scenery details that are easy to break: the kiln
                // fireboxes, the base of the Blue Hour dome and the Soundcheck pendants and speakers.
                if (FParse::Param(FCommandLine::Get(),TEXT("DetailReview")))
                {
                    if (Venue==EPaddleVisualStyle::Kiln)
                        return {{TEXT("KilnMouth"), Start, {0,0,R}, {420,-4950,720}, {0,-5970,600}},
                            {TEXT("KilnSide"), Start, {0,0,R}, {-1350,-5150,520}, {0,-5930,620}},
                            {TEXT("KilnHigh"), Start, {0,0,R}, {-2600,-4700,1650}, {-3480,-5810,640}}};
                    if (Venue==EPaddleVisualStyle::BlueHour)
                        return {{TEXT("DomeBase"), Start, {0,0,R}, {8300,-600,600}, {10300,-2400,250}},
                            {TEXT("DomeBaseHigh"), Start, {0,0,R}, {6000,0,2200}, {10000,-3200,200}},
                            {TEXT("DomeBaseSide"), Start, {0,0,R}, {2500,-6700,450}, {5200,-8100,250}}};
                    if (Venue==EPaddleVisualStyle::Soundcheck)
                        return {{TEXT("Pendant"), Start, {0,0,R}, {2700,1800,2700}, {3890,3150,4200}},
                            {TEXT("PendantFar"), Start, {0,0,R}, {500,4800,1900}, {3890,3150,4200}},
                            {TEXT("Speakers"), Start, {0,0,R}, {5900,4500,1000}, {7333,5600,900}},
                            {TEXT("SpeakersSide"), Start, {0,0,R}, {6950,3900,600}, {7320,5600,700}}};
                }
                // Stay below the timber trusses and inside the glass vaults.
                const bool Hall = Venue == EPaddleVisualStyle::Soundcheck || Venue == EPaddleVisualStyle::NightMail;
                const bool Glass = Venue == EPaddleVisualStyle::Glasshouse || Venue == EPaddleVisualStyle::BlueHour;
                const FVector Balcony = Hall ? FVector(0,5330,6030) : Glass ? FVector(-310,5230,7770) : FVector(-920,11950,12800);
                const FVector Target = Venue == EPaddleVisualStyle::Totality ? FVector(0,-1950,1280)
                    : Venue == EPaddleVisualStyle::Kiln || Venue == EPaddleVisualStyle::PaperValley ? FVector(0,-500,730)
                    : FVector(0,1180,245);
                TArray<FPose> Views = {Kickoff,
                    {TEXT("Chase"), {-2070,0,H}, {-1300,419,R}, {-2490,0,191}, {5050,0,450}},
                    {TEXT("Gallery"), Start, {0,0,R}, {-1860,-1500,410}, {2200,-6500,625}},
                    {TEXT("Reverse"), Start, {0,0,R}, {1510,0,460}, {-8000,0,450}},
                    {TEXT("Balcony"), Start, {0,0,R}, {-1500,1380,425}, {4100,6420,520}},
                    {TEXT("Overview"), Start, {0,0,R}, Balcony, Target}};
                Views.Append({Front,Angle,Wall});
                return Views;
            }
            if (FParse::Param(FCommandLine::Get(), TEXT("CoastReview")))
            {
                return {Kickoff,
                    {TEXT("Headland"), {-1200,0,H}, {-735,320,R}, {-1660,0,180}, {5050,0,355}},
                    {TEXT("Clubhouse"), Start, {0,0,R}, {-500,1200,510}, {3990,6840,590}},
                    {TEXT("Inland"), Start, {0,0,R}, {1510,0,460}, {-8000,0,360}},
                    {TEXT("Terrace"), Start, {0,0,R}, {1650,-5440,645}, {1250,-5810,570}},
                    {TEXT("StoneWall"), Start, {0,0,R}, {-7550,2080,625}, {-7790,1750,535}},
                    {TEXT("Windsock"), Start, {0,0,R}, {5100,-4740,805}, {4650,-4970,710}},
                    {TEXT("Coast"), Start, {0,0,R}, {-1500,12600,8450}, {1000,0,390}}};
            }
            // Shallow chase and high corner views keep the skyline and tree
            // line in frame alongside the playing field.
            Shots.Add({TEXT("Valley"), Start, {0, 0, R}, Start + FVector(-460,0,143), {0,0,8}});
            Shots.Add({TEXT("Touchline"), {-1630,-765,H}, {0,0,R}, {-2090,-1060,143}, {2750,2020,-110}});
            Shots.Add({TEXT("ReverseValley"), {1400,0,H}, {0,0,R}, {1860,0,143+H}, {0,0,8}});
            Shots.Add({TEXT("Corner"), Start, {0, 0, R}, {-3250,-3050,760}, {3600,2700,270}});
            // Mirrored views keep the small socket, bank, flags and stand
            // under the same lens in direct sun and in the roof shadow.
            for (double Sign : {-1.,1.})
            {
                const FVector Pad(-2484.,Sign*3584.,0.);
                Shots.Add({Sign>0 ? TEXT("NorthBank") : TEXT("SouthBank"), Start, {0,0,R},
                    Pad+FVector(-295,-Sign*405,155),Pad+FVector(90,Sign*145,86)});
            }
            Shots.Append({Front,Angle});
            Shots.Add({TEXT("Wheel"), Start, {0, 0, R}, Wheel + Detail(70,-150,5), Wheel});
            // Drive the real pickup state for matched views. Move the car back
            // behind the camera before capture, well inside the recharge time.
            const auto Pads = PaddleCourtGeometry::BoostPadLayout();
            for (const bool bLarge : {false,true})
            {
                const int32 Pad = Pads.IndexOfByPredicate([bLarge](const auto& Spot) { return Spot.bLarge == bLarge; });
                if (Pad == INDEX_NONE) continue;
                const FVector P(Pads[Pad].Position,0.);
                for (const bool bEmpty : {false,true})
                {
                    const TCHAR* Name = bLarge ? (bEmpty ? TEXT("LargeEmpty") : TEXT("LargeReady"))
                        : (bEmpty ? TEXT("SmallEmpty") : TEXT("SmallReady"));
                    Shots.Add({Name, P+FVector(-620,-190,H), {0,0,R}, P+FVector(-410,-155,240),
                        P+FVector(0,0,45), false, 0., false, Pad, bEmpty});
                }
            }
            for (const TCHAR* Name : {TEXT("Blue"), TEXT("Orange")})
                Shots.Add({Name, Start, {0, 0, R}, Start + Detail(221,-183,74), Start});
            for (const TCHAR* Name : {TEXT("GrandstandHigh"), TEXT("GrandstandLow")})
                Shots.Add({Name, Start, {0, 0, R}, {-1400, 1233, 327}, {-1400, 4600, 853}});
        }
        return Shots;
    }

    struct FTimes
    {
        TArray<double> Values;

        FString Summary()
        {
            Values.Sort();
            const int32 Count = Values.Num();
            const double Median = (Values[(Count-1)/2] + Values[Count/2]) * 0.5;
            const double P95 = Values[FMath::CeilToInt(Count * 0.95)-1];
            return FString::Printf(TEXT("%.4f,%.4f"), Median, P95);
        }
    };

    class FCapture final : public IAutomationLatentCommand
    {
        FAutomationTestBase& Test;
        APaddleGameMode& Game;
        APlayerController& Player;
        APaddleCar& Car;
        ACameraActor* Camera;
        AStaticMeshActor* Probe;
        const bool bTiming;
        const bool bShadowRun = FParse::Param(FCommandLine::Get(), TEXT("StyleShadowRun"));
        const TArray<FPose> Views;
        FString Style;
        const bool bClubReview = !bTiming && FParse::Param(FCommandLine::Get(),TEXT("ClubReview"));
        const EPaddleVisualStyle FirstVenue = Game.GetStyle()->GetStyle();
        const FPaddleGraphicsDetail FirstDetail = Game.GetStyle()->GetDetail();
        int32 CapturedVenues = 0;
        const bool bGoalFilm = !bTiming && FParse::Param(FCommandLine::Get(),TEXT("GoalShowFilm"));
        int32 InitialGoals = 0;
        const FString Run = FDateTime::UtcNow().ToString(TEXT("%Y%m%dT%H%M%SZ_")) + FGuid::NewGuid().ToString().Left(8);
        const FString Folder = FPaths::ProjectSavedDir() / TEXT("StyleRuns") / Run;
        int32 Index = 0;
        int32 SettleFrames = 0;
        // -StyleProfile: after each view, one ProfileGPU pass tree in the log; frames to wait for it, -1 when not waiting.
        const bool bProfile = FParse::Param(FCommandLine::Get(), TEXT("StyleProfile"));
        int32 ProfileFrames = -1;
        double Entered = 0, LastFrame = 0, Started = 0;
        uint64 PreviousFrame = 0;
        FString PendingImage, Rows;
        FTimes Frame, GameThread, RenderThread, GPU;
        FString Preset;
        FPaddleGraphicsDetail ExpectedDetail;
        Scalability::FQualityLevels ExpectedLevels;
        TOptional<Scalability::FQualityLevels> OriginalLevels;

        // Dedicated timing sessions bypass player preferences. Use the same two mappings as
        // ApplyGraphics, without touching a save slot, display mode or frame limit.
        bool ApplyPreset()
        {
            if (!FParse::Value(FCommandLine::Get(), TEXT("StylePreset="), Preset)) return true;
            if (!bTiming || bProfile || FParse::Param(FCommandLine::Get(), TEXT("StyleLighting"))) return false;
            const EPaddleVisualStyle Venue = Game.GetStyle()->GetStyle();
            FPaddleGraphicsChoice Choice;
            if (Preset == TEXT("Performance")) Choice.SelectPreset(EPaddleGraphicsPreset::Performance);
            else if (Preset == TEXT("Balanced")) Choice.SelectPreset(EPaddleGraphicsPreset::Balanced);
            else if (Preset == TEXT("Quality")) Choice.SelectPreset(EPaddleGraphicsPreset::Quality);
            else if (Preset == TEXT("Custom") && Venue == EPaddleVisualStyle::Stadium)
            {
                Choice.SelectPreset(EPaddleGraphicsPreset::Quality);
                Choice.SetGrass(0, Venue);
                Choice.SetEnvironment(0);
            }
            else return false;
            Preset = PaddleGraphics::GetPresetName(Choice.GetShownPreset());
            OriginalDetail = Game.GetStyle()->GetDetail();
            OriginalLevels = Scalability::GetQualityLevels();
            ExpectedDetail = PaddleGraphics::Resolve(Choice, Venue);
            ExpectedLevels = PaddleGraphics::ToQualityLevels(Choice, Venue, OriginalLevels.GetValue());
            Game.GetStyle()->ApplyDetail(ExpectedDetail);
            Scalability::SetQualityLevels(ExpectedLevels);
            Test.AddInfo(FString::Printf(TEXT("Benchmark %s %s: shadow %d reflection %d grass %d environment %d effects %d"),
                *Style, *Preset, ExpectedDetail.Shadows, ExpectedDetail.Reflections, ExpectedDetail.Grass,
                ExpectedDetail.Environment, ExpectedDetail.Effects));
            return true;
        }

        // Change just the tint on the parked body. The orange review shot uses the
        // opponent's colour without entering a duel, changing input or spawning a bot.
        TWeakObjectPtr<UMaterialInstanceDynamic> Repainted;
        TOptional<FPaddleGraphicsDetail> OriginalDetail;

        bool Finish(const TCHAR* Error = nullptr)
        {
            if (Error) Test.AddError(Error);
            if (bClubReview && Game.GetStyle()->GetStyle()!=FirstVenue && !Game.SetVisualStyle(FirstVenue,FirstDetail))
                Test.AddError(TEXT("Could not restore venue after club review"));
            if (OriginalLevels.IsSet()) Scalability::SetQualityLevels(OriginalLevels.GetValue());
            if (OriginalDetail.IsSet()) Game.GetStyle()->ApplyDetail(OriginalDetail.GetValue());
            if (Repainted.IsValid()) Repainted->SetVectorParameterValue(TEXT("Color"), PaddleSkins::CarPaint(false));
            Player.SetViewTarget(&Car);
            Camera->Destroy();
            if (Probe) Probe->Destroy();
            Game.ResetPractice(Car);
            return true;
        }

        bool WriteTimes()
        {
            const FString Header = TEXT("RunUTC,Style,Mode,Width,Height,ScalePct,View,Frames,Seconds,FrameMedianMs,FrameP95Ms,GameMedianMs,GameP95Ms,RenderMedianMs,RenderP95Ms,GpuMedianMs,GpuP95Ms\n");
            const FString File = FPaths::ProjectSavedDir() / TEXT("StyleFrames.csv");
            using EEncoding = FFileHelper::EEncodingOptions;
            // The original history has no preset column. Keep these runs separate so the
            // "previous" comparison cannot silently compare Performance with Quality.
            if (!Preset.IsEmpty())
                return FFileHelper::SaveStringToFile(TEXT("Preset,") + Header + Rows,
                    *(Folder / TEXT("PresetFrames.csv")), EEncoding::ForceUTF8WithoutBOM);
            const FString All = Header + Rows;
            if (!FFileHelper::SaveStringToFile(All, *(Folder / TEXT("StyleFrames.csv")), EEncoding::ForceUTF8WithoutBOM))
                return false;
            // Dedicated lighting and profiling views stay out of the three-view comparison history.
            if (bProfile || FParse::Param(FCommandLine::Get(), TEXT("StyleLighting"))) return true;
            const FString Append = IFileManager::Get().FileExists(*File) ? Rows : All;
            return FFileHelper::SaveStringToFile(Append, *File, EEncoding::ForceUTF8WithoutBOM,
                &IFileManager::Get(), FILEWRITE_Append);
        }

        // Use the gameplay camera and let both bodies move through the south stand's
        // shadow. Fixed simulation time keeps PNG encoding out of the drive.
        bool CaptureShadowRun(const FIntPoint& Size)
        {
            static const TCHAR* Levels[] = {TEXT("Flat"), TEXT("Sparse"), TEXT("Dense")};
            static auto* Scale = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
            static auto* Dynamic = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicRes.OperationMode"));
            if (Size != FIntPoint(3840, 2160) || Scale->GetFloat() != 100 || Dynamic->GetInt() != 0 ||
                !FApp::UseFixedTimeStep() || !FMath::IsNearlyEqual(FApp::GetFixedDeltaTime(), 1. / 60., 1.e-6))
                return Finish(TEXT("Shadow run requires native 4K and a fixed 60 Hz clock"));

            if (!PendingImage.IsEmpty())
            {
                if (PreviousFrame + 1 != GFrameCounter || FScreenshotRequest::IsScreenshotRequested() ||
                    IFileManager::Get().FileSize(*PendingImage) <= 0)
                    return Finish(TEXT("Missing frame in shadow run"));
                PendingImage.Reset();
            }
            if (SettleFrames == 0)
            {
                if (!OriginalDetail.IsSet()) OriginalDetail = Game.GetStyle()->GetDetail();
                auto Detail = OriginalDetail.GetValue();
                Detail.Grass = Index;
                Game.GetStyle()->ApplyDetail(Detail);
                Game.ResetPractice(Car);
                Car.ResetTo(APaddleCar::PlacementFor({-2484., -850., APaddleCar::RestMassHeight}, -90.));
                Game.GetBall()->ResetTo({-2294., -1240., APaddleBall::Radius});
            }
            // Settle the chase camera before launching. Record one second around
            // the crossing, with the ball slightly ahead and to the right.
            if (++SettleFrames == 60)
            {
                Car.Launch({0., -2020., 0.});
                Game.GetBall()->Launch({0., -1740., 320.});
            }
            if (SettleFrames < 90) return false;
            if (SettleFrames == 90 || SettleFrames == 150)
            {
                const double CarY = Car.GetActorLocation().Y;
                const double BallY = Game.GetBall()->GetActorLocation().Y;
                Test.AddInfo(FString::Printf(TEXT("Shadow run %s frame %d: car Y %.1f ball Y %.1f"),
                    Levels[Index], SettleFrames - 90, CarY, BallY));
                if (SettleFrames == 90 ? FMath::Min(CarY, BallY) < -2300. : FMath::Max(CarY, BallY) > -3100.)
                    return Finish(TEXT("Subjects did not span the stand shadow"));
            }
            if (SettleFrames == 150)
            {
                SettleFrames = 0;
                return ++Index == UE_ARRAY_COUNT(Levels) ? Finish() : false;
            }
            PreviousFrame = GFrameCounter;
            PendingImage = Folder / FString::Printf(TEXT("Shadow_%s_%03d.png"), Levels[Index], SettleFrames - 90);
            FScreenshotRequest::RequestScreenshot(PendingImage, false, false);
            return false;
        }

    public:
        FCapture(FAutomationTestBase& InTest, APaddleGameMode& Mode, APlayerController& PC, APaddleCar& Pawn, bool bFrames, AStaticMeshActor* InProbe)
            : Test(InTest), Game(Mode), Player(PC), Car(Pawn), Probe(InProbe), bTiming(bFrames), Views(Poses(Pawn, Mode.GetStyle()->GetStyle(), bFrames, InProbe != nullptr, !bFrames && FParse::Param(FCommandLine::Get(), TEXT("StyleFit")))),
              Style(FString(PaddleStyle::GetName(Game.GetStyle()->GetStyle())).Replace(TEXT(" "), TEXT("")))
        {
            Game.ResetPractice(Car);
            Camera = Game.GetWorld()->SpawnActor<ACameraActor>();
            Camera->GetCameraComponent()->SetFieldOfView(!bFrames && FParse::Param(FCommandLine::Get(), TEXT("CarReview")) ? 38 : 86);
            Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
            Camera->GetCameraComponent()->SetPostProcessBlendWeight(0.f);
            IFileManager::Get().MakeDirectory(*Folder, true);
            Test.AddInfo(FString::Printf(TEXT("Style capture %s in %s"), *Style, *Folder));
        }

        bool Update() override
        {
            if (Index == 0 && Entered == 0 && !ApplyPreset()) return Finish(TEXT("Invalid timing preset or capture mode"));
            FViewport& Viewport = *GEngine->GameViewport->Viewport;
            const FIntPoint Size = Viewport.GetSizeXY();
            if (Game.GetWorld()->IsPaused()) return Finish(TEXT("Capture interrupted by pause"));
            if (bShadowRun) return CaptureShadowRun(Size);
            const FPose& Pose = Views[Index];
            const bool bOffscreen = FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen"));
            const bool bFullscreen = Viewport.GetWindowMode() == EWindowMode::Fullscreen;
            const double Now = FPlatformTime::Seconds();
            if (Entered == 0)
            {
                const bool bHigh = FCString::Strcmp(Pose.Name, TEXT("GrandstandHigh")) == 0;
                if (Pose.GrassLevel != INDEX_NONE || bHigh || FCString::Strcmp(Pose.Name, TEXT("GrandstandLow")) == 0)
                {
                    if (!OriginalDetail.IsSet()) OriginalDetail = Game.GetStyle()->GetDetail();
                    auto Detail = OriginalDetail.GetValue();
                    if (Pose.GrassLevel != INDEX_NONE) Detail.Grass = Pose.GrassLevel;
                    else Detail.Environment = bHigh ? 2 : 0;
                    Game.GetStyle()->ApplyDetail(Detail);
                }
                else if (OriginalDetail.IsSet() && Preset.IsEmpty())
                {
                    Game.GetStyle()->ApplyDetail(OriginalDetail.GetValue());
                    OriginalDetail.Reset();
                }
                // Only imported bodies have a single paint mesh to recolor for this shot.
                if (FCString::Strcmp(Pose.Name, TEXT("Orange")) == 0 && PaddleSkins::Equipped(Game.GetWorld()).Body)
                {
                    for (USceneComponent* Child : Car.GetSkinRoot()->GetAttachChildren())
                    {
                        auto* Body = Cast<UStaticMeshComponent>(Child);
                        if (!Body || Body->ComponentHasTag(TEXT("PaddleInk")) ||
                            GetNameSafe(Body->GetStaticMesh()) != PaddleSkins::Equipped(Game.GetWorld()).Body) continue;
                        Repainted = Cast<UMaterialInstanceDynamic>(Body->GetMaterial(0));
                        break;
                    }
                    if (!Repainted.IsValid()) return Finish(TEXT("Missing car paint instance"));
                    Repainted->SetVectorParameterValue(TEXT("Color"), PaddleSkins::CarPaint(true));
                }
                Entered = Now;
                if (bClubReview || FParse::Param(FCommandLine::Get(), TEXT("VenueReview")))
                {
                    // Start each still review at the opening pose, independent of
                    // shader compilation and automation startup time.
                    if (Index==0)
                        if (auto* Hour = Cast<APaddleBlueHour>(Game.GetStyle())) Hour->Passage = 7.;
                    const bool Overview = FCString::Strcmp(Pose.Name,TEXT("Overview")) == 0;
                    const bool Chase = FCString::Strcmp(Pose.Name,TEXT("Chase")) == 0;
                    Camera->GetCameraComponent()->SetFieldOfView(Overview ? (Pose.Eye.Z < 6400 ? 121.f : Pose.Eye.Z < 9000 ? 113.f : 90.f) : Chase ? 103.f : 86.f);
                }
                Camera->SetActorLocationAndRotation(Pose.Eye, (Pose.Aim - Pose.Eye).Rotation());
                Player.SetViewTarget(Camera);
                SettleFrames = 0;
            }
            // Pin the subjects, including during wall and airborne shots, while the world keeps ticking.
            const FVector CarPosition = Pose.bCollectPad && SettleFrames < 8
                ? FVector(Pose.Aim.X, Pose.Aim.Y, APaddleCar::RideHeight) : Pose.Car;
            Car.ResetTo(FTransform(FRotator(0, 0, Pose.bWall ? -90 : Pose.bRollingBoost ? 42 : 0), CarPosition));
            // Pose only the visible parts after ResetTo, without applying steering or thrust.
            if (Pose.Lock != 0.0)
            {
                for (USceneComponent* Hub : Car.GetWheelHubs())
                    if (Hub->GetRelativeLocation().X > 0) Hub->SetRelativeRotation(FRotator(0, Pose.Lock, 0));
            }
            if (Pose.bRollingBoost)
            {
                Car.BoostVisualStrength = 1.0;
                Car.UpdatePlumes();
                if (Car.BoostFX)
                {
                    // This pose resets every frame. Reconstitute a held jet for the still.
                    Car.BoostFX->SetBoost(true);
                    for (int32 Step = 0; Step < 20; ++Step)
                        Car.BoostFX->Advance(Car.GetPresentationRoot()->GetComponentTransform(), FVector::ZeroVector,
                            PaddleBoost::Rear(Car.GetVisualLayout()), false, 1. / 60., true);
                    Car.BoostFX->Draw();
                }
            }
            if (!bGoalFilm || SettleFrames<60) Game.GetBall()->ResetTo(Pose.Ball);
            if (bGoalFilm && SettleFrames==59)
            {
                InitialGoals = Game.GetGoalsScored();
                Game.GetBall()->Launch(FVector(3600.,0.,250.));
            }

            ++SettleFrames;
            if (bTiming ? Now - Entered < 2.0 : SettleFrames < 60) return false;
            if (Pose.PadIndex != INDEX_NONE && Game.GetArena()->IsPadAvailable(Pose.PadIndex) == Pose.bCollectPad)
                return Finish(TEXT("Unexpected pad state in boost pad review"));
            const FMinimalViewInfo& View = Player.PlayerCameraManager->GetCameraCacheView();
            if (!View.Location.Equals(Pose.Eye, 0.1) || !View.Rotation.Equals((Pose.Aim - Pose.Eye).Rotation(), 0.1))
            {
                Test.AddError(FString::Printf(TEXT("%s expected eye %s got %s rotation %s actor %s target %s paused %d"),
                    Pose.Name, *Pose.Eye.ToString(), *View.Location.ToString(), *View.Rotation.ToString(),
                    *Camera->GetActorLocation().ToString(), *GetNameSafe(Player.GetViewTarget()), Game.GetWorld()->IsPaused()));
                return Finish();
            }
            static auto* Scale = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
            static auto* VSync = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync"));
            static auto* Dynamic = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicRes.OperationMode"));
            const bool WhaleReview = !bTiming && FParse::Param(FCommandLine::Get(),TEXT("WhaleReview"));
            const FIntPoint Target = bTiming ? FIntPoint(3840,2160) :
                FParse::Param(FCommandLine::Get(), TEXT("LobbyPreviews")) ? FIntPoint(640,360) :
                (WhaleReview || bGoalFilm) ? FIntPoint(1920,1080) : FIntPoint(2560,1440);
            if (Size != Target || (Scale->GetFloat() != 100 && !bProfile) || Dynamic->GetInt() != 0)
            {
                Test.AddError(FString::Printf(TEXT("Unexpected capture settings: %dx%d scale %.1f dynamic %d"), Size.X, Size.Y, Scale->GetFloat(), Dynamic->GetInt()));
                return Finish();
            }
            if (bTiming)
            {
                if ((!bOffscreen && !bFullscreen) || GEngine->GetMaxFPS() > 0 || VSync->GetInt() != 0)
                    return Finish(TEXT("Timing requires fullscreen or explicit offscreen mode, no FPS cap and no VSync"));
                if (ProfileFrames >= 0)
                {
                    if (++ProfileFrames < 30) return false;
                    ProfileFrames = -1;
                    Entered = 0;
                    if (++Index < Views.Num()) return false;
                    return WriteTimes() ? Finish() : Finish(TEXT("Could not save StyleFrames.csv"));
                }
                if (!Preset.IsEmpty() && (Started == 0 || Now - Started >= 10.0) &&
                    (!(Game.GetStyle()->GetDetail() == ExpectedDetail) || Scalability::GetQualityLevels() != ExpectedLevels))
                    return Finish(TEXT("Active court or engine quality does not match the requested preset"));
                if (Started == 0)
                {
                    Started = LastFrame = Now;
                    PreviousFrame = GFrameCounter;
                    return false;
                }
                if (GFrameCounter != PreviousFrame + 1) return Finish(TEXT("Skipped frame in capture"));
                PreviousFrame = GFrameCounter;
                Frame.Values.Add((Now - LastFrame) * 1000);
                LastFrame = Now;
                GameThread.Values.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
                RenderThread.Values.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
                GPU.Values.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
                if (Now - Started < 10.0) return false;
                if (GPU.Values.Contains(0.0)) return Finish(TEXT("GPU timings unavailable"));
                if (!Preset.IsEmpty()) Rows += Preset + TEXT(",");
                Rows += FString::Printf(TEXT("%s,%s,%s,%d,%d,%d,%s,%d,%.4f,%s,%s,%s,%s\n"),
                    *Run, *Style, bProfile ? TEXT("Profile") : bOffscreen ? TEXT("Offscreen") : TEXT("Fullscreen"), Size.X, Size.Y, FMath::RoundToInt(Scale->GetFloat()),
                    Pose.Name, Frame.Values.Num(), Now-Started, *Frame.Summary(), *GameThread.Summary(),
                    *RenderThread.Summary(), *GPU.Summary());
                Frame = {}; GameThread = {}; RenderThread = {}; GPU = {};
                Started = 0;
                if (bProfile)
                {
                    // After the measured frames, so the profile never changes the recorded times.
                    UE_LOG(LogTemp, Display, TEXT("StyleProfile: GPU profile of view %s follows"), Pose.Name);
                    GEngine->Exec(Game.GetWorld(), TEXT("ProfileGPU"));
                    ProfileFrames = 0;
                    return false;
                }
            }
            else if (bGoalFilm)
            {
                const int32 FilmFrame = SettleFrames-60;
                if (!FApp::UseFixedTimeStep() || !FMath::IsNearlyEqual(FApp::GetFixedDeltaTime(),1./30.,1.e-6))
                    return Finish(TEXT("Goal review requires a fixed 30 fps step"));
                if (FilmFrame>0 && (GFrameCounter!=PreviousFrame+1 || FScreenshotRequest::IsScreenshotRequested()
                    || IFileManager::Get().FileSize(*PendingImage)<=0))
                    return Finish(TEXT("Missing frame in goal review"));
                if (FilmFrame==78)
                    return Finish(Game.GetGoalsScored()==InitialGoals+1 ? nullptr : TEXT("Expected one Free Play goal"));
                PreviousFrame = GFrameCounter;
                PendingImage = Folder / FString::Printf(TEXT("Goal_%04d.png"),FilmFrame);
                FScreenshotRequest::RequestScreenshot(PendingImage,false,false);
                return false;
            }
            else if (WhaleReview)
            {
                auto* Hour = Cast<APaddleBlueHour>(Game.GetStyle());
                if (!Hour || Views.Num()!=1 || !FApp::UseFixedTimeStep() ||
                    !FMath::IsNearlyEqual(FApp::GetFixedDeltaTime(),1./30.,1.e-6))
                    return Finish(TEXT("Whale review requires Blue Hour, -VenueReview and a fixed 30 Hz clock"));
                const int32 FilmFrame = SettleFrames-60;
                if (FilmFrame==0)
                {
                    OriginalDetail = Hour->GetDetail();
                    auto Detail = OriginalDetail.GetValue();
                    Detail.Environment = 2;
                    Hour->Passage = 0.;
                    Hour->ApplyDetail(Detail);
                }
                else if (GFrameCounter!=PreviousFrame+1 || FScreenshotRequest::IsScreenshotRequested()
                    || IFileManager::Get().FileSize(*PendingImage)<=0 || !FMath::IsNearlyEqual(Hour->Passage,FilmFrame/30.,.001))
                    return Finish(TEXT("Missing frame or unexpected animation time in whale passage"));
                if (FilmFrame==30*23) return Finish();
                PreviousFrame = GFrameCounter;
                PendingImage = Folder / FString::Printf(TEXT("Whale_%04d.png"),FilmFrame);
                FScreenshotRequest::RequestScreenshot(PendingImage,false,false);
                return false;
            }
            else if (PendingImage.IsEmpty())
            {
                PendingImage = Folder / FString::Printf(TEXT("Style_%s_%s.png"), *Style, Pose.Name);
                FScreenshotRequest::RequestScreenshot(PendingImage, false, false);
                return false;
            }
            else
            {
                if (Now - Entered > 60) return Finish(TEXT("Timeout waiting for screenshot"));
                if (FScreenshotRequest::IsScreenshotRequested() || IFileManager::Get().FileSize(*PendingImage) <= 0) return false;
                PendingImage.Reset();
            }
            Entered = 0;
            if (++Index < Views.Num()) return false;
            if (bClubReview && ++CapturedVenues < int32(EPaddleVisualStyle::Count))
            {
                const auto Next = EPaddleVisualStyle((int32(FirstVenue)+CapturedVenues)%int32(EPaddleVisualStyle::Count));
                if (!Game.SetVisualStyle(Next,FirstDetail) || Game.GetStyle()->GetStyle()!=Next)
                    return Finish(TEXT("Failed to load venue during club review"));
                Style = FString(PaddleStyle::GetName(Next)).Replace(TEXT(" "), TEXT(""));
                Index = 0;
                return false;
            }
            if (bTiming && !WriteTimes()) return Finish(TEXT("Could not save StyleFrames.csv"));
            return Finish();
        }
    };

    static bool Run(FAutomationTestBase& Test, bool bTiming)
    {
        const TCHAR* Flag = bTiming ? TEXT("StyleFrames") : TEXT("StyleScreens");
        if (!FParse::Param(FCommandLine::Get(), Flag)) return true;
        UWorld* World = AutomationCommon::GetAnyGameWorld();
        auto* Game = World ? World->GetAuthGameMode<APaddleGameMode>() : nullptr;
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Car = PC ? Cast<APaddleCar>(PC->GetPawn()) : nullptr;
        if (!Game || !Car || !Game->GetBall() || !Game->GetStyle() || Game->IsDuel() || !GEngine->GameViewport ||
            !GEngine->GameViewport->Viewport || (bTiming && FApp::UseFixedTimeStep()))
        {
            Test.AddError(TEXT("Style captures require a rendered practice session and frame timing needs a real clock"));
            return false;
        }
        FString Requested;
        EPaddleVisualStyle Expected;
        if (FParse::Value(FCommandLine::Get(), TEXT("PaddleStyle="), Requested) &&
            (!PaddleStyle::Parse(Requested, Expected) || Expected != Game->GetStyle()->GetStyle()))
        {
            Test.AddError(TEXT("Requested style is unavailable. Refusing to record the fallback."));
            return false;
        }
        AStaticMeshActor* Probe = nullptr;
        if (FParse::Param(FCommandLine::Get(), TEXT("StyleShadowRun")) &&
            (bTiming || !FParse::Param(FCommandLine::Get(), TEXT("StyleLighting"))))
        {
            Test.AddError(TEXT("Shadow run requires -StyleScreens -StyleLighting"));
            return false;
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("StyleLighting")) &&
            (Game->GetStyle()->GetStyle() != EPaddleVisualStyle::Stadium || FParse::Param(FCommandLine::Get(), TEXT("NoSampleGrass"))))
        {
            Test.AddError(TEXT("Lighting comparisons need Stadium with its grass material loaded."));
            return false;
        }
        if (!bTiming && FParse::Param(FCommandLine::Get(), TEXT("StyleProbe")))
        {
            Probe = SpawnProbe(*World);
            if (!Probe)
            {
                Test.AddError(TEXT("Scale probe failed. Check LFS assets, bounds, pivot and M_ProbeBlue binding."));
                return false;
            }
        }
        ADD_LATENT_AUTOMATION_COMMAND(FCapture(Test, *Game, *PC, *Car, bTiming, Probe));
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleStyleScreensTest, "PaddleLeague.Style.Samples",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)
bool FPaddleStyleScreensTest::RunTest(const FString&)
{
    return PaddleBaseline::Run(*this, false);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleStyleFramesTest, "PaddleLeague.Style.FrameTimes",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)
bool FPaddleStyleFramesTest::RunTest(const FString&)
{
    return PaddleBaseline::Run(*this, true);
}
#endif
