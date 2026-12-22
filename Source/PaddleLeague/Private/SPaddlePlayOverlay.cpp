#include "SPaddlePlayOverlay.h"
#include "PaddleTouring.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerState.h"
#include "PaddleCar.h"
#include "PaddleCareer.h"
#include "PaddleFreePlay.h"
#include "PaddleGameMode.h"
#include "PaddlePhysics.h"
#include "PaddlePlayerController.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

extern ENGINE_API float GAverageFPS;

namespace
{
    using Touring::Honey;
    using Touring::Cream;
    using Touring::Pine;
    using Touring::TeamBlue;
    const auto Orange = Touring::TeamOrange;
    const auto Panel = Pine.CopyWithNewOpacity(.95f);
    const FLinearColor Rule(1,1,1,.26f);
    const FSlateRoundedBoxBrush KeyOutline(FLinearColor::Transparent, 6.f, Cream, 1.6f);
    const FSlateRoundedBoxBrush Round(Cream);
    const FSlateRoundedBoxBrush Circle(FLinearColor::Transparent, 13.f, Cream, 1.6f);
    const FSlateRoundedBoxBrush ActiveKey(FLinearColor::Transparent, 6.f, Pine, 1.6f);
    const FSlateRoundedBoxBrush ActiveCircle(FLinearColor::Transparent, 13.f, Pine, 1.6f);
    using Vec = FVector2f;

    struct FLayout
    {
        float Scale;
        Vec Size;
        Vec Origin;

        FLayout(const FGeometry& G, bool bPreview = false)
        {
            Size = Vec(G.GetLocalSize());
            Scale = bPreview ? 1.f : FMath::Max(.01f, FMath::Min(Size.X/1280, Size.Y/720));
            Size /= Scale;
            Origin = (Size - Vec(1280,720)) * .5f;
        }
    };

    // Rows from Side on are the switches in the right column: Show while driving, then Unlimited boost.
    Vec Button(int32 I, int32 Side) { return I >= Side ? Vec(879,474+62*(I-Side)) : Vec(64,255+62*I); }

    Vec ResultButton(int32 Row) { return Vec(76,312+68*Row); }
    const Vec ResultSize(332,62);
    const Vec PracticeButton(890,533);

