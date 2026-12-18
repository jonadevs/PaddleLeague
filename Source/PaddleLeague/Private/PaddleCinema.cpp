#include "PaddleCinema.h"
#include "Camera/CameraTypes.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "PaddleArena.h"
#include "PaddleCar.h"
#include "PaddleCourtStyle.h"
#include "PaddleGameMode.h"
#include "PaddleLan.h"
#include "PaddlePlayerController.h"

const FPaddleCinema::FVenue& FPaddleCinema::Profile(EPaddleVisualStyle Style)
{
    // Eye and target move independently. Follow the train and parcel across
    // the end wall, look sideways for the vents and kilns, tilt up for sky.
    // Indexed in EPaddleVisualStyle order. The last two columns set the
    // lineup bearing in degrees and lamp pulse speed in radians per second.
    static const FVenue Venues[] =
    {
        {TEXT("MEADOW PARK"), {255,208,92},
            {-3690,-1840,1840}, {-260,620,740}, {6400,700,780}, {6600,-340,1580}, 94,76,  18,3.8f},
        {TEXT("ARCADE GALLERY"), {93,244,215},
            {-3550,0,1510}, {-340,0,420}, {5950,0,620}, {5950,0,1130}, 91,63,   0,4.2f},
        {TEXT("MOUNTAIN PASS"), {141,247,205},
            {-2410,-2610,730}, {-1190,410,1680}, {5900,1820,2100}, {6800,-1240,2790}, 91,78, -31,1.9f},
        {TEXT("ATLANTIC COAST"), {95,226,250},
            {-1990,2600,1430}, {1240,-490,1790}, {8250,-1520,390}, {8310,630,360}, 90,73,  26,2.4f},
        {TEXT("HARBOUR FRONT"), {255,211,137},
            {-3550,-1570,1290}, {80,1310,940}, {7440,1510,580}, {8320,-480,1480}, 89,75, -22,2.5f},
        {TEXT("BOTANICAL GARDEN"), {159,238,140},
            {-3270,-1920,1140}, {760,-1190,880}, {-810,5770,1140}, {1700,5770,1480}, 94,78,  75,2.2f},
        {TEXT("MODEL RAILWAY"), {255,201,97},
            {-1880,2220,1120}, {460,-980,750}, {8000,-2540,1170}, {8000,1930,1460}, 88,69, -12,3.5f},
        {TEXT("REHEARSAL HALL"), {255,207,110},
            {-3470,2390,1710}, {-520,-540,610}, {6700,0,770}, {6700,0,1260}, 88,71, 0,3.2f},
        {TEXT("KELP FOREST"), {111,233,255},
            {-3150,1340,690}, {-380,-760,1300}, {10700,-2860,1720}, {10700,2190,2420}, 93,78, -25,1.8f},
        {TEXT("POTTERY TERRACE"), {255,164,88},
            {3150,1920,1670}, {-950,1490,650}, {1360,-6300,660}, {-1330,-6300,1040}, 92,78, -78,3.6f},
        {TEXT("PAPER THEATRE"), {171,242,178},
            {-2870,-2370,720}, {350,460,1480}, {6900,-1270,510}, {7520,120,1280}, 88,73, -17,2.7f},
        {TEXT("ARCTIC SORTING HALL"), {255,186,105},
            {-2430,2170,1730}, {640,-1430,850}, {7230,-1530,1530}, {7250,1710,1060}, 84,67,  14,3.1f},
        {TEXT("SOLAR OBSERVATORY"), {112,197,255},
            {-3470,-2390,1710}, {-520,540,610}, {6400,-610,1580}, {6400,840,1910}, 88,71, 0,3.2f}
    };
    static_assert(UE_ARRAY_COUNT(Venues)==int32(EPaddleVisualStyle::Count));
    check(Supports(Style));
    return Venues[int32(Style)];
}

void FPaddleCinema::Restore()
{
    for (auto& Driver : Staged)
    {
        if (auto* Car = Driver.Get())
            Car->GetPresentationRoot()->SetRelativeLocationAndRotation(FVector::ZeroVector,FQuat::Identity);
        Driver.Reset();
    }
    Shot = EShot::None;
    Team = Mvp = 0;
}

void FPaddleCinema::Reset()
{
    if (Active()) Restore();
    *this = {};
}

void FPaddleCinema::Skip(APaddlePlayerController& Player)
{
    if (Shot==EShot::Victory) bFinished = true;
    else if (Active())
    {
        bSkipIntro = true;
        if (auto* Game = Player.GetWorld()->GetAuthGameMode<APaddleGameMode>()) Game->SkipIntroduction();
    }
    Restore();
}

bool FPaddleCinema::Camera(FMinimalViewInfo& View) const
{
    if (!Active()) return false;
    View.Location = Eye;
    View.Rotation = (Focus-Eye).Rotation();
    View.FOV = Lens;
    return true;
}

