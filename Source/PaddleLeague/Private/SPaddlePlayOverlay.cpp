#include "SPaddlePlayOverlay.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerState.h"
#include "PaddleCar.h"
#include "PaddleFreePlay.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "Styling/CoreStyle.h"

extern ENGINE_API float GAverageFPS;

namespace
{
    const FLinearColor Ice = FLinearColor::FromSRGBColor(FColor(133,233,255));
    const FLinearColor Orange = FLinearColor::FromSRGBColor(FColor(255,176,116));
    const FLinearColor Panel(.003f,.014f,.037f,.95f);
    const FLinearColor Navy(.003f,.016f,.043f);
    const FLinearColor White = FLinearColor::White;
    const FLinearColor Rule(1,1,1,.26f);
    const FSlateRoundedBoxBrush KeyOutline(FLinearColor::Transparent, 6.f, White, 1.6f);
    const FSlateRoundedBoxBrush Round(White);
    const FSlateRoundedBoxBrush Circle(FLinearColor::Transparent, 13.f, White, 1.6f);
    const FSlateRoundedBoxBrush ActiveKey(FLinearColor::Transparent, 6.f, Navy, 1.6f);
    const FSlateRoundedBoxBrush ActiveCircle(FLinearColor::Transparent, 13.f, Navy, 1.6f);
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

    Vec Button(int32 I) { return I == 3 ? Vec(879,474) : Vec(64,255+62*I); }

    int32 Hit(const FGeometry& G, const FPointerEvent& E)
    {
        const FLayout L(G);
        const Vec P = Vec(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / L.Scale - L.Origin;
        for (int32 I=0; I<4; ++I)
        {
            const Vec D = P-Button(I);
            if (D.X >= 0 && D.Y >= 0 && D.X <= (I==3 ? 325 : 308) && D.Y < (I==3 ? 44 : 56)) return I;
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
                Brush ? Brush : FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,Color*Tint);
        }

        void Stroke(Vec P, TArray<Vec> Points, FLinearColor Color, float Width = 2)
        {
            FSlateDrawElement::MakeLines(Out,++Layer,Geo(P,{200,100}),MoveTemp(Points),
                ESlateDrawEffect::None,Color*Tint,true,Width);
        }

        // Anchor at the vertical middle of the text. Align 0, .5 and 1 are left, centre and right.
        void Label(Vec P, const FString& Text, int32 Pt, FLinearColor Color, float Align=0, bool Italic=true, bool Shadow=false)
        {
            const auto Font = FCoreStyle::GetDefaultFontStyle(Italic ? TEXT("BoldItalic") : TEXT("Bold"),Pt);
            const Vec Size(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text,Font));
            P -= Vec(Size.X*Align,Size.Y*.5f);
            if (Shadow) FSlateDrawElement::MakeText(Out,++Layer,Geo(P+Vec(1,2),Size),Text,Font,
                ESlateDrawEffect::None,FLinearColor(0,0,.01f,.75f)*Tint);
            FSlateDrawElement::MakeText(Out,++Layer,Geo(P,Size),Text,Font,ESlateDrawEffect::None,Color*Tint);
        }