    int32 HitResult(const FGeometry& G, const FPointerEvent& E, const APaddlePlayerController& Player)
    {
        const FLayout L(G);
        const Vec P = Vec(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / L.Scale - L.Origin;
        int32 Row = 0;
        for (int32 Choice = 0; Choice <= APaddlePlayerController::PracticeResult; ++Choice)
        {
            if (!Player.HasResultChoice(Choice)) continue;
            const Vec D = P-(Choice == APaddlePlayerController::PracticeResult ? PracticeButton : ResultButton(Row++));
            if (D.X >= 0 && D.Y >= 0 && D.X <= ResultSize.X && D.Y <= ResultSize.Y) return Choice;
        }
        return INDEX_NONE;
    }

    int32 Hit(const FGeometry& G, const FPointerEvent& E, const APaddlePlayerController& Player)
    {
        const FLayout L(G);
        const Vec P = Vec(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / L.Scale - L.Origin;
        const int32 Side = Player.InGuidedPractice() ? 3 : 4;
        const int32 Rows = Player.PauseRows();
        for (int32 I=0; I<Rows; ++I)
        {
            const Vec D = P-Button(I,Side);
            if (D.X >= 0 && D.Y >= 0 && D.X <= (I>=Side ? 325 : 308) && D.Y < (I>=Side ? 44 : 56)) return I;
        }
        return INDEX_NONE;
    }

    struct FPainter
    {
        const FGeometry& G;
        FSlateWindowElementList& Out;
        int32 Layer;
        FLayout L;
        FLinearColor Tint;

        FPaintGeometry Geo(Vec P, Vec Size, float Shear = 0) const
        {
            return G.ToPaintGeometry(Size, FSlateLayoutTransform(L.Scale,P*L.Scale),
                FSlateRenderTransform(FShear2D(Shear,0.f)), Vec(.5f,.5f));
        }

        void Box(Vec P, Vec Size, FLinearColor Color, float Shear = 0, const FSlateBrush* Brush = nullptr)
        {
            if (Size.X <= 0 || Size.Y <= 0) return;
            FSlateDrawElement::MakeBox(Out,++Layer,Geo(P,Size,Shear),
                Brush ? Brush : &Touring::Tile,ESlateDrawEffect::None,Color*Tint);
        }

        void Stroke(Vec P, TArray<Vec> Points, FLinearColor Color, float Width = 2)
        {
            FSlateDrawElement::MakeLines(Out,++Layer,Geo(P,{200,100}),MoveTemp(Points),
                ESlateDrawEffect::None,Color*Tint,true,Width);
        }

        // Anchor at the vertical middle of the text. Align 0, .5 and 1 are left, centre and right.
        void Label(Vec P, const FString& Text, int32 Pt, FLinearColor Color, float Align=0, bool Bold=true, bool Shadow=false)
        {
            const auto Font = Touring::Font(Pt,Bold);
            const Vec Size = Touring::Measure(Text,Font);
            P -= Vec(Size.X*Align,Size.Y*.5f);
            if (Shadow) FSlateDrawElement::MakeText(Out,++Layer,Geo(P+Vec(1,2),Size),Text,Font,
                ESlateDrawEffect::None,FLinearColor(0,0,.01f,.75f)*Tint);
            FSlateDrawElement::MakeText(Out,++Layer,Geo(P,Size),Text,Font,ESlateDrawEffect::None,Color*Tint);
        }

        float Width(const FString& Text, int32 Pt) const
        {
            const auto Font = Touring::Font(Pt);
            return Touring::Measure(Text,Font).X;
        }

        void Key(Vec P, const FString& Text, float W, bool bRound=false, FLinearColor Ink=Cream)
        {
            const auto* Outline = Ink == Pine ? (bRound ? &ActiveCircle : &ActiveKey) : (bRound ? &Circle : &KeyOutline);
            if (!bRound) W = FMath::Max(W,Touring::Measure(Text,Touring::Font(13,false)).X+12);
            Box(P-Vec(W/2,13),{W,26},FLinearColor::Transparent,0,Outline);
            Label(P,Text,13,Ink,.5f,false);
        }

        void Broadcast(const FPaddleMatchHUD& Match, const APaddlePlayerController& Player);
        void Scoreboard(const FPaddleMatchHUD& Match);
        void PlayerPings(const APaddleLanState& Lan);
        void Warmup(const APaddleLanState& Lan, const APaddlePlayerController& Player);
        float Teammate(const FPaddleMatchHUD& Match, const FPaddlePreferences& Pref);
        float QuickChat(const APaddleLanState& Lan, const APaddlePlayerController& Player, float Top);
        void MatchStats(const FPaddleMatchHUD& Match, bool Finished, bool Aggregate, float SidebarTop);
        void CareerRecap(const FPaddleMatchHUD& Match, const UPaddleCareerSave& Save);
        void MatchDetails(const FPaddleMatchHUD& Match, bool Shift, float RightBottom);
        void Results(const FPaddleMatchHUD& Match, const APaddlePlayerController& Player);
        void Network(const APaddleLanState& Lan, const APaddlePlayerController& Player);
        void Meter(EPaddleBoostMeter Type, int32 Value, bool bFast);
        void FocusBall(Vec Center, float Radius, float Gap, bool bOutline);
        void BallCam(const APaddlePlayerController& Player, bool bTracking, float Age);
        void Shortcuts(const APaddlePlayerController& Player, bool bPause);
        void ChallengeCard(const APaddlePlayerController& Player, const FPaddleChallenges& Run, bool Paused);
        void LessonCard(const APaddlePlayerController& Player, const APaddleGameMode& Game, bool Paused);
        void Pause(const APaddlePlayerController& Player, const APaddleGameMode* Game);
    };

    void FPainter::Broadcast(const FPaddleMatchHUD& Match, const APaddlePlayerController& Player)
    {
        const auto& Film = Player.Cinema;
        using Shot = FPaddleCinema::EShot;
        const bool Venue = Film.Shot==Shot::Venue;
        const bool Final = Film.Shot==Shot::Victory;
        const auto& Court = FPaddleCinema::Profile(Film.Venue);
        const auto Team = Film.bOrange ? Orange : TeamBlue;
        const auto Accent = Final ? Honey : Venue ? FLinearColor::FromSRGBColor(Court.Accent) : Team;
        const FLinearColor Ink(.005f,.011f,.02f,1.f);
        const float W = L.Size.X, H = L.Size.Y, Mid = W*.5f;
        const float In = FMath::SmoothStep(0.f,.14f,float(Film.Progress));
        const float Outgoing = FMath::SmoothStep(.89f,1.f,float(Film.Progress));
        const float Bar = L.Origin.Y+50.f;
        Box({0,0},{W,Bar},Ink);
        Box({0,H-Bar},{W,Bar},Ink);
        const Vec Top(43,Bar-25);
        for (int I=0; I<3; ++I)
            Box(Top+Vec(I*10.f,-9),{6,18},I==2 ? Accent : Cream,-.34f);
        Label(Top+Vec(42,0),TEXT("PADDLE LEAGUE"),14,Cream);
        const FString Name = FString(PaddleStyle::GetName(Film.Venue)).ToUpper();
        const FString Header = Final ? FString::Printf(TEXT("FULL TIME     %d   –   %d"),Match.Score.Blue,Match.Score.Orange) :
            Venue ? Court.Subtitle : Name;
        Label({W-44,Top.Y},Header,14,Accent,1);
        const float Base = H-Bar;
        FSlateDrawElement::MakeGradient(Out,++Layer,Geo({0,Base-203},{W,203}),
            {FSlateGradientStop(Vec(0,0),Ink.CopyWithNewOpacity(0.f)),
             FSlateGradientStop(Vec(0,202),Ink.CopyWithNewOpacity(.94f))},Orient_Horizontal);
        const FString Side = Film.bOrange ? TEXT("ORANGE") : TEXT("BLUE");
        const FString Title = Venue ? Name : Final ? Side+TEXT(" WINS") : Side+TEXT(" TEAM");
        const float Y = Base-88.f+(1.f-In)*15.f;
        Touring::Label(G,Out,Layer,L.Scale,{Mid,Y},Title,Touring::Title(53),Cream,840);
        FString Detail;
        if (Venue) Detail = Match.bOnline ? TEXT("PRIVATE MATCH") : Match.ChampionshipRound ?
            FString::Printf(TEXT("CHAMPIONSHIP     /     ROUND %d"),Match.ChampionshipRound) : TEXT("BOT MATCH");
        else
        {
            const auto Drivers = [&](uint8 Mask)
            {
                FString Names;
                for (int32 I=0; I<Match.Drivers; ++I)
                {
                    if (!(Mask & (1<<I))) continue;
                    if (!Names.IsEmpty()) Names += TEXT("    /    ");
                    Names += Match.Names[I];
                }
                return Names;
            };
            Detail = Drivers(Film.Team);
            if (Final && Film.Mvp)
            {
                // Both winners still get a name on screen if only one earned MVP.
                const bool Shared = (Film.Mvp & (Film.Mvp-1))!=0;
                Detail = FString(Shared ? TEXT("SHARED MVP     ") : TEXT("MVP     "))+Drivers(Film.Mvp);
                if (Film.Team!=Film.Mvp) Detail += TEXT("     /     ")+Drivers(Film.Team & ~Film.Mvp);
            }
        }
        int32 Pt = 18;
        while (Pt>10 && Width(Detail,Pt)>W-280) --Pt;
        const float Edge = Width(Detail,Pt)*.5f+22;
        Label({Mid,Y+53},Detail,Pt,Cream,.5f);
        for (float S : {-1.f,1.f})
            Box({Mid+S*(Edge+29)-29,Y+52},{58*In,3},Accent,-.35f);

        const float Time = Film.Shot==Shot::Venue ? Film.Progress*FPaddleCinema::Sweep :
            FPaddleCinema::Sweep+FPaddleCinema::Lineup*(Film.Progress+(Film.bOrange ? 1. : 0.));
        const float Portion = Final ? float(Film.Progress) : Time/FPaddleCinema::Intro;
        Box({0,Base},{W,2},Rule);
        Box({0,Base},{W*Portion,2},Accent);
        Label({44,Base+25},Final ? TEXT("VICTORY") : Venue ? TEXT("ARENA") : TEXT("STARTING LINEUP"),13,Accent);
        const auto Prompt = Player.UsesMenuGamepad() ? (Player.UsesPlayStation() ? TEXT("Cross") : TEXT("A")) : TEXT("Enter");
        Key({W-176,Base+25},Prompt,70);
        Label({W-128,Base+25},Final ? TEXT("Results") : Match.bOnline ? TEXT("Car view") : TEXT("Skip intro"),13,Cream);
        const float Cut = FMath::Max(1.f-FMath::SmoothStep(0.f,.055f,float(Film.Progress)),Outgoing);
        if (Cut>0) Box({0,0},L.Size,Ink.CopyWithNewOpacity(.82f*Cut));
    }

    void FPainter::Scoreboard(const FPaddleMatchHUD& Match)
    {
        const auto& Score = Match.Score;
        const int32 Seconds = Score.bOvertime ? FMath::FloorToInt(Score.Clock) : FMath::CeilToInt(Score.Clock);
        const FString Clock = FString::Printf(TEXT("%s%d:%02d"), Score.bOvertime ? TEXT("+") : TEXT(""),
            Seconds / 60, Seconds % 60);
        const Vec C(L.Size.X*.5f,54);
        // MakeText does not shape monospaced text like STextBlock. Give each
        // digit a fixed cell so the scoreboard stays still as the clock ticks.
        constexpr float Digit = 25.f;
        constexpr float Colon = 12.f;
        const float ClockWidth = (Clock.Len()-1)*Digit + Colon;
        const float Half = ClockWidth*.5f + 18;
        const float Side = FMath::Max(Score.Blue,Score.Orange) >= 10 ? 148 : 128;
        Box(C-Vec(Half+Side,30),{2*(Half+Side),60},Panel);
        float Offset = -ClockWidth*.5f;
        for (const TCHAR Ch : Clock)
        {
            const float Cell = Ch == ':' ? Colon : Digit;
            Label(C+Vec(Offset+Cell*.5f,0),FString::Chr(Ch),26,!Score.bOvertime && Seconds <= 10 ? Orange : Cream,.5f);
            Offset += Cell;
        }
        for (const int Sign : {-1,1})
        {
            const bool Blue = Sign < 0;
            const bool Local = Blue != Match.bOrange;
            const FLinearColor Team = Blue ? TeamBlue : Orange;
            const float X = Sign*(Half+Side);
            if (Match.BestOf > 1)
            {
                const int32 Wins = Blue ? Match.Series.Blue : Match.Series.Orange;
                const Vec Base = C+Vec(X+Sign*76,0);
                Box(Base-Vec(58,30),{116,60},Panel);
                Label(Base-Vec(0,8),FString::Printf(TEXT("BEST OF %d"),Match.BestOf),11,Cream,.5f);
                const int32 Target = Match.BestOf / 2 + 1;
                for (int32 I = 0; I < Target; ++I)
                    Box(Base+Vec((I-(Target-1)*.5f)*23-9,9),{18,7},I < Wins ? Team : Cream.CopyWithNewOpacity(.24f));
            }
            Box(C+Vec(X+Sign*9-3,-30),{6,60},Team);
            Box(C+Vec(Sign*Half,-20),{1.5f,40},Rule);
            const FString Points = FString::FromInt(Blue ? Score.Blue : Score.Orange);
            Label(C+Vec(Sign*(Half+Side*.26f),0),Points,Points.Len()>2 ? 24 : 32,Cream,.5f);
            Label(C+Vec(Sign*(Half+Side-37),0),Match.bDoubles ? (Local ? TEXT("US") : TEXT("THEM")) :
                Local ? TEXT("YOU") : Match.bOnline ? TEXT("OPP") : Match.RivalName.IsEmpty() ? TEXT("BOT") : *Match.RivalName.ToUpper(),
                Local || Match.RivalName.IsEmpty() ? 15 : 13,Team,.5f);
        }
    }

    float FPainter::QuickChat(const APaddleLanState& Lan, const APaddlePlayerController& Player, float Top)
    {
        const auto& Chat = Player.GetQuickChat();
        const int32 Local = Lan.LocalSeat();
        if (!Lan.Lobby.Human(Local) || Lan.Lobby.Humans() < 2) return Top;
        const double Now = FPlatformTime::Seconds();
        const bool Final = Lan.Score.Phase == EDuelPhase::Finished;
        const bool Open = Chat.Open(Now,Final);
        const bool Pad = Open ? Chat.Pad : Player.UsesMenuGamepad();
        const TCHAR* Keys[] = {TEXT("1"),TEXT("2"),TEXT("3"),TEXT("4"),TEXT("5")};
        const TCHAR* Directions[] = {TEXT("Up"),TEXT("Right"),TEXT("Down"),TEXT("Left")};
        const TCHAR* Groups[] = {TEXT("Team"),TEXT("Praise"),TEXT("Reply"),TEXT("Mute"),TEXT("Tactics")};
        const auto Shortcut = [&](int32 I) {
            if (I == PaddleChat::Tactics)
                return Pad && !Player.IsBoundToControl(EKeys::Gamepad_FaceButton_Right) ?
                    (Player.UsesPlayStation() ? TEXT("Circle") : TEXT("B")) : Keys[I];
            return Pad && (Final || !Player.IsBoundToControl(PaddleChat::Direction(I))) ? Directions[I] : Keys[I];
        };
        // The results screen has two free columns below the stats table.
        Vec P = Final ? L.Origin+Vec(482,545) : Vec(26,Top);
        constexpr float W = 364;
        if (Open)
        {
            const auto Accent = PaddleChat::TeamOnly(Chat.Group) ?
                (Lan.Lobby.Players[Local].bOrange ? Orange : TeamBlue) : Honey;
            const auto Scope = PaddleChat::TeamOnly(Chat.Group) ? TEXT("Teammates only") :
                Chat.Group == PaddleChat::Mute ? TEXT("Only you") : TEXT("Everyone");
            const int32 Rows = Chat.Group == PaddleChat::Mute ?
                (Chat.MuteAll ? 1 : Lan.Lobby.Humans()) : PaddleChat::Choices;
            const float Height = 46 + 30*Rows;
            Box(P,{W,Height},Panel,0,&Touring::Button);
            Label(P+Vec(16,19),Groups[Chat.Group],15,Accent);
            Label(P+Vec(W-16,19),Scope,12,Touring::Muted,1,false);
            const float Fraction = float((Chat.PickUntil-Now)/PaddleChat::PickSeconds);
            Box(P+Vec(14,36),{(W-28)*Fraction,2},Accent);
            int32 Row = 0;
            for (int32 I=0; I<PaddleChat::Choices; ++I)
            {
                const FString Option = Chat.Option(Lan.Lobby,Local,I);
                if (Option.IsEmpty()) continue;
                const Vec R = P+Vec(0,55+30*Row++);
                Box(R+Vec(14,-12),{66,24},Touring::Surface);
                Label(R+Vec(47,0),Shortcut(I),12,Accent,.5f);
                int32 Pt = 14;
                while (Pt > 8 && Width(Option,Pt) > W-104) --Pt;
                Label(R+Vec(92,0),Option,Pt,Cream);
            }
            P.Y += Height+8;
        }
        else if (Final || Lan.Score.Phase == EDuelPhase::Countdown)
        {
            const bool TeamCalls = !Final && (PaddleChat::Recipients(Lan.Lobby, Local, 0) & ~(1 << Local));
            const float HelpHeight = Final ? 62.f : TeamCalls ? 128.f : 98.f;
            Box(P,{W,HelpHeight},Panel);
            Label(P+Vec(16,17),TEXT("Quick chat"),14,Honey);
            if (Chat.MuteAll) Label(P+Vec(W-16,17),TEXT("Muted"),12,Touring::Muted,1);
            int32 Row = 0;
            for (int32 I=0; I<=PaddleChat::Tactics; ++I)
            {
                if ((PaddleChat::TeamOnly(I) && !TeamCalls) || (Final && I == PaddleChat::Reactions)) continue;
                const Vec R = P+Vec(16+172*(Row%2),45+30*(Row/2));
                ++Row;
                Label(R,Shortcut(I),12,Honey);
                Label(R+Vec(Pad ? 60 : 22,0),Groups[I],13,Cream);
            }
            P.Y += HelpHeight+8;
        }
        if (Final) P = L.Origin+Vec(858,545);
        if (Now < Chat.NoticeUntil)
        {
            Box(P,{W,34},Panel);
            Touring::Label(G,Out,Layer,L.Scale,P+Vec(W*.5f,17),Chat.Notice,Touring::Font(13),Honey*Tint,W-28);
            P.Y += 39;
        }
        for (const auto& Line : Chat.Lines)
        {
            if (Now >= Line.Until || !Lan.Lobby.Occupied(Line.Seat)) continue;
            const auto& Sender = Lan.Lobby.Players[Line.Seat];
            const auto Color = Sender.bOrange ? Orange : TeamBlue;
            const bool Team = PaddleChat::TeamOnly(Line.Id / PaddleChat::Choices);
            const FString Text = PaddleChat::Phrase(Line.Id);
            FString Name = Line.Seat == Local ? FString(TEXT("You")) : Sender.Name;
            const float X = Team ? 70.f : 14.f;
            const float Available = W-X-Width(Text,14)-30;
            if (Width(Name,13) > Available)
            {
                while (!Name.IsEmpty() && Width(Name+TEXT("..."),13) > Available) Name.LeftChopInline(1);
                Name += TEXT("...");
            }
            const float Alpha = Tint.A;
            Tint.A *= FMath::Min(1.f,float(Line.Until-Now)*3);
            Box(P,{W,35},Panel);
            Box(P+Vec(1,4),{4,27},Color);
            if (Team) Label(P+Vec(14,17),TEXT("TEAM"),10,Honey);
            Label(P+Vec(X,17),Name,13,Color);
            Label(P+Vec(X+Width(Name,13)+14,17),Text,14,Cream);
            Tint.A = Alpha;
            P.Y += 40;
        }
        return Final ? Top : P.Y;
    }

    void FPainter::PlayerPings(const APaddleLanState& Lan)
    {
        const auto& Lobby = Lan.Lobby;
        const int32 Local = Lan.LocalSeat();
        const Vec Top(L.Size.X-269,65);
        int32 Row = 0;
        for (int32 Team = 0; Team < 2; ++Team)
            for (int32 Seat = 0; Seat < Lobby.Capacity(); ++Seat)
            {
                if (!Lobby.Occupied(Seat) || int32(Lobby.Players[Seat].bOrange) != Team) continue;
                const auto& Driver = Lobby.Players[Seat];
                const Vec P = Top + Vec(0,Row++ * 25);
                const auto Color = Team ? Orange : TeamBlue;
                Box(P,{243,24},Panel);
                Box(P,{3,24},Color);
                FString Name = Driver.Name;
                const FString Suffix = Seat == Local ? TEXT(" (you)") : TEXT("");
                if (Width(Name + Suffix,11) > 155)
                {
                    while (!Name.IsEmpty() && Width(Name + TEXT("...") + Suffix,11) > 155)
                        Name.LeftChopInline(1);
                    Name += TEXT("...");
                }
                Label(P+Vec(11,12),Name + Suffix,11,Color);
                const FString Value = !Seat ? (Lan.GetNetMode() == NM_Standalone ? TEXT("") : TEXT("HOST")) :
                    Driver.bBot ? PaddleBotName(Lobby.Difficulty) : Driver.Ping < 0 ? TEXT("...") :
                    FString::Printf(TEXT("%d ms"),Driver.Ping);
                Label(P+Vec(233,12),Value,11,Cream,1);
            }
    }

    // Where the match shows its roster: who is ready, who is still on the way, and how to answer.
    void FPainter::Warmup(const APaddleLanState& Lan, const APaddlePlayerController& Player)
    {
        const auto& Lobby = Lan.Lobby;
        const int32 Local = Lan.LocalSeat();
        const bool Pad = Player.UsesMenuGamepad(), PS = Player.UsesPlayStation();
        const FLinearColor Mint = FLinearColor::FromSRGBColor(FColor(166,225,182));
        constexpr float W = 344.f, Row = 27.f;
        const int32 Seats = Lobby.Capacity();
        const float Height = 62.f + Row*Seats + 84.f;
        const Vec P(L.Size.X-W-26,65);
        Box(P,{W,Height},Panel);
        Label(P+Vec(16,20),TEXT("WARM-UP"),16,Honey);
        if (Lan.Warmup.State == EPaddleWarmup::Goal)
            Label(P+Vec(W-16,20),Lan.Warmup.bBlueScored ? TEXT("BLUE GOAL") : TEXT("ORANGE GOAL"),13,
                Lan.Warmup.bBlueScored ? TeamBlue : Orange,1);
        Label(P+Vec(16,43),TEXT("Goals don't count. Unlimited boost."),12,Cream,0,false);
        int32 Ready = 0, Line = 0;
        for (int32 Seat = 0; Seat < Seats; ++Seat) Ready += Lobby.Occupied(Seat) && Lobby.Players[Seat].bReady;
        const auto Entry = [&](const FString& Name, const FLinearColor& Color, const TCHAR* Status, const FLinearColor& Ink)
        {
            const Vec R = P+Vec(0,62+Row*Line++);
            Box(R+Vec(8,0),{W-16,Row-3},Touring::Surface);
            Box(R+Vec(8,0),{3,Row-3},Color);
            const float Room = W-52-Width(Status,12);
            FString Short = Name;
            if (Width(Short,13) > Room)
            {
                while (!Short.IsEmpty() && Width(Short+TEXT("..."),13) > Room) Short.LeftChopInline(1);
                Short += TEXT("...");
            }
            Label(R+Vec(19,(Row-3)*.5f),Short,13,Color);
            Label(R+Vec(W-17,(Row-3)*.5f),Status,12,Ink,1);
        };
        for (int32 Team = 0; Team < 2; ++Team)
            for (int32 Seat = 0; Seat < Seats; ++Seat)
            {
                if (!Lobby.Occupied(Seat) || int32(Lobby.Players[Seat].bOrange) != Team) continue;
                const auto& Driver = Lobby.Players[Seat];
                const TCHAR* Status = Driver.bBot ? TEXT("Bot") : !Driver.bLoaded ? (Driver.bDriving ? TEXT("Loading...") : TEXT("Joining...")) :
                    Driver.bReady ? TEXT("Ready") : Driver.bChoosingCar ? TEXT("Choosing car") :
                    Driver.bDriving ? TEXT("Not ready") : TEXT("In the lobby");
                Entry(Seat == Local ? Driver.Name+TEXT(" (you)") : Driver.Name,Team ? Orange : TeamBlue,Status,
                    Driver.bReady && !Driver.bBot ? Mint : Driver.bLoaded ? Cream : Honey);
            }
        while (Line < Seats) Entry(TEXT("Open seat"),Touring::Muted,TEXT("Waiting for player"),Touring::Muted);

        const Vec Foot = P+Vec(0,62+Row*Seats+4);
        const bool Mine = Lobby.Occupied(Local) && Lobby.Players[Local].bReady;
        const FString Count = Lobby.Count() < Seats ? FString::Printf(TEXT("%d of %d ready. Kickoff needs every seat."),Ready,Seats) :
            FString::Printf(TEXT("%d of %d ready. Kickoff when all are."),Ready,Seats);
        Label(Foot+Vec(16,10),Count,12,Mine ? Mint : Cream,0,false);
        const FKey ReadyKey = Player.WarmupReadyKey(Pad);
        const FString Labels[] = {ReadyKey == EKeys::Gamepad_Special_Left ? FString(PS ? TEXT("Create") : TEXT("View")) :
                ReadyKey == EKeys::BackSpace ? FString(TEXT("Back")) : Player.GetBindingLabel(ReadyKey),
            Pad ? (PS ? TEXT("Options") : TEXT("Menu")) : TEXT("Esc")};
        float X = 16;
        const auto Prompt = [&](const FString& Key, const TCHAR* Action)
        {
            const float K = Width(Key,13)+13;
            this->Key(Foot+Vec(X+K*.5f,46),Key,K);
            Label(Foot+Vec(X+K+8,46),Action,12,Cream);
            X += K+8+Width(Action,12)+16;
        };
        if (ReadyKey.IsValid()) Prompt(Labels[0],Mine ? TEXT("Unready") : TEXT("Ready up"));
        Prompt(Labels[1],TEXT("Lobby"));
    }

    float FPainter::Teammate(const FPaddleMatchHUD& Match, const FPaddlePreferences& Pref)
    {
        const auto& Mate = Match.Teammate;
        const Vec P(L.Size.X-269,174);
        if (Mate.Seat == INDEX_NONE) return 70.f+25*Match.Drivers;
        const bool Respawning = Mate.Respawn > 0;
        const bool Boost = Pref.bTeamBoost && !Respawning;
        const bool Arrow = Pref.bTeamDirection && !Respawning && !Mate.Bearing.IsNearlyZero();
        const bool Kickoff = Pref.bKickoffRole && !Respawning && (Match.Score.Phase == EDuelPhase::Countdown ||
            Match.Score.Phase == EDuelPhase::Kickoff) && Match.Score.KickoffLeads;
        if (!Arrow && !Boost && !Kickoff && !(Respawning && Pref.bTeamRespawn)) return 70.f+25*Match.Drivers;

        const auto Team = Match.bOrange ? Orange : TeamBlue;
        const float Height = Respawning || Boost ? 75.f : 48.f;
        const float Right = Arrow ? 187.f : 228.f;
        Box(P,{243,Height},Panel);
        Box(P,{4,Height},Team);
        const auto& Name = Match.Names[Mate.Seat];
        int32 Pt = 14;
        while (Pt > 8 && Width(Name,Pt) > Right-17) --Pt;
        Label(P+Vec(15,Boost || Respawning ? 18 : 24),Name,Pt,Team);
        if (Arrow)
        {
            const Vec D = Mate.Bearing;
            const Vec Side(-D.Y,D.X);
            const Vec C = P+Vec(216,Height*.5f);
            Box(C-Vec(18,18),{36,36},Team.CopyWithNewOpacity(.18f),0,&Round);
            Stroke(C,{-D*9,D*10},Cream,3);
            Stroke(C,{-Side*8+D,D*10,Side*8+D},Cream,3);
        }
        if (Respawning && Pref.bTeamRespawn)
        {
            Label(P+Vec(15,49),TEXT("RESPAWNING"),12,Honey);
            Label(P+Vec(227,48),FString::Printf(TEXT("%d s"),Mate.Respawn),16,Cream,1);
        }
        else if (Boost)
        {
            const auto Ink = Mate.Boost < 20 && !Mate.bUnlimited ? Honey : Team;
            Label(P+Vec(15,42),TEXT("BOOST"),10,Touring::Muted);
            Label(P+Vec(Right,41),Mate.bUnlimited ? FString(TEXT("Unlimited")) : FString::FromInt(Mate.Boost),14,Cream,1);
            const float Span = Right-15;
            Box(P+Vec(15,58),{Span,6},Rule);
            Box(P+Vec(15,58),{Span*(Mate.bUnlimited ? 1.f : Mate.Boost*.01f),6},Ink);
        }
        if (Kickoff)
        {
            const bool Go = (Match.Score.KickoffLeads & (1 << Match.LocalSeat)) != 0;
            const Vec Row = P+Vec(0,Height+2);
            Box(Row,{243,35},Go ? Honey : Team);
            Label(Row+Vec(121,17),Go ? TEXT("You take kickoff") : TEXT("You cover"),14,Pine,.5f);
        }
        return P.Y+Height+(Kickoff ? 37 : 0)+4;
    }

    // A label sits a fixed height above its car and moves only to stay on screen.
    Vec PlaceNameplate(Vec Anchor, float Width, Vec Screen)
    {
        return Vec(FMath::Clamp(Anchor.X-Width*.5f,10.f,Screen.X-Width-10),
            FMath::Clamp(Anchor.Y-37,8.f,Screen.Y-25-8));
    }

    // Instead of moving, a label fades where it would cover something: a ball nearer the camera than its car, so it
    // reads as behind the ball, and the scoreboard or other HUD panels. Both fades grow with the overlap, so a
    // moving label dims smoothly.
    float NameplateOpacity(const FBox2f& Box, Vec Ball, float Radius, bool bBallInFront, TConstArrayView<FBox2f> Panels)
    {
        float Cover = 0;
        if (bBallInFront && Radius > 0)
        {
            const float Gap = (Box.GetClosestPointTo(Ball)-Ball).Size() - Radius;
            Cover = FMath::Clamp(-Gap / 16.f + .5f, 0.f, 1.f);
        }
        const float Area = Box.GetArea();
        for (const FBox2f& Region : Panels)
        {
            if (!Region.Intersect(Box)) continue;
            const FBox2f Overlap(Vec(FMath::Max(Region.Min.X,Box.Min.X),FMath::Max(Region.Min.Y,Box.Min.Y)),
                Vec(FMath::Min(Region.Max.X,Box.Max.X),FMath::Min(Region.Max.Y,Box.Max.Y)));
            Cover = FMath::Max(Cover, FMath::Clamp(2.f * Overlap.GetArea() / Area, 0.f, 1.f));
        }
        return 1.f - .78f * Cover;
    }

    void FPainter::MatchDetails(const FPaddleMatchHUD& Match, bool Shift, float RightBottom)
    {
        using ENotice = FPaddleMatchHUD::ENotice;
        const bool ShowNotice = Match.Opacity > 0 && !Match.Message.IsEmpty();
        if (ShowNotice)
        {
            const bool Goal = Match.Notice == ENotice::Goal;
            const bool Strong = Goal || Match.Notice == ENotice::Go;
            const auto Accent = Goal ? (Match.Score.bBlueScored ? TeamBlue : Orange) : Match.Notice == ENotice::LastBall ? Orange : Honey;
            int32 Pt = Strong ? 23 : 15;
            while (Pt > 12 && Width(Match.Message,Pt) > 592) --Pt;
            FString Detail;
            if (Goal)
            {
                const auto& Stats = Match.Score.Stats;
                if (Stats.Assist != INDEX_NONE) Detail = TEXT("Assist   ") + Match.Names[Stats.Assist] + TEXT("     /     ");
                if (Stats.OwnGoal != INDEX_NONE) Detail = TEXT("Own goal by ") + Match.Names[Stats.OwnGoal] + TEXT("     /     ");
                Detail += FString::Printf(TEXT("%d km/h"),Stats.GoalKmh);
            }
            const float W = FMath::Max(Goal ? Width(Detail,14)+40 : 106.f, Width(Match.Message,Pt) + (Strong ? 62 : 42));
            const float H = Strong ? 48 : 34;
            const Vec P((L.Size.X-W)*.5f,94-9*(1-Match.Opacity));
            const auto SavedTint = Tint;
            Tint.A *= Match.Opacity;
            if (Goal)
            {
                Box(P+Vec(0,H-8),{W,42},Panel);
                Label(P+Vec(W*.5f,H+17),Detail,14,Cream,.5f);
            }
            Box(P,{W,H},Strong ? Accent : Panel);
            Label(P+Vec(W,H)*.5f,Match.Message,Pt,Strong ? Pine : Accent,.5f);
            Tint = SavedTint;
        }

        // HUD panels a name fades under instead of moving away.
        TArray<FBox2f, TInlineAllocator<4>> Panels;
        if (Match.bOnline && Shift) Panels.Emplace(Vec(26,L.Size.Y-155),Vec(466,L.Size.Y-108));
        const bool Goal = ShowNotice && Match.Notice == ENotice::Goal;
        // A series adds a win counter to each side of the scoreboard.
        const float HalfWidth = Match.BestOf > 1 ? 380.f : Goal ? 360.f : 225.f;
        Panels.Emplace(Vec(L.Size.X*.5f-HalfWidth,0),Vec(L.Size.X*.5f+HalfWidth,Goal ? 180 : ShowNotice ? 150 : 92));
        if (Match.bOnline) Panels.Emplace(Vec(L.Size.X-275,0),Vec(L.Size.X,RightBottom));
        for (const auto& Driver : Match.Tags)
        {
            const float W = FMath::Max(52.f,Width(Driver.Name,12)+24);
            const Vec P = PlaceNameplate(Driver.Position*L.Size,W,L.Size);
            const auto SavedTint = Tint;
            Tint.A *= NameplateOpacity(FBox2f(P,P+Vec(W,25)),Match.BallPosition*L.Size,Match.BallRadius*L.Size.X,
                Match.BallDistance < Driver.Distance,Panels);
            Box(P,{W,25},Panel);
            Label(P+Vec(W*.5f,12),Driver.Name,12,Driver.bOrange ? Orange : TeamBlue,.5f);
            Tint = SavedTint;
        }
    }

    void FPainter::MatchStats(const FPaddleMatchHUD& Match, bool Finished, bool Aggregate, float SidebarTop)
    {
        const auto& Score = Match.Score;
        const auto& Stats = Aggregate ? Match.Series.Totals : Score.Stats;
        const int32 Count = Match.Drivers;
        const uint8 All = (1 << Count) - 1;
        const uint8 Winners = Score.Blue > Score.Orange ? All ^ Match.OrangeSeats : Match.OrangeSeats;
        const uint8 Mvp = Finished && (!Aggregate || Match.Series.Complete(Match.BestOf)) ? Stats.MvpMask(Winners) : 0;
        // Keep the action column clear at full time. In play, leave room for
        // goal credits above the table and the boost meter below it.
        constexpr float TableWidth = 740;
        // A four-driver result fits between the vote banner and Quick Chat.
        const bool Compact = Finished && Match.bOnline;
        const float TeamHeight = Compact ? 28 : 34;
        const float RowHeight = Compact ? 42 : 49;
        const float Header = Compact ? 54 : 68;
        const float Height = Header + 2*TeamHeight + Count*RowHeight + 14;
        const float Top = (L.Size.Y - Height)*.5f;
        const Vec O(Finished ? L.Origin.X + 482 : (L.Size.X - TableWidth)*.5f,
            Finished ? L.Origin.Y + (Compact ? 477 - Height : 257) : FMath::Max(Top,SidebarTop));
        Box(O,{TableWidth,Height},Pine.CopyWithNewOpacity(.97f),0,&Touring::Button);
        Touring::Label(G,Out,Layer,L.Scale,O+Vec(135,Header*.5f-1),Aggregate ? TEXT("Series totals") : TEXT("Match stats"),Touring::Title(27),Cream*Tint,238);

        const float ColumnWidth = Aggregate ? 72 : 88;
        const auto Column = [=](int32 I) { return (Aggregate ? 318.f : 331.f) + I*ColumnWidth; };
        const TCHAR* Headings[] = {TEXT("Points"),TEXT("Goals"),TEXT("Assists"),TEXT("Saves"),TEXT("Shots"),TEXT("km/h")};
        const int32 Columns = Aggregate ? 6 : 5;
        for (int32 I=0; I<Columns; ++I)
            Label(O+Vec(Column(I),Header*.5f+2),Headings[I],13,I ? Cream : Honey,.5f);

        float Y = Header;
        for (int32 Team=0; Team<2; ++Team)
        {
            const auto Color = Team ? Orange : TeamBlue;
            Box(O+Vec(12,Y),{TableWidth-24,TeamHeight},Color.CopyWithNewOpacity(.14f));
            Label(O+Vec(26,Y+TeamHeight*.5f),Team ? TEXT("Orange") : TEXT("Blue"),14,Color);
            Y += TeamHeight;
            for (int32 Seat=0; Seat<Count; ++Seat)
            {
                if (int32(!!(Match.OrangeSeats & (1 << Seat))) != Team) continue;
                const Vec Row = O+Vec(0,Y+RowHeight*.5f);
                const bool Star = (Mvp & (1 << Seat)) != 0;
                const FString Suffix = Match.bOnline && Seat == Match.LocalSeat ? TEXT(" (you)") : TEXT("");
                FString Name = Match.Names[Seat];
                const float Limit = Star ? 188 : 248;
                if (Width(Name+Suffix,15) > Limit)
                {
                    while (!Name.IsEmpty() && Width(Name+TEXT("…")+Suffix,15) > Limit) Name.LeftChopInline(1);
                    Name += TEXT("…");
                }
                Label(Row+Vec(26,0),Name+Suffix,15,Cream);
                if (Star)
                {
                    Box(Row+Vec(222,-13),{56,26},Honey);
                    Label(Row+Vec(250,0),TEXT("MVP"),12,Pine,.5f);
                }
                const auto& S = Stats.Players[Seat];
                const int32 Values[] = {S.Points(),S.Goals,S.Assists,S.Saves,S.Shots,S.FastestKmh};
                static_assert(UE_ARRAY_COUNT(Values) == UE_ARRAY_COUNT(Headings));
                for (int32 I=0; I<Columns; ++I)
                    Touring::Label(G,Out,Layer,L.Scale,Row+Vec(Column(I),0),FString::FromInt(Values[I]),
                        Touring::Font(I ? 15 : 18), (I ? Cream : Honey)*Tint,ColumnWidth-8);
                Y += RowHeight;
            }
        }
    }

    void FPainter::CareerRecap(const FPaddleMatchHUD& Match, const UPaddleCareerSave& Save)
    {
        const auto* Recap = Save.RecapFor(Match.Score.Stats.MatchId);
        const float Ease = Match.bOnline ? 1.f : FMath::SmoothStep(0.f,1.f,Match.RecapReveal);
        const Vec P = L.Origin + Vec(482, Match.bOnline ? 487.f : 121.f + 8.f*Ease);
        TGuardValue<FLinearColor> RestoreTint(Tint, Tint.CopyWithNewOpacity(Tint.A*(.55f + .45f*Ease)));
        if (Save.bReadOnly || Save.bSaveFailed)
        {
            Box(P,{740,48},Panel);
            Label(P+Vec(370,24),Save.bReadOnly ? TEXT("Career unavailable. This result was not saved.") :
                TEXT("Career save failed. Retry from Career on the main menu."),14,Orange,.5f);
            return;
        }
        if (!Recap) return;
        const auto Text = [&](Vec Center, const FString& Value, int32 Pt, FLinearColor Ink, float MaxWidth)
        {
            Touring::Label(G,Out,Layer,L.Scale,Center,Value,Touring::Font(Pt),Ink*Tint,MaxWidth);
        };
        const auto& All = Save.Current().Tables[0];
        const auto& Stats = All.Recent[0].Stats;
        if (Match.bOnline)
        {
            // The local profile can differ from the name in the room. Keep
            // this strip below the totals and clear of votes and Quick Chat.
            Box(P,{740,48},Panel);
            Text(P+Vec(92,14),TEXT("CAREER"),10,Honey,162);
            Text(P+Vec(92,33),Save.Current().Name,13,Cream,162);
            Box(P+Vec(184,10),{1,28},Rule);
            const auto Stat = Recap->bFaster ? TEXT("New fastest  ·  ") + Recap->Highlight :
                Stats.FastestKmh ? TEXT("Fastest goal  ·  ") + Recap->Highlight : Stats.Points() ? Recap->Highlight :
                FString::Printf(TEXT("%d W   /   %d L"),All.Wins,All.Losses);
            Text(P+Vec(350,24),Stat,15,Recap->bFaster ? Honey : Cream,304);
            Box(P+Vec(516,10),{1,28},Rule);
            Text(P+Vec(628,24),Recap->Progress,15,Recap->bLongerStreak ? Honey : Cream,206);
            return;
        }

        const FLinearColor Paper = Recap->bFaster ? Honey : Cream;
        Box(P,{364,116},Paper,0,&Touring::Button);
        const Vec R = P + Vec(376,0);
        Box(R,{364,116},Recap->bLongerStreak ? Honey : Touring::Surface,0,&Touring::Button);
        const FLinearColor Ink = Recap->bLongerStreak ? Pine : Honey;
        Text(P+Vec(182,22),Stats.FastestKmh ? TEXT("FASTEST GOAL") : TEXT("THIS MATCH"),12,Pine,320);
        Text(P+Vec(182,56),Recap->Highlight,26,Pine,332);
        Text(P+Vec(182,92),Recap->Detail,13,Touring::Surface,332);
        Text(R+Vec(182,22),TEXT("CAREER"),12,Ink,320);
        Text(R+Vec(182,56),Recap->Progress,24,Ink,332);
        Text(R+Vec(182,92),Recap->ProgressDetail,13,Recap->bLongerStreak ? Pine : Cream,332);
    }

    void FPainter::Results(const FPaddleMatchHUD& Match, const APaddlePlayerController& Player)
    {
        const bool Win = (Match.Score.Blue > Match.Score.Orange) != Match.bOrange;
        const Vec O = L.Origin;
        FSlateDrawElement::MakeGradient(Out,++Layer,Geo({0,0},L.Size),
            {FSlateGradientStop(Vec{0,0},Pine),FSlateGradientStop(Vec{O.X+300,0},Pine.CopyWithNewOpacity(.88f)),
             FSlateGradientStop(Vec{O.X+930,0},Pine.CopyWithNewOpacity(.12f))},Orient_Vertical);
        const auto* State = Player.GetWorld()->GetGameState<APaddleLanState>();
        const bool Series = Match.BestOf > 1;
        const bool Final = Series && Match.Series.Complete(Match.BestOf);
        const bool TallDiagnostics = State && State->bShowNetwork && !State->HasAuthority();
        Touring::Label(G,Out,Layer,L.Scale,O+Vec(242,TallDiagnostics ? 246 : 206),
            Final ? (Win ? TEXT("Series won") : TEXT("Series lost")) :
            Series ? (Win ? TEXT("Game won") : TEXT("Game lost")) :
            Win ? TEXT("You win") : Match.bOnline ? TEXT("You lose") : Match.RivalName.IsEmpty() ? FString(TEXT("Bot wins")) : Match.RivalName+TEXT(" wins"),
            Touring::Title(TallDiagnostics ? 38 : 62),(Win ? Honey : Cream)*Tint,420);

        if (!Match.bOnline)
        {
            const bool Season = Match.ChampionshipRound > 0;
            const auto Heading = Season ? FString::Printf(TEXT("CHAMPIONSHIP   /   ROUND %d"),Match.ChampionshipRound) :
                FString::Printf(TEXT("1V1   /   %s"),PaddleBotName(Player.GetBotLevel())).ToUpper();
            Label(O+Vec(242,130),Heading,13,Honey,.5f);
            const auto Detail = Season ? Match.RoundSummary : FString::Printf(TEXT("%s   ·   %s"),
                PaddleStyle::GetName(Player.GetActiveVisualStyle()), PaddleMap::Name(Player.GetSelectedMap()));
            Touring::Label(G,Out,Layer,L.Scale,O+Vec(242,271),Detail,Touring::Font(15),Cream*Tint,376);
        }
        if (const auto* Save = Player.LoadedCareer()) CareerRecap(Match,*Save);

        const bool Pad = Player.UsesMenuGamepad();
        const bool Sony = Pad && Player.UsesPlayStation();
        if (Series)
        {
            const auto& S = Match.Series;
            const auto Summary = FString::Printf(TEXT("BLUE   %d    /    %d   ORANGE"), S.Blue, S.Orange);
            const Vec Banner = O+Vec(482,98);
            Box(Banner,{740,76},Pine.CopyWithNewOpacity(.96f));
            if (Final)
            {
                const bool BlueWon = S.Blue > S.Orange;
                const auto Team = BlueWon ? TeamBlue : Orange;
                const float Pulse = .7f + .3f*FMath::Sin(Player.GetWorld()->GetTimeSeconds()*4.f);
                for (int32 I = 0; I < 7; ++I)
                    for (int32 Sign : {-1,1})
                        Box(Banner+Vec(366+Sign*(204+I*23),16+I*3),{8,44.f-I*6},(I%2 ? Team : Honey).CopyWithNewOpacity(Pulse));
                Label(Banner+Vec(370,22),BlueWon ? TEXT("BLUE WINS THE SERIES") : TEXT("ORANGE WINS THE SERIES"),18,Team,.5f);
                Label(Banner+Vec(370,54),Summary,14,Honey,.5f);
            }
            else
            {
                const auto Timer = S.Remaining ? FString::Printf(TEXT("Next game in %d s"),S.Remaining) : FString(TEXT("Waiting for Garage"));
                Label(Banner+Vec(16,18),Timer,14,Honey);
                Label(Banner+Vec(370,18),Summary,13,Cream,.5f);
                const TCHAR* Keys = Sony ? TEXT("L1 / R1") : Pad ? TEXT("LB / RB") : TEXT("Q / E");
                if (Match.bArenaVote)
                    Label(Banner+Vec(724,18),FString(Keys)+TEXT("   Vote for arena"),12,Cream,1);
                const int32 Options = Match.bArenaVote ? 3 : 1;
                for (int32 I = 0; I < Options; ++I)
                {
                    const bool Chosen = Match.bArenaVote && Match.LocalSeat >= 0 && S.Votes[Match.LocalSeat] == I+1;
                    const float W = 720.f / Options;
                    const Vec Slot = Banner+Vec(10+I*W,36);
                    Box(Slot+Vec(2,0),{W-4,32},Chosen ? Honey : Panel);
                    const FString Venue = PaddleStyle::GetName(EPaddleVisualStyle(S.Arenas[I]));
                    const FString Name = Match.bArenaVote ? FString::Printf(TEXT("%s   ·   %d"),*Venue,S.Count(I)) : TEXT("Next arena    /    ")+Venue;
                    Touring::Label(G,Out,Layer,L.Scale,Slot+Vec(W*.5f,16),Name,Touring::Font(14),(Chosen ? Pine : Cream)*Tint,W-18);
                }
            }
            const auto Hold = Sony ? TEXT("Hold Create") : Pad ? TEXT("Hold View") : TEXT("Hold Tab");
            Label(O+Vec(78,674),FString(Hold)+TEXT(" for match stats"),13,Cream);
        }
        int32 Row = 0;
        const auto Action = [&](const TCHAR* Name, const TCHAR* Shortcut, const TCHAR* Xbox, const TCHAR* PS,
                                bool Active, bool Face=true, bool Side=false)
        {
            const Vec P = O+(Side ? PracticeButton : ResultButton(Row++));
            const auto Ink = Active ? Pine : Cream;
            if (Active) Box(P,ResultSize,Honey,0,&Touring::Button);
            else if (Side) Box(P,ResultSize,Touring::Surface,0,&Touring::Button);
            const FString Hint = Active ? (Sony ? TEXT("Cross") : Pad ? TEXT("A") : TEXT("Enter")) :
                Sony ? PS : Pad ? Xbox : Shortcut;
            const bool RoundKey = Pad && (Active || Face) && !Sony;
            if (!Hint.IsEmpty()) Key(P+Vec(57,31),Hint,RoundKey ? 26 : FMath::Max(38,Hint.Len()*10+16),RoundKey,Ink);
            Touring::Label(G,Out,Layer,L.Scale,P+Vec(213,31),Name,Touring::Font(20),Ink*Tint,210);
        };
        const int32 Choice = Player.GetResultChoice();
        Action(Final ? TEXT("New series") : Series ? TEXT("Next game") : Match.RivalName.IsEmpty() ? TEXT("Rematch") : TEXT("Standings"),TEXT(""),TEXT(""),TEXT(""),Choice == 0);
        Action(TEXT("Change car"),TEXT(""),TEXT(""),TEXT(""),Choice == 1);
        if (Match.bOnline)
            Action(TEXT("Lobby"),TEXT("L"),TEXT("Y"),TEXT("Triangle"),Choice == 2);
        else if (Player.HasResultChoice(2))
            Action(TEXT("View Career"),TEXT("C"),TEXT("Y"),TEXT("Triangle"),Choice == 2);
        Action(TEXT("Settings"),TEXT("Esc"),TEXT("Menu"),TEXT("Options"),Choice == 3,false);
        if (Player.HasResultChoice(4)) Action(Match.bOnline ? TEXT("Leave match") : TEXT("Main Menu"),TEXT("M"),TEXT("X"),TEXT("Square"),Choice == 4);
        if (const auto Drill = Player.ResultDrill(); Drill != EPaddleDrill::None)
        {
            const auto Hint = FString::Printf(TEXT("Try %s"), FPaddleDrill::Get(Drill).Name);
            Action(*Hint,TEXT("P"),TEXT("RB"),TEXT("R1"),Choice == APaddlePlayerController::PracticeResult,false,true);
        }
        const bool Choosing = State && State->Lobby.Players.ContainsByPredicate(
            [](const FPaddleSeat& Seat){ return Seat.bChoosingCar; });
        if (Choosing || Match.bVotedLobby || Match.bVotedRematch)
            Label(O+Vec(78,TallDiagnostics ? 291 : 282),Choosing ? TEXT("Choosing car…") :
                Match.bVotedLobby ? TEXT("Voted for lobby") : Final ? TEXT("Voted for new series") : Series ? TEXT("Ready for next game") : TEXT("Voted for rematch"),16,Honey);
    }

    void FPainter::Network(const APaddleLanState& Lan, const APaddlePlayerController& Player)
    {
        const bool Host = Lan.HasAuthority();
        // Show the slowest guest on the host. Clients see their own link.
        int32 Index = Lan.LocalSeat();
        if (Host)
        {
            Index = 1;
            for (int32 I = 2; I < Lan.Lobby.Capacity(); ++I)
                if (Lan.Cars[I] && Lan.Cars[I]->GetPlayerState() && (!Lan.Cars[Index] || !Lan.Cars[Index]->GetPlayerState() ||
                    Lan.Cars[I]->GetPlayerState()->GetPingInMilliseconds() > Lan.Cars[Index]->GetPlayerState()->GetPingInMilliseconds()))
                    Index = I;
        }
        auto* Car = Index >= 0 ? Lan.Cars[Index].Get() : nullptr;
        const auto* Remote = Host && Car ? Cast<APlayerController>(Car->GetController()) : &Player;
        const auto* Link = Remote ? Remote->GetNetConnection() : nullptr;
        const auto* State = Car ? Car->GetPlayerState() : nullptr;
        const Vec O(26,24);
        Box(O,{324,Host ? 96.f : 192.f},Panel);
        Box(O,{4,Host ? 96.f : 192.f},Honey);
        Label(O+Vec(17,19),TEXT("NETWORK"),13,Cream);
        Label(O+Vec(308,19),Host ? (Lan.Lobby.bDoubles ? TEXT("HIGHEST PING") : TEXT("HOST")) : TEXT("GUEST"),12,Honey,1);
        Box(O+Vec(16,36),{292,1},Rule);
        if (Link)
        {
            const double Ping = State ? State->GetPingInMilliseconds() : 0.;
            Label(O+Vec(17,53),FString::Printf(TEXT("Ping  %.0f ms    Jitter  %.0f ms"),Ping,Link->GetAverageJitterInMS()),12,Cream);
            Label(O+Vec(17,77),FString::Printf(TEXT("Incoming loss  %.1f%%"),100.*Link->GetInLossPercentage().GetAvgLossPercentage()),12,Cream);
        }
        else Label(O+Vec(17,53),TEXT("Waiting for connection"),12,Cream);
        if (!Host)
        {
            Label(O+Vec(17,101),FString::Printf(TEXT("Last update  %d ms ago"),Lan.UpdateGapMs),12,Lan.UpdateGapMs>=250 ? Orange : Cream);
            Label(O+Vec(17,125),FString::Printf(TEXT("Car  %.1f cm    Ball  %.1f cm"),Lan.CarCorrectionCm,Lan.BallCorrectionCm),12,Cream);
            const auto& Last = Lan.NetworkStats.Last;
            Label(O+Vec(17,149),TEXT("Corrections / sec   (1 cm+)"),12,Honey);
            Label(O+Vec(17,173),FString::Printf(TEXT("You %d    Others %d    Ball %d"),Last.Local,Last.Remote,Last.Ball),12,Cream);
        }
    }

    void FPainter::Meter(EPaddleBoostMeter Type, int32 Value, bool bFast)
    {
        const FLinearColor Charge = Value == 0 ? Touring::Muted :
            Value <= 15 ? FLinearColor::FromSRGBColor(FColor(255,152,112)) : Honey;
        const FLinearColor Track = Cream.CopyWithNewOpacity(.34f);
        const FString Number = FString::FromInt(Value);
        const Vec End = L.Size-Vec(34,28);
        const auto Bolt = [&](Vec P, float S)
        {
            Box(P+Vec(6,0)*S,Vec(10,16)*S,Charge,-.56f);
            Box(P+Vec(5,13)*S,Vec(9,17)*S,Charge,-.69f);
        };
        Vec Speed;
        if (Type == EPaddleBoostMeter::ArcDial)
        {
            const Vec C = End - Vec(53,56);
            Speed = C-Vec(84,-27);
            Box(C-Vec(57,57),{114,114},Pine.CopyWithNewOpacity(.51f),0,&Round);
            auto Point = [](float Fraction, float Radius)
            {
                const float Angle = UE_PI*(.75f+Fraction*1.5f);
                return Vec(FMath::Cos(Angle),FMath::Sin(Angle))*Radius;
            };
            const auto Arc = [&](float Fraction, FLinearColor Color)
            {
                if (Fraction <= 0) return;
                TArray<Vec> Points;
                const int32 Count = FMath::CeilToInt(80*Fraction);
                Points.Reserve(Count+1);
                for (int32 I=0; I<=Count; ++I) Points.Add(Point(Fraction*I/Count,52));
                Stroke(C,MoveTemp(Points),Color,8);
            };
            Arc(1,Track);
            Arc(Value*.01f,Charge);
            for (int32 I=0; I<=10; ++I)
                Stroke(C,{Point(.1f*I,43),Point(.1f*I,I%5 ? 40 : 37)},Cream,1.4f);
            Label(C,Number,30,Cream,.5f,true,true);
            Label(C+Vec(0,28),TEXT("BOOST"),9,Charge,.5f);
            Bolt(C+Vec(-4,41),.5f);
        }
        else
        {
            const bool bSmall = Type == EPaddleBoostMeter::NumberOnly;
            const float Width = bSmall ? 107 : 188;
            const Vec O = End-Vec(Width,51);
            Speed = O+Vec(-27,22);
            // A soft local shadow keeps the white digits legible on bright courts.
            for (int32 I=0; I<10; ++I)
            {
                const Vec Spread(5.f*I,4.f*I);
                Box(O+Vec(6,9)-Spread,{Width-10+2*Spread.X,39+2*Spread.Y},
                    Pine.CopyWithNewOpacity(.09f-.006f*I),0,&Round);
            }
            if (Type == EPaddleBoostMeter::SlimBar)
            {
                Bolt(O+Vec(15,13),.64f);
                Label(O+Vec(34,23),TEXT("Boost"),11,Charge);
                Label(O+Vec(184,19),Number,28,Cream,1,true,true);
                Box(O+Vec(15,43),{169,7},Track);
                Box(O+Vec(15,43),{1.69f*Value,7},Charge);
            }
            else if (Type == EPaddleBoostMeter::RisingSegments)
            {
                Label(O+Vec(68,33),Number,23,Cream,1,true,true);
                for (int32 I=0; I<10; ++I)
                {
                    const float H = 12+I*3.1f;
                    const float Fill = H*FMath::Clamp(Value*.1f-I,0.f,1.f);
                    const Vec B = O+Vec(72+9.4f*I,46);
                    Box(B+Vec(H*.16f,-H),{6.8f,H},Track,-.32f);
                    Box(B+Vec(Fill*.16f,-Fill),{6.8f,Fill},Charge,-.32f);
                }
            }
            else
            {
                Bolt(O+Vec(83-Touring::Measure(Number,Touring::Font(29)).X,17),.82f);
                Label(O+Vec(105,29),Number,29,Cream,1,true,true);
            }
        }
        if (bFast)
            for (float Y : {0.f,11.f}) Stroke(Speed+Vec(0,Y),{{0,9},{9,0},{18,9}},Honey,4);
    }

    void FPainter::FocusBall(Vec Center, float Radius, float Gap, bool bOutline)
    {
        // The same paneled ball is used inside the badge and on its own over the pitch.
        const Vec R(Radius, Radius);
        Box(Center-R, R*2, Pine, 0, &Round);
        Box(Center-R*.87f, R*1.74f, Cream, 0, &Round);
        for (int32 I=0; I<5; ++I)
        {
            const float Angle = I*(2*UE_PI/5) - UE_PI*.5f;
            const Vec Ray = Vec(FMath::Cos(Angle), FMath::Sin(Angle))*Radius;
            Stroke(Center, {Ray*.25f, Ray*.93f}, Pine, Radius*.095f);
            Stroke(Center, {Ray*.72f, Ray*.92f}, Pine, Radius*.32f);
        }
        Box(Center-R*.35f, R*.7f, Pine, 0, &Round);
        for (float X : {-1.f,1.f})
        for (float Y : {-1.f,1.f})
        {
            const Vec Corner = Center + Vec(X,Y)*(Radius + Gap);
            const Vec A(-X*Radius*.62f,0), B(0,-Y*Radius*.62f);
            if (bOutline) Stroke(Corner, {A,Vec::ZeroVector,B}, Pine, 6);
            Stroke(Corner, {A,Vec::ZeroVector,B}, Honey, bOutline ? 3.5f : 2.f);
        }
    }

    void FPainter::BallCam(const APaddlePlayerController& Player, bool bTracking, float Age)
    {
        const auto& Pref = Player.GetPreferences();
        if (Pref.BallCamIndicator == EPaddleBallCamIndicator::Off || (!bTracking && Age >= .1f)) return;
        const float Enter = bTracking ? FMath::Clamp(Age/.15f,0.f,1.f) : 1.f;
        // Fade only this element. Other HUD elements share the same painter.
        TGuardValue<FLinearColor> RestoreTint(Tint, Tint.CopyWithNewOpacity(Tint.A*(bTracking ? Enter : 1.f-Age/.1f)));
        const Vec Anchor(34,L.Size.Y-28);
        if (Pref.BallCamIndicator == EPaddleBallCamIndicator::FocusIcon)
        {
            FocusBall(Anchor+Vec(28,-28),20,7+6*(1-Enter),true);
            return;
        }

        const Vec P = Anchor + Vec(7-16*FMath::Square(1-Enter),-70);
        const FString Title = TEXT("Ball cam");
        Box(P,{Width(Title,17)+70,40},Panel);
        Box(P,{7,40},Honey);
        FocusBall(P+Vec(30,20),11,4,false);
        Label(P+Vec(54,20),Title,17,Cream);

        if (!bTracking || Age >= 2.f) return;
        const FKey KeyId = Player.GetPromptKey(EPaddleControl::BallCam);
        if (!KeyId.IsValid()) return;
        Tint.A *= FMath::Min(1.f,(2.f-Age)/.2f);
        const bool Pad = KeyId.IsGamepadKey();
        const bool Hold = Pad ? Pref.bHoldPadBallCam : Pref.bHoldBallCam;
        const FString Text = Player.GetBindingLabel(KeyId);
        const bool RoundKey = Pad && Text.Len() == 1;
        const float W = RoundKey ? 26.f : FMath::Max(30.f,Width(Text,13)+18);
        const Vec Hint = P + Vec(0,59);
        if (Hold) Label(Hint,TEXT("HOLD"),13,Cream,0,false,true);
        Key(Hint+Vec((Hold ? 56.f : 0.f)+W*.5f,0),Text,W,RoundKey);
        if (!Hold) Label(Hint+Vec(W+10,0),TEXT("TO TOGGLE"),13,Cream,0,false,true);
    }

    void FPainter::Shortcuts(const APaddlePlayerController& Player, bool bPause)
    {
        Vec P = bPause ? L.Origin+Vec(895,250) : Vec(41,36);
        if (!bPause)
            FSlateDrawElement::MakeGradient(Out,++Layer,Geo({0,0},{288,211}),
                {FSlateGradientStop(Vec{0,0},Pine),FSlateGradientStop(Vec{175,0},Pine.CopyWithNewOpacity(.78f)),
                 FSlateGradientStop(Vec{288,0},FLinearColor::Transparent)},Orient_Vertical);
        for (const auto& Entry : PaddleFreePlay::Shortcuts())
        {
            const bool Pad = Player.UsesMenuGamepad() && !Player.IsBoundToControl(Entry.Pad);
            if (!Pad) Key(P,Entry.Keyboard.GetDisplayName().ToString(),30);
            else if (Entry.Pad == EKeys::Gamepad_FaceButton_Right) Key(P, Player.UsesPlayStation() ? TEXT("O") : TEXT("B"),26,true);
            else
            {
                Stroke(P,{{-5,-13},{5,-13},{5,-5},{13,-5},{13,5},{5,5},{5,13},{-5,13},
                    {-5,5},{-13,5},{-13,-5},{-5,-5},{-5,-13}},Cream,1.5f);
                const Vec D = Entry.Pad == EKeys::Gamepad_DPad_Up ? Vec(0,-1) :
                    Entry.Pad == EKeys::Gamepad_DPad_Down ? Vec(0,1) :
                    Entry.Pad == EKeys::Gamepad_DPad_Left ? Vec(-1,0) : Vec(1,0);
                const Vec Side(-D.Y,D.X);
                Box(P+D*8-Vec(5,5),{10,10},Honey);
                Stroke(P+D*8,{Side*3-D,D*2,-Side*3-D},Pine,2);
            }
            Label(P+Vec(bPause ? 34 : 24,0),Entry.Label,bPause ? 16 : 12,Cream);
            if (Entry.Action != PaddleFreePlay::EAction::Defend)
                Box(P+Vec(-15,bPause ? 24 : 18),{bPause ? 325.f : 190.f,1},Rule);
            P.Y += bPause ? 49 : 35;
        }
    }

    void FPainter::ChallengeCard(const APaddlePlayerController& Player, const FPaddleChallenges& Run, bool Paused)
    {
        const auto& Drill = FPaddleDrill::Get(Run.Active);
        const Vec P = Paused ? L.Origin+Vec(822,195) : Vec(30,26);
        Box(P,{408,176},Panel,0,&Touring::Button);
        const auto Line = [&](float Y, const FString& Text, int32 Pt, FLinearColor Ink)
        {
            Touring::Label(G,Out,Layer,L.Scale,P+Vec(204,Y),Text,Touring::Font(Pt),Ink*Tint,380);
        };
        Line(22,Drill.Name,19,Cream);
        Box(P+Vec(16,43),{376,4},Touring::Surface);
        Box(P+Vec(16,43),{376*float(Run.Remaining/12.),4},Honey);
        if (Run.Finished)
        {
            Line(72,Run.Score ? Run.Status()+TEXT("    /    ")+Drill.Value(Run.Score) : Run.Status(),20,Honey);
            Line(104,Run.SaveFailed ? TEXT("Could not save result") : Run.NewBest ? TEXT("New personal best!") :
                TEXT("Best    ")+Drill.Value(Run.Best(Run.Active)),15,Cream);
            const int32 Target = Run.Score < Drill.Silver ? Drill.Silver : Drill.Gold;
            Line(143,Run.Score > 0 && Run.Score < Drill.Gold ?
                Drill.Medal(Target)+TEXT(" at ")+Drill.Value(Target) : FString(Drill.Tip),14,Touring::Muted);
        }
        else
        {
            Line(69,Drill.Goal,16,Honey);
            Line(96,Drill.Tip,14,Cream);
            Line(123,FString::Printf(TEXT("%s     /     %.1f s"),*Run.Status(),Run.Remaining),14,Honey);
            Line(151,Paused ? TEXT("Best    ")+Drill.Value(Run.Best(Run.Active)) :
                FString::Printf(TEXT("%s  Retry      /      %s  Pause"),*Player.PlayBindingLabel(EPaddleControl::ResetPractice),
                    Player.UsesMenuGamepad() ? (Player.UsesPlayStation() ? TEXT("Options") : TEXT("Menu")) : TEXT("Esc")),12,Touring::Muted);
        }
    }

    void FPainter::LessonCard(const APaddlePlayerController& Player, const APaddleGameMode& Game, bool Paused)
    {
        if (Game.Challenges.InProgress()) return ChallengeCard(Player,Game.Challenges,Paused);
        using C = EPaddleControl;
        const auto KeyName = [&](C Control) { return Player.PlayBindingLabel(Control); };
        const auto Lesson = Game.GetLesson();
        const int32 Step = int32(Lesson);
        constexpr int32 Total = int32(EPaddleLesson::Rebound);
        const bool Won = Game.LessonScored();
        FString Title, Hint, Tip;
        switch (Lesson)
        {
        case EPaddleLesson::Steer:
            Title = TEXT("Take the wheel");
            Hint = FString::Printf(TEXT("Hold %s to drive."), *KeyName(C::Accelerate));
            if (Player.GetPromptKey(C::SteerLeft) == EKeys::Gamepad_LeftStick_Left &&
                Player.GetPromptKey(C::SteerRight) == EKeys::Gamepad_LeftStick_Right)
                Tip = TEXT("Steer with the left stick.");
            else Tip = FString::Printf(TEXT("Steer with %s or %s."), *KeyName(C::SteerLeft), *KeyName(C::SteerRight));
            break;
        case EPaddleLesson::Camera:
        {
            const auto& Pref = Player.GetPreferences();
            const bool Hold = Player.UsesMenuGamepad() ? Pref.bHoldPadBallCam : Pref.bHoldBallCam;
            Title = TEXT("Find the ball");
            Hint = FString::Printf(TEXT("%s %s to track it."), Hold ? TEXT("Hold") : TEXT("Tap"), *KeyName(C::BallCam));
            Tip = Hold ? TEXT("Release to look ahead again.") : TEXT("Tap again to look ahead.");
            break;
        }
        case EPaddleLesson::Boost:
            Title = TEXT("Pick up speed");
            Hint = FString::Printf(TEXT("Hold %s to boost."), *KeyName(C::Boost));
            Tip = TEXT("Release to stop boosting.");
            break;
        case EPaddleLesson::Jump:
            Title = TEXT("Leave the ground");
            Hint = FString::Printf(TEXT("Press %s to jump."), *KeyName(C::Jump));
            Tip = TEXT("Hold a little longer to go higher.");
            break;
        case EPaddleLesson::Flip:
            Title = TEXT("Land a flip");
            Hint = FString::Printf(TEXT("Hold %s and tap %s twice quickly."), *KeyName(C::PitchDown), *KeyName(C::Jump));
            Tip = TEXT("Start on your wheels. Land to continue.");
            break;
        case EPaddleLesson::Goal:
            Title = Won ? TEXT("First goal!") : TEXT("Your first goal");
            Hint = Won ? TEXT("Next up, score halfway up the wall.") :
                FString::Printf(TEXT("Drive straight with %s."), *KeyName(C::Accelerate));
            Tip = Won ? TEXT("Choose Raised Goals to continue.") : TEXT("Hit the centre of the ball into orange.");
            break;
        case EPaddleLesson::Rebound:
            Title = Won ? TEXT("Tutorial complete!") : TEXT("Raised Goals");
            Hint = Won ? TEXT("You scored off the wall.") :
                FString::Printf(TEXT("Hold %s and %s together."), *KeyName(C::Accelerate), *KeyName(C::Boost));
            Tip = Player.OffersFirstMatch() ? TEXT("Next, a 1v1 against a Rookie bot.") :
                Won ? TEXT("Test your shot speed in Striker.") : Game.ReboundReady() ?
                TEXT("Drive through the returning ball.") : TEXT("Stay straight for the wall rebound.");
            break;
        default: return;
        }

        const Vec P = Paused ? L.Origin + Vec(836,211) : Vec(30,26);
        Box(P,{392,158},Panel,0,&Touring::Button);
        const auto Line = [&](float Y, const FString& Text, int32 Pt, FLinearColor Ink)
        {
            Touring::Label(G,Out,Layer,L.Scale,P+Vec(196,Y),Text,Touring::Font(Pt),Ink*Tint,362);
        };
        Line(20,FString::Printf(TEXT("TUTORIAL     %d / %d"),Step,Total),12,Honey);
        for (int32 I=0; I<Total; ++I)
            Box(P+Vec(16+52*I,36),{48,4},I<Step ? Honey : Touring::Surface);
        Line(61,Title,20,Cream);
        Line(90,Hint,15,Honey);
        Line(114,Tip,14,Cream);
        if (!Paused)
            Line(140,FString::Printf(TEXT("%s  Retry      /      %s  Pause"), *KeyName(C::ResetPractice),
                Player.UsesMenuGamepad() ? (Player.UsesPlayStation() ? TEXT("Options") : TEXT("Menu")) : TEXT("Esc")),12,Touring::Muted);
    }

    void FPainter::Pause(const APaddlePlayerController& Player, const APaddleGameMode* Game)
    {
        const Vec O = L.Origin;
        FSlateDrawElement::MakeGradient(Out,++Layer,Geo({0,0},L.Size),
            {FSlateGradientStop(Vec{0,0},Pine),FSlateGradientStop(Vec{O.X+370,0},Pine.CopyWithNewOpacity(.79f)),
             FSlateGradientStop(Vec{O.X+640,0},Pine.CopyWithNewOpacity(.35f)),
             FSlateGradientStop(Vec{O.X+940,0},Pine.CopyWithNewOpacity(.79f)),FSlateGradientStop(Vec{L.Size.X,0},Pine)},Orient_Vertical);
        const bool Learning = Game && Game->InGuidedPractice();
        const bool Won = Learning && Game->LessonScored();
        const bool Drill = Learning && Game->Challenges.InProgress();
        const bool Result = Drill && Game->Challenges.Finished;
        const int32 Goals = Game ? Game->GetGoalsScored() : 0;
        Touring::Label(G,Out,Layer,L.Scale,O+Vec(218,109),Drill ? TEXT("Challenges") : Learning ? TEXT("Tutorial") : TEXT("Free Play"),Touring::Title(53),Cream*Tint,326);
        Label(O+Vec(218,183),Learning ? FString(Result ? TEXT("Result") : Won ? TEXT("Goal!") : TEXT("Paused")) :
            FString::Printf(TEXT("Paused    /    %d %s"),Goals,Goals==1 ? TEXT("goal") : TEXT("goals")),15,Honey,.5f);
        const TCHAR* Practice[] = {TEXT("Resume"),TEXT("Change court"),TEXT("Settings"),TEXT("Main Menu")};
        const TCHAR* Lesson[] = {TEXT("Resume"),TEXT("Settings"),TEXT("Main Menu")};
        auto* Actions = Learning ? Lesson : Practice;
        const int32 Side = Learning ? UE_ARRAY_COUNT(Lesson) : UE_ARRAY_COUNT(Practice);
        if (Drill) Actions[2] = TEXT("Challenges");
        if (Result) Actions[0] = TEXT("Retry");
        const bool FirstMatch = Player.OffersFirstMatch();
        if (Won) Actions[0] = Game->GetLesson() == EPaddleLesson::Goal ? TEXT("Raised Goals") : FirstMatch ? TEXT("Play Rookie 1v1") : TEXT("Finish");
        if (FirstMatch) Actions[2] = TEXT("Skip to menu");
        if (Player.OffersStriker())
        {
            Actions[1] = TEXT("Try Striker");
            Actions[2] = TEXT("Settings");
        }
        for (int32 I=0; I<Side; ++I)
        {
            const Vec B = O+Button(I,Side);
            const bool Active = Player.GetPauseChoice()==I;
            const auto Ink = Active ? Pine : Cream;
            if (Active) Box(B,{308,56},Honey,0,&Touring::Button);
            Label(B+Vec(154,28),Actions[I],24,Ink,.5f);
        }
        if (Learning)
        {
            LessonCard(Player,*Game,true);
            const Vec Retry = O+Button(Side,Side);
            const bool Active = Player.GetPauseChoice()==Side;
            if (Active) Box(Retry,{325,44},Honey,0,&Touring::Button);
            Label(Retry+Vec(162,22),Result ? TEXT("Next drill") : Drill ? TEXT("Restart drill") : TEXT("Retry lesson"),18,Active ? Pine : Cream,.5f);
            if (Player.OffersDrillMatch())
            {
                const Vec Match = O+Button(Side+1,Side);
                const bool Chosen = Player.GetPauseChoice()==Side+1;
                Box(Match,{325,44},Chosen ? Honey : Touring::Surface,0,&Touring::Button);
                const auto Name = FString::Printf(TEXT("Play 1v1   ·   %s"),PaddleBotName(Player.GetPreferences().BotLevel));
                Touring::Label(G,Out,Layer,L.Scale,Match+Vec(162,22),Name,Touring::Font(16),(Chosen ? Pine : Honey)*Tint,301);
            }
        }
        else
        {
            const TCHAR* Shortcut = !Player.UsesMenuGamepad() ? TEXT("C") : Player.UsesPlayStation() ? TEXT("Square") : TEXT("X");
            Key(O+Vec(418,345),Shortcut,26,Player.UsesMenuGamepad() && !Player.UsesPlayStation());
            Label(O+Vec(879,190),TEXT("Ball controls"),22,Cream);
            const bool Show = Player.GetPreferences().bShowBallControls;
            const Vec T = O+Button(Side,Side);
            if (Player.GetPauseChoice()==Side) Box(T-Vec(10,0),{345,44},Honey,0,&Touring::Button);
            Label(T+Vec(0,22),TEXT("Show while driving"),14,Player.GetPauseChoice()==Side ? Pine : Cream);
            Box(T+Vec(285,11),{40,22},Show ? Pine : Touring::Surface,0,&Round);
            Box(T+Vec(Show ? 306 : 288,14),{16,16},Show ? Honey : Cream,0,&Round);
            const bool Unlimited = Player.GetPreferences().bFreePlayUnlimitedBoost;
            const Vec U = O+Button(Side+1,Side);
            if (Player.GetPauseChoice()==Side+1) Box(U-Vec(10,0),{345,44},Honey,0,&Touring::Button);
            Label(U+Vec(0,22),TEXT("Unlimited boost"),14,Player.GetPauseChoice()==Side+1 ? Pine : Cream);
            Box(U+Vec(285,11),{40,22},Unlimited ? Pine : Touring::Surface,0,&Round);
            Box(U+Vec(Unlimited ? 306 : 288,14),{16,16},Unlimited ? Honey : Cream,0,&Round);
            Label(U+Vec(0,66),Player.GetMenuFeedback(),13,Cream);
        }
        Box(O+Vec(60,637),{1160,1},Rule);
        const bool Pad = Player.UsesMenuGamepad();
        const bool Sony = Pad && Player.UsesPlayStation();
        Key(O+Vec(498,678),Sony ? TEXT("X") : Pad ? TEXT("A") : TEXT("Enter"),Pad ? 26 : 57,Pad);
        Label(O+Vec(548,678),TEXT("Select"),16,Cream);
        Box(O+Vec(647,664),{1,28},Rule);
        Key(O+Vec(710,678),Sony ? TEXT("Options") : Pad ? TEXT("Menu") : TEXT("Esc"),Sony ? 80 : Pad ? 60 : 38);
        Label(O+Vec(772,678),FirstMatch ? Actions[2] : Actions[0],16,Cream);
    }
}

void SPaddlePlayOverlay::UpdateBallCam(bool bActive, double Now)
{
    if (bBallCam == bActive) return;
    bBallCam = bActive;
    BallCamChangedAt = Now;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaddleNameplateTest, "PaddleLeague.Menu.Nameplates",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPaddleNameplateTest::RunTest(const FString& Parameters)
{
    const Vec Screen(1280,720);
    TestTrue(TEXT("A name sits a fixed height above its car"), PlaceNameplate({200,337},150,Screen).Equals({125,300}));
    TestTrue(TEXT("A ball over the anchor does not move the name"), PlaceNameplate({640,357},150,Screen).Equals({565,320}));
    TestTrue(TEXT("Clamped at the top right"), PlaceNameplate({1279,1},150,Screen).Equals({1120,8}));
    TestTrue(TEXT("Clamped at the bottom left"), PlaceNameplate({1,760},150,Screen).Equals({10,687}));
    const FBox2f Name(Vec(565,320),Vec(715,345));
    const Vec Ball(640,320);
    const TArray<FBox2f> Panels = {FBox2f(Vec(415,0),Vec(865,92))};
    TestEqual(TEXT("A clear name is opaque"), NameplateOpacity(Name,Vec(100,600),80,true,Panels), 1.f);
    TestEqual(TEXT("A ball behind the car leaves its name opaque"), NameplateOpacity(Name,Ball,80,false,Panels), 1.f);
    TestTrue(TEXT("A ball in front fades the name"), NameplateOpacity(Name,Ball,80,true,Panels) < .3f);
    const float Edge = NameplateOpacity(Name,Vec(640,345+82),80,true,Panels);
    TestTrue(TEXT("The fade eases in at the ball's edge"), Edge > .5f && Edge < 1.f);
    const FBox2f Under(Vec(565,60),Vec(715,85));
    TestTrue(TEXT("A name under the scoreboard fades in place"), NameplateOpacity(Under,Vec(100,600),80,true,Panels) < .3f);
    return true;
}
#endif

void SPaddlePlayOverlay::Construct(const FArguments& Args)
{
    Player = Args._Player;
    Mode = Args._Mode;
    SetCanTick(false);
    ForceVolatile(true);
}

int32 SPaddlePlayOverlay::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
    FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool) const
{
    if (!Player.IsValid()) return Layer;
    const auto& Pref = Player->GetPreferences();
    const bool Preview = Mode==EPaddleOverlay::Preview;
    FPainter Paint{G,Out,Layer,FLayout(G,Preview),Style.GetColorAndOpacityTint()};
    if (Preview)
    {
        if (Player->GetSelectedRow() == APaddlePlayerController::BallCamIndicatorRow)
            Paint.BallCam(*Player,true,1.f);
        else Paint.Meter(Pref.BoostMeter,65,false);
        return Paint.Layer;
    }
    const auto* Car = Cast<APaddleCar>(Player->GetPawn());
    const auto* Game = Player->GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (Mode==EPaddleOverlay::Pause)
    {
        Paint.Pause(*Player,Game);
        if (!Game || !Game->InGuidedPractice()) Paint.Shortcuts(*Player,true);
        return Paint.Layer;
    }
    if (!Player->GetHUD() || !Player->GetHUD()->bShowHUD) return Layer;
    if (Pref.bShowFPS && (!Player->IsControlsMenuOpen() || Player->IsConfirmingLeave()))
    {
        const Vec P(Paint.L.Size.X-134,24);
        Paint.Box(P,{108,30},Panel);
        Paint.Label(P+Vec(54,15),FString::Printf(TEXT("%d FPS"),FMath::RoundToInt(GAverageFPS)),13,Honey,.5f);
    }
    if (Player->IsHome() || Player->IsGarage() || Player->InLobby() || Player->IsControlsMenuOpen() ||
        Player->IsViewingCareer() || Player->IsConfirmingLeave())
        return Paint.Layer;
    if (Player->Cinema.Active())
    {
        Paint.Broadcast(Match,*Player.Get());
        return Paint.Layer;
    }
    const bool Finished = Match.Score.Phase == EDuelPhase::Finished;
    const bool ShowStats = Match.Score.Phase != EDuelPhase::Training &&
        (Finished || (!Player->GetQuickChat().Open(FPlatformTime::Seconds(),false) &&
            (Player->IsInputKeyDown(EKeys::Tab) || Player->IsInputKeyDown(EKeys::Gamepad_Special_Left))));
    if (Finished) Paint.Results(Match,*Player);
    if (Match.Score.Phase != EDuelPhase::Training)
    {
        Paint.Scoreboard(Match);
        const float Bottom = ShowStats ? 70.f+25*Match.Drivers : Paint.Teammate(Match,Pref);
        const bool Hint = !ShowStats && Match.Score.Phase == EDuelPhase::Countdown;
        // Put the stats shortcut above the roster when a teammate needs the space below.
        const float StatsY = Bottom > 174 && !Pref.bShowFPS ? 18.f : FMath::Max(174.f,Bottom+5);
        if (!Finished && Match.Score.Phase != EDuelPhase::Replay)
            Paint.MatchDetails(Match,Car && Car->HasShift(),Hint ? FMath::Max(StatsY+46,Bottom) : Bottom);
        if (Hint)
        {
            const auto Key = !Player->UsesMenuGamepad() ? TEXT("Tab") : Player->UsesPlayStation() ? TEXT("Create") : TEXT("View");
            const Vec P(Paint.L.Size.X-269,StatsY);
            Paint.Box(P,{243,40},Panel);
            Paint.Key(P+Vec(46,20),Key,72);
            Paint.Label(P+Vec(94,20),TEXT("Match stats"),14,Cream);
        }
    }
    // Stack diagnostics, connection warnings and quick chat in the top left.
    float SidebarTop = 24.f;
    if (const auto* Lan = Player->GetWorld()->GetGameState<APaddleLanState>())
    {
        if (Match.Score.Phase != EDuelPhase::Training && !(Finished && Match.BestOf > 1)) Paint.PlayerPings(*Lan);
        if (Lan->OnPitch(Lan->LocalSeat())) Paint.Warmup(*Lan,*Player);
        const bool Host = Lan->HasAuthority();
        if (Lan->bShowNetwork && Lan->Lobby.Humans() > 1)
        {
            Paint.Network(*Lan,*Player);
            SidebarTop += (Host ? 96.f : 192.f) + 12.f;
        }
        int32 StalledSeat = INDEX_NONE;
        if (Host)
            for (int32 I = 1; I < Lan->Lobby.Capacity(); ++I)
                if (Lan->Cars[I] && Lan->Lobby.Occupied(I) && Lan->Cars[I]->RemoteStalled(Player->GetWorld()->GetTimeSeconds()))
                {
                    StalledSeat = I;
                    break;
                }
        const bool Stalled = Host ? StalledSeat != INDEX_NONE
                                  : Lan->UpdateGapMs >= 250;
        if (!Finished && Stalled)
        {
            const Vec P(26,SidebarTop);
            SidebarTop += 46.f;
            const FString Waiting = Host ? FString::Printf(TEXT("Waiting for %s"), *Lan->Lobby.Players[StalledSeat].Name) :
                FString::Printf(TEXT("No host update for %.1f s"),Lan->UpdateGapMs * .001);
            Paint.Box(P,{FMath::Max(276.f,Paint.Width(Waiting,14)+34.f),34},Panel);
            Paint.Box(P,{4,34},Orange);
            Paint.Label(P+Vec(17,17),Waiting,14,Orange);
        }
    }
    if (Match.bOnline && Match.Score.Phase != EDuelPhase::Training && (!ShowStats || Finished))
        if (const auto* Lan = Player->GetWorld()->GetGameState<APaddleLanState>())
            SidebarTop = Paint.QuickChat(*Lan,*Player,SidebarTop);
    const bool Aggregate = Finished && Match.BestOf > 1 &&
        !Player->IsInputKeyDown(EKeys::Tab) && !Player->IsInputKeyDown(EKeys::Gamepad_Special_Left);
    if (ShowStats) Paint.MatchStats(Match,Finished,Aggregate,SidebarTop);
    if (Match.Score.Phase == EDuelPhase::Replay)
    {
        if (ShowStats) return Paint.Layer;
        const auto& Plan = Match.Score.Replay;
        const auto& Stats = Match.Score.Stats;
        const double Elapsed = Plan.Duration() - Match.Score.PhaseTime * PaddlePhysics::StepsPerSecond;
        const bool Slow = Elapsed >= Plan.SlowStart && Elapsed < Plan.SlowStart + Plan.SlowLength() * 2;
        const auto Accent = Match.Score.bBlueScored ? TeamBlue : Orange;
        const Vec P(Paint.L.Size.X * .5f - 494, Paint.L.Size.Y - 106);
        Paint.Box(P,{988,80},Panel);
        Paint.Box(P+Vec(14,14),{142,52},Honey);
        Paint.Label(P+Vec(85,30),TEXT("REPLAY"),16,Pine,.5f);
        Paint.Label(P+Vec(85,52),Slow ? TEXT("0.5x") : TEXT("1x"),12,Pine,.5f);
        FString Scorer = Match.Score.bBlueScored ? TEXT("Blue goal") : TEXT("Orange goal");
        if (Stats.Scorer != INDEX_NONE) Scorer = Match.Names[Stats.Scorer];
        if (Stats.OwnGoal != INDEX_NONE) Scorer = Match.Names[Stats.OwnGoal] + TEXT("   /   Own goal");
        const FString Detail = Stats.Assist != INDEX_NONE ? TEXT("Assist   ") + Match.Names[Stats.Assist] :
            Match.Score.bBlueScored ? TEXT("Blue team") : TEXT("Orange team");
        Touring::Label(G,Out,Paint.Layer,Paint.L.Scale,P+Vec(364,26),Scorer,Touring::Font(19),Accent,376);
        Touring::Label(G,Out,Paint.Layer,Paint.L.Scale,P+Vec(364,53),Detail,Touring::Font(13),Cream,376);
        Paint.Label(P+Vec(644,39),FString::Printf(TEXT("%d km/h"),Stats.GoalKmh),18,Cream,.5f);
        const int32 Count = Match.Voters;
        const bool Voted = Match.LocalSeat >= 0 && (Plan.Votes & (1 << Match.LocalSeat));
        const TCHAR* Key = !Player->UsesMenuGamepad() ? TEXT("Enter") : Player->UsesPlayStation() ? TEXT("Cross") : TEXT("A");
        const FString Prompt = Voted ? FString(TEXT("Voted")) : FString(Key) + TEXT("   Skip");
        Paint.Label(P+Vec(856,39),Match.bOnline && Count > 1 ?
            Prompt + FString::Printf(TEXT("   %d/%d"),int32(FMath::CountBits64(uint64(Plan.Votes))),Count) : Prompt,15,Honey,.5f);
        Paint.Box(P+Vec(0,76),{988,4},Rule);
        Paint.Box(P+Vec(0,76),{988.f*float(FMath::Clamp(Elapsed / Plan.Duration(),0.,1.)),4},Honey);
        return Paint.Layer;
    }
    if (!Car || Finished) return Paint.Layer;
    if (Car->IsBikePrototype() && Car->ShowsBikeOverlay() && !Car->IsOut())
    {
        const FString Status = FString::Printf(TEXT("Bike    %+.1f deg    %.0f cm/s    %s    %d/4 probes"),
            Car->LeanDegrees(),Car->GetVelocity().Size(),Car->IsDriving() ? TEXT("Ground") : TEXT("Air"),Car->GetWheelContacts());
        const Vec Center(Paint.L.Size.X*.5f,Paint.L.Size.Y-34);
        const Vec Size(Paint.Width(Status,13)+32,36);
        Paint.Box(Center-Size*.5f,Size,Panel);
        Paint.Label(Center,Status,13,Honey,.5f);
    }
    if (Pref.bCenterDot && !ShowStats)
    {
        const Vec C = Paint.L.Size*.5f;
        Paint.Box(C-Vec(3,3),{6,6},Panel);
        Paint.Box(C-Vec(2,2),{4,4},Cream);
    }
    if (!Car->IsLookingBack() && !Car->IsOut() && !Player->IsFreePlayPaused())
        Paint.BallCam(*Player,bBallCam,float(Player->GetWorld()->GetTimeSeconds()-BallCamChangedAt));
    if (Car->HasShift() && (!Game || !Game->InGuidedPractice()))
    {
        const bool Pad = Player->UsesMenuGamepad();
        const FString Hint = Car->ShiftHint();
        const bool ShowTransform = !Car->IsShiftActive() || Car->GetActorUpVector().Z > .997;
        // In matches, leave the aiming area clear even when chat and diagnostics are both open.
        // Dock above the ball cam indicator and yield to the stats table or a full chat column.
        const bool Compact = Match.bOnline;
        const float TextX = Compact ? (ShowTransform ? (Pad ? 104.f : 58.f) : 16.f) : (ShowTransform ? 218.f : 124.f);
        int32 Pt = 14;
        while (Compact && Pt > 9 && Paint.Width(Hint,Pt) + TextX + 18 > 440) --Pt;
        const float W = Paint.Width(Hint,Pt) + TextX + 18;
        const bool Wide = W + 36 > Paint.L.Size.X * .5f - 216;
        const float Top = Wide && Match.Score.Phase != EDuelPhase::Training ? 182.f : 34.f;
        const Vec P = Compact ? Vec(26,Paint.L.Size.Y-154) :
            ShowStats ? Vec((Paint.L.Size.X-W)*.5f,Paint.L.Size.Y-80) : Vec(36,FMath::Max(SidebarTop,Top));
        if (!Compact || (!ShowStats && SidebarTop <= P.Y))
        {
            Paint.Box(P,{W,44},Panel);
            Paint.Box(P,{4,44},Honey);
            if (!Compact) Paint.Label(P+Vec(17,22),TEXT("SHIFT-01"),15,Honey);
            if (ShowTransform) Paint.Key(P+Vec(Compact ? (Pad ? 54 : 31) : 160,22),Pad ? TEXT("L3 + R3") : TEXT("T"),Pad ? 78 : 32);
            Paint.Label(P+Vec(TextX,22),Hint,Pt,Cream);
        }
        if (Car->IsShiftActive()) return Paint.Layer;
    }
    if (!Car->IsOut() && (Pref.bFlipStatus || Pref.bResetNotice))
    {
        const Vec P = Paint.L.Size - Vec(110, Pref.BoostMeter == EPaddleBoostMeter::ArcDial ? 166 : 115);
        if (Pref.bFlipStatus)
        {
            const bool Ready = Car->HasFlipOrJump();
            Paint.Box(P-Vec(72,15),{144,30},Panel);
            Paint.Label(P,Ready ? TEXT("Flip ready") : TEXT("No flip"),13,Ready ? Honey : Touring::Muted,.5f);
        }
        if (Pref.bResetNotice && Car->ResetNotice() > 0)
        {
            const float Fade = FMath::Min(1.f,Car->ResetNotice()*4.f);
            const Vec Center = P-Vec(0,Pref.bFlipStatus ? 38 : 0);
            Paint.Box(Center-Vec(72,17),{144,34},Honey.CopyWithNewOpacity(.95f*Fade));
            Paint.Label(Center,TEXT("Flip reset"),15,Pine.CopyWithNewOpacity(Fade),.5f);
        }
    }
    Paint.Meter(Pref.BoostMeter,FMath::Clamp(FMath::RoundToInt(Car->GetBoostCharge()),0,100),Car->IsSupersonic());
    if (Game && !Player->IsInDuel())
    {
        if (Game->InGuidedPractice())
        {
            Paint.LessonCard(*Player,*Game,false);
            return Paint.Layer;
        }
        if (Pref.bShowBallControls) Paint.Shortcuts(*Player,false);
        const float Alpha = Game->GoalAnnouncementOpacity();
        if (Alpha > 0)
        {
            const Vec P(Paint.L.Size.X*.5f,42);
            Paint.Box(P-Vec(74,20),{148,40},Pine.CopyWithNewOpacity(.9f*Alpha));
            Paint.Label(P,FString::Printf(TEXT("Goals    %d"),Game->GetGoalsScored()),17,{1,1,1,Alpha},.5f);
        }
    }
    return Paint.Layer;
}

FReply SPaddlePlayOverlay::OnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
    if (!Player.IsValid() || E.GetCursorDelta().IsNearlyZero()) return FReply::Unhandled();
    if (Mode == EPaddleOverlay::Play && Player->ShowingResults())
    {
        Player->UseMenuPointer();
        Player->FocusResult(HitResult(G,E,*Player));
        return FReply::Handled();
    }
    if (Mode != EPaddleOverlay::Pause) return FReply::Unhandled();
    Player->UseMenuPointer();
    const int32 I = Hit(G,E,*Player);
    if (I!=INDEX_NONE) Player->FocusPauseChoice(I);
    return FReply::Handled();
}

FReply SPaddlePlayOverlay::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
    if (!Player.IsValid() || E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
    if (Mode == EPaddleOverlay::Play && Player->ShowingResults())
    {
        Player->UseMenuPointer();
        Pressed = HitResult(G,E,*Player);
        Player->FocusResult(Pressed);
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }
    if (Mode != EPaddleOverlay::Pause) return FReply::Unhandled();
    Pressed = Hit(G,E,*Player);
    if (Player.IsValid() && Pressed!=INDEX_NONE) Player->FocusPauseChoice(Pressed);
    return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPaddlePlayOverlay::OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
    if (E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
    if (Mode == EPaddleOverlay::Play)
    {
        const int32 Choice = Pressed;
        Pressed = INDEX_NONE;
        if (Player.IsValid() && Choice != INDEX_NONE && Player->ShowingResults() && HitResult(G,E,*Player) == Choice)
            Player->ChooseResult(Choice);
        return FReply::Handled().ReleaseMouseCapture();
    }
    if (Mode != EPaddleOverlay::Pause || !Player.IsValid()) return FReply::Unhandled();
    const int32 I = Hit(G,E,*Player);
    const bool Click = I!=INDEX_NONE && I==Pressed;
    Pressed = INDEX_NONE;
    if (Click && Player.IsValid()) Player->ChoosePause(I);
    return FReply::Handled().ReleaseMouseCapture();
}