void FPaddleCinema::Update(APaddlePlayerController& Player, double Delta)
{
    auto* World = Player.GetWorld();
    auto* Game = World->GetAuthGameMode<APaddleGameMode>();
    auto* Lan = World->GetGameState<APaddleLanState>();
    auto* Style = PaddleLan::LocalStyle(World);
    if ((!Game && !Lan) || !Style || !Supports(Style->GetStyle()) || Player.InLobby())
        return Reset();

    FPaddleScore Score;
    if (Lan) Score = Lan->Score;
    else Score.Capture(*Game);
    if (Score.Phase==EDuelPhase::Training) return Reset();
    if (Match!=Score.Stats.MatchId || Venue!=Style->GetStyle())
    {
        Reset();
        Match = Score.Stats.MatchId;
        Venue = Style->GetStyle();
    }
    bOvertime = Score.bOvertime && (Score.Phase==EDuelPhase::Countdown ||
        Score.Phase==EDuelPhase::Kickoff || Score.Phase==EDuelPhase::Playing);
    const bool Opening = Score.Phase==EDuelPhase::Countdown && Score.PhaseTime>Countdown && !bSkipIntro;
    const bool Winner = Score.Phase==EDuelPhase::Finished && Score.Blue!=Score.Orange && !bFinished;
    if (!Opening && !Winner)
    {
        if (Active()) Restore();
        return;
    }

    EShot Next = EShot::Victory;
    if (Opening)
    {
        const double Host = FMath::Max(0.,Intro+Countdown-Score.PhaseTime);
        Elapsed = Lan && Active() ? FMath::Clamp(Elapsed+Delta,Host,Host+.033) : Host;
        Next = Elapsed<Sweep ? EShot::Venue : Elapsed<Sweep+Lineup ? EShot::Blue : EShot::Orange;
        Progress = Next==EShot::Venue ? Elapsed/Sweep :
            FMath::Clamp((Elapsed-Sweep-(Next==EShot::Orange ? Lineup : 0.))/Lineup,0.,1.);
    }
    else
    {
        if (Shot!=EShot::Victory) FinishTime = World->GetTimeSeconds();
        Progress = (World->GetTimeSeconds()-FinishTime)/Final;
        if (Progress>=1.) return Skip(Player);
    }
    if (Shot!=Next) Restore();
    Shot = Next;
    const double Ease = FMath::SmoothStep(0.,1.,Progress);
    if (Shot==EShot::Venue)
    {
        const auto& Path = Profile(Venue);
        Eye = FMath::Lerp(Path.From,Path.To,Ease);
        // Even a full-size Reshuffle pillar can stand on the diagonal route.
        const auto Map = Lan ? Lan->Lobby.Map : Game->GetArena()->GetMap();
        if (Map==EPaddleMap::Reshuffle) Eye.Z = FMath::Max(Eye.Z,1150.);
        Focus = FMath::Lerp(Path.LookFrom,Path.LookTo,Ease);
        Lens = FMath::Lerp(Path.Wide,Path.Tight,float(Ease));
        return;
    }

    // Only the cosmetic root moves. The ball, chassis, spawn choices and
    // recorded replay transforms remain in the authoritative simulation.
    bOrange = Winner ? Score.Orange>Score.Blue : Shot==EShot::Orange;
    const int32 Count = Lan ? Lan->Lobby.Capacity() : 2;
    Team = 0;
    for (int32 I=0; I<Count; ++I)
    {
        if (Lan && !Lan->Lobby.Occupied(I)) continue;
        if ((Lan ? Lan->Lobby.Players[I].bOrange : I==1)==bOrange) Team |= 1<<I;
    }
    Mvp = Winner ? Score.Stats.MvpMask(Team) : 0;
    const bool Pair = (Team & (Team-1))!=0;
    const double Bearing = Profile(Venue).Bearing;
    const FRotator Stage(0.,Bearing,0.);
    const FVector Mark(1390.,-420.,APaddleCar::RestMassHeight);
    const double Side = bOrange ? -1. : 1.;
    int32 Slot = 0;
    for (int32 I=0; I<Count; ++I)
    {
        if (!(Team & (1<<I))) continue;
        const double Lane = Pair ? (Slot++ ? 1. : -1.) : 0.;
        auto* Car = Lan ? Lan->Cars[I].Get() : I ? Game->GetRivalCar() : Player.GetPawn<APaddleCar>();
        if (!IsValid(Car)) continue;
        Staged[I] = Car;
        const FVector Position = Mark+Stage.RotateVector(FVector(Pair && (Mvp & (1<<I)) ? -26. : 0.,Lane*102.,0.));
        const auto Pose = APaddleCar::PlacementFor(Position,Bearing+180.+(Pair ? Lane*32. : Side*44.));
        Car->GetPresentationRoot()->SetWorldLocationAndRotation(Pose.GetLocation(),Pose.GetRotation());
    }
    const double Arc = Side*(Winner ? -.47+.94*Ease : -.25+.51*Ease);
    const double Range = (Pair ? 448. : 265.)*(1.-.14*Ease);
    Eye = Mark+Stage.RotateVector(FVector(-Range*FMath::Cos(Arc),Range*FMath::Sin(Arc), (Pair ? 97. : 58.)-39.*Ease));
    // Frame the wheels above the lower third, including the nearer car in doubles.
    Focus = Mark+Stage.RotateVector(FVector(0.,Pair ? 0. : -Side*9.,Pair ? -16. : -5.));
    Lens = Pair ? 56.f : 48.f;
}