        float Width(const FString& Text, int32 Pt) const
        {
            const auto Font = FCoreStyle::GetDefaultFontStyle(TEXT("BoldItalic"),Pt);
            return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text,Font).X;
        }

        void Key(Vec P, const FString& Text, float W, bool bRound=false, FLinearColor Ink=White)
        {
            const auto* Outline = Ink == Navy ? (bRound ? &ActiveCircle : &ActiveKey) : (bRound ? &Circle : &KeyOutline);
            Box(P-Vec(W/2,13),{W,26},FLinearColor::Transparent,0,Outline);
            Label(P,Text,13,Ink,.5f,false);
        }

        void Scoreboard(const FPaddleMatchHUD& Match);
        void PlayerPings(const APaddleLanState& Lan);
        void MatchStats(const FPaddleMatchHUD& Match, bool Finished);
        void MatchDetails(const FPaddleMatchHUD& Match);
        void Results(const FPaddleMatchHUD& Match, const APaddlePlayerController& Player);
        void Network(const APaddleLanState& Lan, const APaddlePlayerController& Player);
        void Meter(EPaddleBoostMeter Type, int32 Value, bool bFast);
        void FocusBall(Vec Center, float Radius, float Gap, bool bOutline);
        void BallCam(const APaddlePlayerController& Player, bool bTracking, float Age);
        void Shortcuts(const APaddlePlayerController& Player, bool bPause);
        void Pause(const APaddlePlayerController& Player, int32 Goals);
    };

    void FPainter::Scoreboard(const FPaddleMatchHUD& Match)
    {
        const auto& Score = Match.Score;
        const int32 Seconds = Score.bOvertime ? FMath::FloorToInt(Score.Clock) : FMath::CeilToInt(Score.Clock);
        const FString Clock = FString::Printf(TEXT("%s%d:%02d"), Score.bOvertime ? TEXT("+") : TEXT(""),
            Seconds / 60, Seconds % 60);
        const Vec C(L.Size.X*.5f,54);
        const float Half = FMath::Max(62.f, Width(Clock,26)*.5f + 16);
        const float Side = FMath::Max(Score.Blue,Score.Orange) >= 10 ? 148 : 128;
        Box(C-Vec(Half+Side,30),{2*(Half+Side),60},Panel,-.34f);
        Label(C,Clock,26,!Score.bOvertime && Seconds <= 10 ? Orange : White,.5f);
        for (const int Sign : {-1,1})
        {
            const bool Blue = Sign < 0;
            const bool Local = Blue != Match.bOrange;
            const FLinearColor Team = Blue ? Ice : Orange;
            const float X = Sign*(Half+Side);
            Box(C+Vec(X+Sign*9-3,-30),{6,60},Team,-.34f);
            Box(C+Vec(Sign*Half,-20),{1.5f,40},Rule,-.34f);
            const FString Points = FString::FromInt(Blue ? Score.Blue : Score.Orange);
            Label(C+Vec(Sign*(Half+Side*.26f),0),Points,Points.Len()>2 ? 24 : 32,White,.5f);
            Label(C+Vec(Sign*(Half+Side-37),0),Match.bDoubles ? (Local ? TEXT("US") : TEXT("THEM")) :
                Local ? TEXT("YOU") : Match.bOnline ? TEXT("OPP") : TEXT("BOT"),
                15,Team,.5f);
        }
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
                const auto Color = Team ? Orange : Ice;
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
                const FString Value = !Seat ? TEXT("HOST") : Driver.Ping < 0 ? TEXT("...") :
                    FString::Printf(TEXT("%d ms"),Driver.Ping);
                Label(P+Vec(233,12),Value,11,White,1);
            }
    }

    void FPainter::MatchDetails(const FPaddleMatchHUD& Match)
    {
        using ENotice = FPaddleMatchHUD::ENotice;
        const bool ShowNotice = Match.Opacity > 0 && !Match.Message.IsEmpty();
        if (ShowNotice)
        {
            const bool Goal = Match.Notice == ENotice::Goal;
            const bool Strong = Goal || Match.Notice == ENotice::Go;
            const auto Accent = (Goal && !Match.Score.bBlueScored) || Match.Notice == ENotice::LastBall ? Orange : Ice;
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
            Box(P,{W,H},Strong ? Accent : Panel,-.34f);
            if (Strong) Box(P-Vec(11,0),{5,H},Accent,-.34f);
            Label(P+Vec(W,H)*.5f,Match.Message,Pt,Strong ? Navy : Accent,.5f);
            if (Goal)
            {
                Box(P+Vec(-14,H),{W,32},Panel,-.34f);
                Label(P+Vec(W*.5f-14,H+16),Detail,14,White,.5f);
            }
            Tint = SavedTint;
        }

        TArray<FBox2f, TInlineAllocator<3>> Placed;
        for (const auto& Driver : Match.Tags)
        {
            const float W = FMath::Max(52.f,Width(Driver.Name,12)+24);
            const Vec Tag = Driver.Position * L.Size;
            if (Tag.Y < 46 || Tag.Y > L.Size.Y-18) continue;
            Vec P(FMath::Clamp(Tag.X-W*.5f,10.f,L.Size.X-W-10),Tag.Y-37);
            // Stack labels when cars line up in the camera.
            while (Placed.ContainsByPredicate([&](const FBox2f& Other)
                { return Other.Intersect(FBox2f(P-Vec(10,2), P+Vec(W+10,29))); }))
                P.Y -= 32;
            if (P.Y < 8) continue;
            if (Match.bOnline && P.X+W > L.Size.X-275 && P.Y < (Match.bDoubles ? 170 : 120)) continue;
            const bool Goal = ShowNotice && Match.Notice == ENotice::Goal;
            if (FMath::Abs(P.X+W*.5f-L.Size.X*.5f) < (Goal ? 360 : 225)+W*.5f &&
                P.Y < (Goal ? 180 : ShowNotice ? 150 : 92)) continue;
            float Alpha = 1.f;
            if (Match.BallRadius > 0)
            {
                const Vec Ball = Match.BallPosition * L.Size;
                const Vec Nearest(FMath::Clamp(Ball.X,P.X-4,P.X+W+4),FMath::Clamp(Ball.Y,P.Y,P.Y+27));
                Alpha = FMath::Clamp(((Nearest-Ball).Size()-Match.BallRadius*L.Size.X)/9.f,0.f,1.f);
                if (Alpha <= 0) continue;
            }
            Placed.Emplace(P,P+Vec(W,27));
            const auto Team = Driver.bOrange ? Orange : Ice;
            const auto SavedTint = Tint;
            Tint.A *= Alpha;
            Box(P,{W,25},Panel,-.34f);
            Box(P+Vec(-4,24),{W,2.5f},Team,-.34f);
            Label(P+Vec(W*.5f,12),Driver.Name,12,Team,.5f);
            Tint = SavedTint;
        }
    }

    void FPainter::MatchStats(const FPaddleMatchHUD& Match, bool Finished)
    {
        const auto& Score = Match.Score;
        const auto& Stats = Score.Stats;
        const int32 Count = Match.bDoubles ? 4 : 2;
        const uint8 All = (1 << Count) - 1;
        const uint8 Winners = Score.Blue > Score.Orange ? All ^ Match.OrangeSeats : Match.OrangeSeats;
        const uint8 Mvp = Finished ? Stats.MvpMask(Winners) : 0;
        const float Height = 140 + Count*54;
        const Vec O = L.Origin + Vec(Finished ? 504 : 284,360-Height*.5f);
        Box(O,{712,Height},Panel);
        Label(O+Vec(21,32),TEXT("MATCH STATS"),21,White);
        const TCHAR* Headings[] = {TEXT("POINTS"),TEXT("GOALS"),TEXT("ASSISTS"),TEXT("SAVES"),TEXT("SHOTS")};
        for (int32 I=0; I<UE_ARRAY_COUNT(Headings); ++I)
            Label(O+Vec(320+I*86,33),Headings[I],11,White,.5f,false);

        float Y = 62;
        for (int32 Team=0; Team<2; ++Team)
        {
            const auto Color = Team ? Orange : Ice;
            Box(O+Vec(0,Y),{712,29},Color.CopyWithNewOpacity(.15f));
            Label(O+Vec(21,Y+14),Team ? TEXT("ORANGE") : TEXT("BLUE"),13,Color);
            Y += 29;
            for (int32 Seat=0; Seat<Count; ++Seat)
            {
                if (int32(!!(Match.OrangeSeats & (1 << Seat))) != Team) continue;
                const Vec Row = O+Vec(0,Y);
                Box(Row,{4,53},Color);
                const bool Star = (Mvp & (1 << Seat)) != 0;
                const FString Suffix = Match.bOnline && Seat == Match.LocalSeat ? TEXT(" (you)") : TEXT("");
                FString Name = Match.Names[Seat];
                const float Limit = Star ? 187 : 245;
                if (Width(Name+Suffix,15) > Limit)
                {
                    while (!Name.IsEmpty() && Width(Name+TEXT("...")+Suffix,15) > Limit) Name.LeftChopInline(1);
                    Name += TEXT("...");
                }
                Label(Row+Vec(21,27),Name+Suffix,15,White);
                if (Star)
                {
                    Box(Row+Vec(219,15),{49,24},Color,-.25f);
                    Label(Row+Vec(244,27),TEXT("MVP"),12,Navy,.5f);
                }
                const auto& S = Stats.Players[Seat];
                const int32 Values[] = {S.Points(),S.Goals,S.Assists,S.Saves,S.Shots};
                for (int32 I=0; I<UE_ARRAY_COUNT(Values); ++I)
                    Label(Row+Vec(320+I*86,27),FString::FromInt(Values[I]),I ? 16 : 19,I ? White : Color,.5f);
                Y += 54;
            }
        }
    }

    void FPainter::Results(const FPaddleMatchHUD& Match, const APaddlePlayerController& Player)
    {
        const bool Win = (Match.Score.Blue > Match.Score.Orange) != Match.bOrange;
        const Vec O = L.Origin;
        FSlateDrawElement::MakeGradient(Out,++Layer,Geo({0,0},L.Size),
            {FSlateGradientStop(Vec{0,0},Navy),FSlateGradientStop(Vec{O.X+300,0},{.003f,.016f,.043f,.88f}),
             FSlateGradientStop(Vec{O.X+930,0},{.003f,.016f,.043f,.12f})},Orient_Vertical);
        const FString First = Win || Match.bOnline ? TEXT("YOU") : TEXT("BOT");
        Label(O+Vec(74,215),First,62,White);
        Label(O+Vec(94+Width(First,62),215),Win ? TEXT("WIN") : Match.bOnline ? TEXT("LOSE") : TEXT("WINS"),
            62,Win ? Ice : Orange);

        const bool Pad = Player.UsesMenuGamepad();
        const bool Sony = Pad && Player.UsesPlayStation();
        int32 Row = 0;
        const auto Action = [&](const TCHAR* Name, const TCHAR* Shortcut, const TCHAR* Xbox, const TCHAR* PS,
                                bool Active, bool Face=true)
        {
            const Vec P = O+Vec(76,312+68*Row++);
            const auto Ink = Active ? Navy : White;
            if (Active)
            {
                Box(P,{332,62},Ice,-.34f);
                Box(P-Vec(12,0),{5,62},Ice,-.34f);
            }
            else Box(P+Vec(0,64),{332,1},Rule);
            const FString Hint = Active ? (Sony ? TEXT("Cross") : Pad ? TEXT("A") : TEXT("Enter")) :
                Sony ? PS : Pad ? Xbox : Shortcut;
            const bool RoundKey = Pad && Face && !Sony;
            if (!Hint.IsEmpty()) Key(P+Vec(57,31),Hint,RoundKey ? 26 : FMath::Max(38,Hint.Len()*10+16),RoundKey,Ink);
            Label(P+Vec(116,31),Name,21,Ink);
        };
        const int32 Choice = Player.GetResultChoice();
        Action(TEXT("Rematch"),TEXT(""),TEXT(""),TEXT(""),Choice == 0);
        Action(TEXT("Change Car"),TEXT(""),TEXT(""),TEXT(""),Choice == 1);
        if (Match.bOnline)
            Action(TEXT("Lobby"),TEXT("L"),TEXT("Y"),TEXT("Triangle"),Choice == 2);
        Action(TEXT("Settings"),TEXT("Esc"),TEXT("Menu"),TEXT("Options"),Choice == 3,false);
        Action(Match.bOnline ? TEXT("Leave Match") : TEXT("Main Menu"),TEXT("M"),TEXT("X"),TEXT("Square"),Choice == 4);
        const auto* State = Player.GetWorld()->GetGameState<APaddleLanState>();
        const bool Choosing = State && State->Lobby.Players.ContainsByPredicate(
            [](const FPaddleSeat& Seat){ return Seat.bChoosingCar; });
        if (Choosing || Match.bVotedLobby || Match.bVotedRematch)
            Label(O+Vec(78,282),Choosing ? TEXT("Choosing car…") :
                Match.bVotedLobby ? TEXT("Voted for lobby") : TEXT("Voted for rematch"),16,Ice);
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
        Box(O,{276,Host ? 96.f : 192.f},Panel);
        Box(O,{4,Host ? 96.f : 192.f},Ice);
        Label(O+Vec(17,19),TEXT("NETWORK"),13,White);
        Label(O+Vec(260,19),Host ? (Lan.Lobby.bDoubles ? TEXT("HIGHEST PING") : TEXT("HOST")) : TEXT("GUEST"),12,Ice,1);
        Box(O+Vec(16,36),{244,1},Rule);
        if (Link)
        {
            const double Ping = State ? State->GetPingInMilliseconds() : 0.;
            Label(O+Vec(17,53),FString::Printf(TEXT("Ping  %.0f ms    Jitter  %.0f ms"),Ping,Link->GetAverageJitterInMS()),12,White);
            Label(O+Vec(17,77),FString::Printf(TEXT("Incoming loss  %.1f%%"),100.*Link->GetInLossPercentage().GetAvgLossPercentage()),12,White);
        }
        else Label(O+Vec(17,53),TEXT("Waiting for connection"),12,White);
        if (!Host)
        {
            Label(O+Vec(17,101),FString::Printf(TEXT("Last update  %d ms ago"),Lan.UpdateGapMs),12,Lan.UpdateGapMs>=250 ? Orange : White);
            Label(O+Vec(17,125),FString::Printf(TEXT("Car  %.1f cm    Ball  %.1f cm"),Lan.CarCorrectionCm,Lan.BallCorrectionCm),12,White);
            const auto& Last = Lan.NetworkStats.Last;
            Label(O+Vec(17,149),TEXT("Corrections / sec   (1 cm+)"),12,Ice);
            Label(O+Vec(17,173),FString::Printf(TEXT("You %d    Others %d    Ball %d"),Last.Local,Last.Remote,Last.Ball),12,White);
        }
    }

    void FPainter::Meter(EPaddleBoostMeter Type, int32 Value, bool bFast)
    {
        const FLinearColor Charge = Value == 0 ? FLinearColor(.62f,.76f,.83f) :
            Value <= 15 ? FLinearColor::FromSRGBColor(FColor(255,187,116)) : Ice;
        const FLinearColor Track(.68f,.82f,.95f,.34f);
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
            Box(C-Vec(57,57),{114,114},{.002f,.01f,.025f,.51f},0,&Round);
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
                Stroke(C,{Point(.1f*I,43),Point(.1f*I,I%5 ? 40 : 37)},White,1.4f);
            Label(C,Number,30,White,.5f,true,true);
            Label(C+Vec(0,28),TEXT("BOOST"),9,Charge,.5f);
            Bolt(C+Vec(-4,41),.5f);
        }
        else
        {
            const bool bSmall = Type == EPaddleBoostMeter::NumberOnly;
            const float Width = bSmall ? 107 : 172;
            const Vec O = End-Vec(Width,51);
            Speed = O+Vec(-27,22);
            // A soft local shadow keeps the white digits legible on bright courts.
            for (int32 I=0; I<10; ++I)
            {
                const Vec Spread(5.f*I,4.f*I);
                Box(O+Vec(6,9)-Spread,{Width-10+2*Spread.X,39+2*Spread.Y},
                    {.002f,.01f,.025f,.09f-.006f*I},0,&Round);
            }
            if (Type == EPaddleBoostMeter::SlimBar)
            {
                Bolt(O+Vec(15,13),.64f);
                Label(O+Vec(34,23),TEXT("BOOST"),11,Charge);
                Label(O+Vec(170,19),Number,28,White,1,true,true);
                Box(O+Vec(15,43),{154,7},Track,-.34f);
                Box(O+Vec(15,43),{1.54f*Value,7},Charge,-.34f);
            }
            else if (Type == EPaddleBoostMeter::RisingSegments)
            {
                Label(O+Vec(61,33),Number,27,White,1,true,true);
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
                Bolt(O+Vec(78-23*Number.Len(),17),.82f);
                Label(O+Vec(105,29),Number,33,White,1,true,true);
            }
        }
        if (bFast)
            for (float Y : {0.f,11.f}) Stroke(Speed+Vec(0,Y),{{0,9},{9,0},{18,9}},{.21f,.96f,.72f},4);
    }

    void FPainter::FocusBall(Vec Center, float Radius, float Gap, bool bOutline)
    {
        // The same paneled ball is used inside the badge and on its own over the pitch.
        const Vec R(Radius, Radius);
        Box(Center-R, R*2, Navy, 0, &Round);
        Box(Center-R*.87f, R*1.74f, White, 0, &Round);
        for (int32 I=0; I<5; ++I)
        {
            const float Angle = I*(2*UE_PI/5) - UE_PI*.5f;
            const Vec Ray = Vec(FMath::Cos(Angle), FMath::Sin(Angle))*Radius;
            Stroke(Center, {Ray*.25f, Ray*.93f}, Navy, Radius*.095f);
            Stroke(Center, {Ray*.72f, Ray*.92f}, Navy, Radius*.32f);
        }
        Box(Center-R*.35f, R*.7f, Navy, 0, &Round);
        for (float X : {-1.f,1.f})
        for (float Y : {-1.f,1.f})
        {
            const Vec Corner = Center + Vec(X,Y)*(Radius + Gap);
            const Vec A(-X*Radius*.62f,0), B(0,-Y*Radius*.62f);
            if (bOutline) Stroke(Corner, {A,Vec::ZeroVector,B}, Navy, 6);
            Stroke(Corner, {A,Vec::ZeroVector,B}, Ice, bOutline ? 3.5f : 2.f);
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
        const FString Title = TEXT("BALL CAM");
        Box(P,{Width(Title,17)+70,40},Panel,-.4f);
        Box(P,{7,40},Ice,-.4f);
        FocusBall(P+Vec(30,20),11,4,false);
        Label(P+Vec(54,20),Title,17,White);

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
        if (Hold) Label(Hint,TEXT("HOLD"),13,White,0,false,true);
        Key(Hint+Vec((Hold ? 56.f : 0.f)+W*.5f,0),Text,W,RoundKey);
        if (!Hold) Label(Hint+Vec(W+10,0),TEXT("TO TOGGLE"),13,White,0,false,true);
    }

    void FPainter::Shortcuts(const APaddlePlayerController& Player, bool bPause)
    {
        Vec P = bPause ? L.Origin+Vec(895,250) : Vec(41,36);
        if (!bPause)
            FSlateDrawElement::MakeGradient(Out,++Layer,Geo({0,0},{288,211}),
                {FSlateGradientStop(Vec{0,0},Navy),FSlateGradientStop(Vec{175,0},{.003f,.016f,.043f,.78f}),
                 FSlateGradientStop(Vec{288,0},FLinearColor::Transparent)},Orient_Vertical);
        for (const auto& Entry : PaddleFreePlay::Shortcuts())
        {
            const bool Pad = Player.UsesMenuGamepad() && !Player.IsBoundToControl(Entry.Pad);
            if (!Pad) Key(P,Entry.Keyboard.GetDisplayName().ToString(),30);
            else if (Entry.Pad == EKeys::Gamepad_FaceButton_Right) Key(P, Player.UsesPlayStation() ? TEXT("O") : TEXT("B"),26,true);
            else
            {
                Stroke(P,{{-5,-13},{5,-13},{5,-5},{13,-5},{13,5},{5,5},{5,13},{-5,13},
                    {-5,5},{-13,5},{-13,-5},{-5,-5},{-5,-13}},White,1.5f);
                const Vec D = Entry.Pad == EKeys::Gamepad_DPad_Up ? Vec(0,-1) :
                    Entry.Pad == EKeys::Gamepad_DPad_Down ? Vec(0,1) :
                    Entry.Pad == EKeys::Gamepad_DPad_Left ? Vec(-1,0) : Vec(1,0);
                const Vec Side(-D.Y,D.X);
                Box(P+D*8-Vec(5,5),{10,10},Ice);
                Stroke(P+D*8,{Side*3-D,D*2,-Side*3-D},Navy,2);
            }
            Label(P+Vec(bPause ? 34 : 24,0),Entry.Label,bPause ? 16 : 12,White);
            if (Entry.Action != PaddleFreePlay::EAction::Defend)
                Box(P+Vec(-15,bPause ? 24 : 18),{bPause ? 325.f : 190.f,1},Rule);
            P.Y += bPause ? 49 : 35;
        }
    }

    void FPainter::Pause(const APaddlePlayerController& Player, int32 Goals)
    {
        const Vec O = L.Origin;
        FSlateDrawElement::MakeGradient(Out,++Layer,Geo({0,0},L.Size),
            {FSlateGradientStop(Vec{0,0},Navy),FSlateGradientStop(Vec{O.X+370,0},{.003f,.016f,.043f,.79f}),
             FSlateGradientStop(Vec{O.X+640,0},{.003f,.016f,.043f,.35f}),
             FSlateGradientStop(Vec{O.X+940,0},{.003f,.016f,.043f,.79f}),FSlateGradientStop(Vec{L.Size.X,0},Navy)},Orient_Vertical);
        Label(O+Vec(70,110),TEXT("FREE"),47,White);
        Label(O+Vec(231,110),TEXT("PLAY"),47,Ice);
        Label(O+Vec(74,170),TEXT("Paused"),15,Ice);
        Box(O+Vec(156,161),{1,18},Rule);
        Label(O+Vec(176,170),FString::Printf(TEXT("%d %s"),Goals,Goals==1 ? TEXT("goal") : TEXT("goals")),15,White);
        const TCHAR* Actions[] = {TEXT("Resume"),TEXT("Settings"),TEXT("Main Menu")};
        for (int32 I=0; I<3; ++I)
        {
            const Vec B = O+Button(I);
            const bool Active = Player.GetPauseChoice()==I;
            const auto Ink = Active ? Navy : White;
            if (Active)
            {
                Box(B,{308,56},Ice,-.34f);
                Box(B-Vec(11,0),{5,56},Ice,-.34f);
            }
            if (I==1) Box(B+Vec(0,59),{308,1},Rule);
            Label(B+Vec(74,28),Actions[I],21,Ink);
            const Vec C = B+Vec(34,28);
            if (I==0) Stroke(C,{{-7,-11},{11,0},{-7,11},{-7,-11}},Ink,3);
            else if (I==1)
            {
                for (float Y : {-9.f,0.f,9.f})
                {
                    const float X = Y==0 ? 6 : -5;
                    Stroke(C+Vec(0,Y),{{-13,0},{X-3,0},{X,-3},{X+3,0},{13,0}},Ink);
                    Stroke(C+Vec(X,Y),{{-3,0},{0,3},{3,0}},Ink);
                }
            }
            else Stroke(C,{{-13,-1},{0,-12},{13,-1},{10,-4},{10,11},{3,11},{3,2},{-3,2},{-3,11},{-10,11},{-10,-4}},Ink);
        }
        Label(O+Vec(879,190),TEXT("Ball controls"),22,White);
        Box(O+Vec(879,219),{325,1},Rule);
        Box(O+Vec(879,214),{157,4},Ice);
        const bool Show = Player.GetPreferences().bShowBallControls;
        const Vec T = O+Button(3);
        if (Player.GetPauseChoice()==3) Box(T-Vec(10,0),{345,44},Ice,-.3f);
        Label(T+Vec(0,22),TEXT("Show while driving"),14,Player.GetPauseChoice()==3 ? Navy : White);
        Box(T+Vec(285,11),{40,22},Show ? FLinearColor(.03f,.25f,.37f) : FLinearColor(.12f,.18f,.23f),0,&Round);
        Box(T+Vec(Show ? 306 : 288,14),{16,16},Show ? Ice : White,0,&Round);
        Label(T+Vec(0,66),Player.GetMenuFeedback(),13,White);
        Box(O+Vec(60,637),{1160,1},Rule);
        const bool Pad = Player.UsesMenuGamepad();
        const bool Sony = Pad && Player.UsesPlayStation();
        Key(O+Vec(522,678),Sony ? TEXT("X") : Pad ? TEXT("A") : TEXT("Enter"),Pad ? 26 : 57,Pad);
        Label(O+Vec(565,678),TEXT("Select"),16,White);
        Box(O+Vec(647,664),{1,28},Rule);
        Key(O+Vec(701,678),Sony ? TEXT("Options") : Pad ? TEXT("Menu") : TEXT("Esc"),Sony ? 80 : Pad ? 60 : 38);
        Label(O+Vec(747,678),TEXT("Resume"),16,White);
    }
}

