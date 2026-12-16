#include "SPaddlePlayOverlay.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/HUD.h"
#include "PaddleCar.h"
#include "PaddleFreePlay.h"
#include "PaddleGameMode.h"
#include "PaddlePlayerController.h"
#include "Styling/CoreStyle.h"

namespace
{
    const FLinearColor Ice = FLinearColor::FromSRGBColor(FColor(133,233,255));
    const FLinearColor Navy(.003f,.016f,.043f);
    const FLinearColor White = FLinearColor::White;
    const FLinearColor Rule(1,1,1,.26f);
    const FSlateRoundedBoxBrush KeyOutline(FLinearColor::Transparent, 6.f, White, 1.6f);
    const FSlateRoundedBoxBrush Round(White);
    const FSlateRoundedBoxBrush Circle(FLinearColor::Transparent, 13.f, White, 1.6f);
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

        void Key(Vec P, const FString& Text, float W, bool bRound=false)
        {
            Box(P-Vec(W/2,13),{W,26},FLinearColor::Transparent,0,bRound ? &Circle : &KeyOutline);
            Label(P,Text,13,White,.5f,false);
        }

        void Meter(EPaddleBoostMeter Type, int32 Value, bool bFast);
        void Shortcuts(const APaddlePlayerController& Player, const APaddleCar* Car, bool bPause);
        void Pause(const APaddlePlayerController& Player, int32 Goals);
    };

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

    void FPainter::Shortcuts(const APaddlePlayerController& Player, const APaddleCar* Car, bool bPause)
    {
        Vec P = bPause ? L.Origin+Vec(895,250) : Vec(41,36);
        if (!bPause)
            FSlateDrawElement::MakeGradient(Out,++Layer,Geo({0,0},{288,211}),
                {FSlateGradientStop(Vec{0,0},Navy),FSlateGradientStop(Vec{175,0},{.003f,.016f,.043f,.78f}),
                 FSlateGradientStop(Vec{288,0},FLinearColor::Transparent)},Orient_Vertical);
        for (const auto& Entry : PaddleFreePlay::Shortcuts())
        {
            const bool Pad = Player.UsesMenuGamepad() && !Player.IsBoundToControl(Entry.Pad);
            const bool Center = Pad && Entry.Action == PaddleFreePlay::EAction::Possession && Car && Car->HasFreeLookOffset();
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
            Label(P+Vec(bPause ? 34 : 24,0),Center ? TEXT("Center view") : Entry.Label,bPause ? 16 : 12,White);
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
        Paint.Meter(Pref.BoostMeter,65,false);
        return Paint.Layer;
    }
    const auto* Car = Cast<APaddleCar>(Player->GetPawn());
    const auto* Game = Player->GetWorld()->GetAuthGameMode<APaddleGameMode>();
    if (Mode==EPaddleOverlay::Pause)
    {
        Paint.Pause(*Player,Game ? Game->GetGoalsScored() : 0);
        Paint.Shortcuts(*Player,Car,true);
        return Paint.Layer;
    }
    if (!Car || Player->IsHome() || Player->InLobby() || Player->IsControlsMenuOpen()
        || !Player->GetHUD() || !Player->GetHUD()->bShowHUD) return Layer;
    Paint.Meter(Pref.BoostMeter,FMath::Clamp(FMath::RoundToInt(Car->GetBoostCharge()),0,100),Car->IsSupersonic());
    if (Game && !Player->IsInDuel())
    {
        if (Pref.bShowBallControls) Paint.Shortcuts(*Player,Car,false);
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