void SPaddlePlayOverlay::UpdateBallCam(bool bActive, double Now)
{
    if (bBallCam == bActive) return;
    bBallCam = bActive;
    BallCamChangedAt = Now;
}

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
        Paint.Pause(*Player,Game ? Game->GetGoalsScored() : 0);
        Paint.Shortcuts(*Player,true);
        return Paint.Layer;
    }
    if (!Player->GetHUD() || !Player->GetHUD()->bShowHUD) return Layer;
    if (Pref.bShowFPS && (!Player->IsControlsMenuOpen() || Player->IsConfirmingLeave()))
    {
        const Vec P(Paint.L.Size.X-125,24);
        Paint.Box(P,{97,30},Panel,-.34f);
        Paint.Label(P+Vec(49,15),FString::Printf(TEXT("%d FPS"),FMath::RoundToInt(GAverageFPS)),13,Ice,.5f);
    }
    if (Player->IsHome() || Player->IsGarage() || Player->InLobby() || Player->IsControlsMenuOpen() || Player->IsConfirmingLeave())
        return Paint.Layer;
    const bool Finished = Match.Score.Phase == EDuelPhase::Finished;
    if (Finished) Paint.Results(Match,*Player);
    if (Match.Score.Phase != EDuelPhase::Training)
    {
        Paint.Scoreboard(Match);
        if (!Finished) Paint.MatchDetails(Match);
        if (Finished || Player->IsInputKeyDown(EKeys::Tab) || Player->IsInputKeyDown(EKeys::Gamepad_Special_Left))
            Paint.MatchStats(Match,Finished);
        else if (Match.Score.Phase == EDuelPhase::Countdown)
        {
            const auto Key = !Player->UsesMenuGamepad() ? TEXT("TAB") : Player->UsesPlayStation() ? TEXT("CREATE") : TEXT("VIEW");
            Paint.Label({Paint.L.Size.X-28,185},FString(Key)+TEXT("    Match stats"),12,White,1,true,true);
        }
    }
    // Stack the optional diagnostics, connection warning and SHIFT-01
    // controls instead of drawing them over the same corner of the HUD.
    float SidebarTop = 24.f;
    if (const auto* Lan = Player->GetWorld()->GetGameState<APaddleLanState>())
    {
        if (Match.Score.Phase != EDuelPhase::Training) Paint.PlayerPings(*Lan);
        const bool Host = Lan->HasAuthority();
        if (Lan->bShowNetwork)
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
    if (!Car || Finished) return Paint.Layer;
    if (Pref.bCenterDot)
    {
        const Vec C = Paint.L.Size*.5f;
        Paint.Box(C-Vec(3,3),{6,6},Panel);
        Paint.Box(C-Vec(2,2),{4,4},White);
    }
    if (Car->HasShift())
    {
        const bool Pad = Player->UsesMenuGamepad();
        const FString Hint = Car->ShiftHint();
        const float W = Paint.Width(Hint,14) + 211;
        const bool Wide = W + 36 > Paint.L.Size.X * .5f - 216;
        const Vec P(36, FMath::Max(SidebarTop, Wide && Match.Score.Phase != EDuelPhase::Training ? 158.f : 34.f));
        Paint.Box(P,{W,44},Panel,-.18f);
        Paint.Box(P,{4,44},Ice,-.18f);
        Paint.Label(P+Vec(17,22),TEXT("SHIFT-01"),15,Ice);
        Paint.Key(P+Vec(140,22),Pad ? TEXT("L3 + R3") : TEXT("T"),Pad ? 78 : 32);
        Paint.Label(P+Vec(195,22),Hint,14,White);
        if (Car->IsShiftActive()) return Paint.Layer;
    }
    if (!Car->IsOut() && (Pref.bFlipStatus || Pref.bResetNotice))
    {
        const Vec P = Paint.L.Size - Vec(151, Pref.BoostMeter == EPaddleBoostMeter::ArcDial ? 179 : 128);
        if (Pref.bFlipStatus)
        {
            const bool Ready = Car->HasFlipOrJump();
            const auto Ink = Ready ? Ice : FLinearColor(.58f,.61f,.66f);
            Paint.Box(P,{114,25},Panel,-.25f);
            Paint.Box(P+Vec(9,7),{5,11},Ink,-.25f);
            Paint.Label(P+Vec(63,12),Ready ? TEXT("FLIP READY") : TEXT("NO FLIP"),11,Ink,.5f);
        }
        if (Pref.bResetNotice && Car->ResetNotice() > 0)
        {
            const float Fade = FMath::Min(1.f,Car->ResetNotice()*4.f);
            const Vec Origin = P-Vec(26,Pref.bFlipStatus ? 36 : 5);
            Paint.Box(Origin,{140,31},Ice.CopyWithNewOpacity(.95f*Fade),-.25f);
            Paint.Label(Origin+Vec(70,15),TEXT("FLIP RESET"),15,Panel.CopyWithNewOpacity(Fade),.5f);
        }
    }
    Paint.Meter(Pref.BoostMeter,FMath::Clamp(FMath::RoundToInt(Car->GetBoostCharge()),0,100),Car->IsSupersonic());
    if (!Car->IsLookingBack() && !Car->IsOut() && !Player->IsFreePlayPaused())
        Paint.BallCam(*Player,bBallCam,float(Player->GetWorld()->GetTimeSeconds()-BallCamChangedAt));
    if (Game && !Player->IsInDuel())
    {
        if (Pref.bShowBallControls) Paint.Shortcuts(*Player,false);
        const float Alpha = Game->GoalAnnouncementOpacity();
        if (Alpha > 0)
        {
            const Vec P(Paint.L.Size.X*.5f,42);
            Paint.Box(P-Vec(74,20),{148,40},{.003f,.016f,.043f,.9f*Alpha},-.34f);
            Paint.Label(P,FString::Printf(TEXT("Goals    %d"),Game->GetGoalsScored()),17,{1,1,1,Alpha},.5f);
        }
    }
    return Paint.Layer;
}

FReply SPaddlePlayOverlay::OnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
    if (!Player.IsValid() || Mode != EPaddleOverlay::Pause || E.GetCursorDelta().IsNearlyZero()) return FReply::Unhandled();
    Player->UseMenuPointer();
    const int32 I = Hit(G,E);
    if (I!=INDEX_NONE) Player->FocusPauseChoice(I);
    return FReply::Handled();
}

FReply SPaddlePlayOverlay::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
    if (Mode != EPaddleOverlay::Pause || E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
    Pressed = Hit(G,E);
    if (Player.IsValid() && Pressed!=INDEX_NONE) Player->FocusPauseChoice(Pressed);
    return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPaddlePlayOverlay::OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
    if (Mode != EPaddleOverlay::Pause || E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
    const int32 I = Hit(G,E);
    const bool Click = I!=INDEX_NONE && I==Pressed;
    Pressed = INDEX_NONE;
    if (Click && Player.IsValid()) Player->ChoosePause(I);
    return FReply::Handled().ReleaseMouseCapture();
}
