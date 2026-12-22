#include "SPaddleCareer.h"
#include "InputKeyEventArgs.h"
#include "PaddleCareer.h"
#include "PaddlePlayerController.h"
#include "PaddleTouring.h"

namespace
{
    constexpr int32 PageSize = 4;
    constexpr const TCHAR* Modes[] = { TEXT("All matches"), TEXT("Online 1v1"), TEXT("Online 2v2"), TEXT("Vs bot"), TEXT("With bots"), TEXT("Online 1v2") };
    struct FCareerButton { FVector2f Pos, Size; };
    const FCareerButton Buttons[] = {
        {{56,100},{135,43}}, {{199,100},{132,43}}, {{339,100},{132,43}}, {{479,100},{92,43}},
        {{579,100},{114,43}}, {{701,100},{132,43}},
        {{506,31},{254,46}}, {{770,31},{134,46}}, {{914,31},{166,46}}, {{1090,31},{134,46}},
        {{1010,658},{58,40}}, {{1166,658},{58,40}}
    };

    struct FCareerLayout
    {
        float Scale;
        FVector2f Origin;
        explicit FCareerLayout(const FGeometry& G)
        {
            const FVector2f Size(G.GetLocalSize());
            Scale = FMath::Max(.01f, FMath::Min(Size.X / 1280, Size.Y / 720));
            Origin = (Size / Scale - FVector2f(1280,720)) * .5f;
        }
    };
}

void SPaddleCareer::Construct(const FArguments& Args)
{
    Player = Args._Player;
    Player->GetCareer();
    bFromResults = !Player->IsHome();
}

int32 SPaddleCareer::Pages() const
{
    return FMath::Max(1, FMath::DivideAndRoundUp(Player->GetCareer()->Current().Tables[Mode].Recent.Num(), PageSize));
}

void SPaddleCareer::Activate(int32 Index)
{
    // Keep a rematch on the same profile. Switching or editing is available at Home.
    if (bFromResults && Index >= Profile && Index < Back) return;
    auto& Save = *Player->GetCareer();
    Invalidate(EInvalidateWidgetReason::Paint);
    if (Editing != INDEX_NONE)
    {
        if (Index == Back) Editing = INDEX_NONE;
        else if (Index == Rename)
        {
            bInvalid = !Save.SetName(Draft, Editing == Create);
            if (bInvalid) return;
            Editing = INDEX_NONE;
            Page = 0;
            Save.Store();
        }
        return;
    }
    if (Index == Back) return Player->CloseCareer();
    if (Index == Previous || Index == Next)
        Page = FMath::Clamp(Page + (Index == Previous ? -1 : 1), 0, Pages() - 1);
    else if (Index >= All && Index <= Uneven)
    {
        Mode = Index;
        Page = 0;
    }
    else if (Index == Profile && !Save.bReadOnly)
    {
        if (!Save.bSaveFailed) Save.Active = (Save.Active + 1) % Save.Profiles.Num();
        Page = 0;
        Save.Store();
    }
    else if ((Index == Rename || Index == Create) && !Save.bReadOnly)
    {
        Editing = Index;
        Draft = Index == Create ? FString() : Save.Current().Name;
        bInvalid = false;
        Focus = Rename;
    }
}

void SPaddleCareer::Key(FKey Input)
{
    const bool Cancel = Input == EKeys::Escape || Input == EKeys::Gamepad_FaceButton_Right;
    const bool Accept = Input == EKeys::Enter || Input == EKeys::Gamepad_FaceButton_Bottom;
    Invalidate(EInvalidateWidgetReason::Paint);
    if (Cancel) return Activate(Back);
    if (Editing != INDEX_NONE)
    {
        if (Input == EKeys::BackSpace && !Draft.IsEmpty()) Draft.LeftChopInline(1);
        if (Accept) Activate(Rename);
        return;
    }
    if (Accept) return Activate(Focus);
    if (Input == EKeys::BackSpace) return Activate(Back);
    if (Input == EKeys::PageUp || Input == EKeys::Gamepad_LeftShoulder) return Activate(Previous);
    if (Input == EKeys::PageDown || Input == EKeys::Gamepad_RightShoulder) return Activate(Next);
    const bool Up = Input == EKeys::Up || Input == EKeys::Gamepad_DPad_Up;
    const bool Down = Input == EKeys::Down || Input == EKeys::Gamepad_DPad_Down;
    if (Up || Down) Focus = Focus <= Uneven ? (bFromResults ? Back : Profile) : Mode;
    const bool Left = Input == EKeys::Left || Input == EKeys::Gamepad_DPad_Left;
    const bool Right = Input == EKeys::Right || Input == EKeys::Gamepad_DPad_Right;
    if (Left || Right)
    {
        if (bFromResults && Focus == Back) return;
        const int32 Start = Focus <= Uneven ? All : Profile;
        const int32 Length = Start == All ? int32(EPaddleCareerMode::Count) : 4;
        Focus = Start + (Focus - Start + (Left ? Length - 1 : 1)) % Length;
        if (Focus <= Uneven) Activate(Focus);
    }
}

int32 SPaddleCareer::Hit(const FGeometry& G, const FPointerEvent& E) const
{
    static_assert(UE_ARRAY_COUNT(Buttons) == Count);
    const FCareerLayout Layout(G);
    const FVector2f Point = FVector2f(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / Layout.Scale - Layout.Origin;
    for (int32 I = 0; I < Count; ++I)
    {
        if (Editing != INDEX_NONE && I != Rename && I != Back) continue;
        if (bFromResults && I >= Profile && I < Back) continue;
        if (I >= Previous && Pages() == 1) continue;
        const auto D = Point - Buttons[I].Pos;
        if (D.X >= 0 && D.Y >= 0 && D.X <= Buttons[I].Size.X && D.Y <= Buttons[I].Size.Y) return I;
    }
    return INDEX_NONE;
}

FReply SPaddleCareer::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
    if (Player.IsValid() && E.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        const int32 Index = Hit(G,E);
        if (Index != INDEX_NONE) Activate(Index);
    }
    return FReply::Handled();
}

FReply SPaddleCareer::OnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
    if (Player.IsValid() && !E.GetCursorDelta().IsNearlyZero())
    {
        const int32 Index = Hit(G,E);
        if (Index != INDEX_NONE)
        {
            Focus = Index;
            Invalidate(EInvalidateWidgetReason::Paint);
        }
    }
    return FReply::Handled();
}

FReply SPaddleCareer::OnKeyDown(const FGeometry&, const FKeyEvent& E)
{
    if (Player.IsValid()) Player->InputKey(FInputKeyEventArgs(nullptr, E.GetInputDeviceId(), E.GetKey(),
        E.IsRepeat() ? IE_Repeat : IE_Pressed, FPlatformTime::Cycles64()));
    return FReply::Handled();
}

FReply SPaddleCareer::OnKeyChar(const FGeometry&, const FCharacterEvent& E)
{
    const TCHAR C = E.GetCharacter();
    if (Editing != INDEX_NONE && Draft.Len() < 16 && (FChar::IsAlnum(C) || C == '-' || C == '_' || C == ' '))
    {
        Draft.AppendChar(C);
        bInvalid = false;
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    return FReply::Handled();
}

FReply SPaddleCareer::OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent& E)
{
    if (Player.IsValid()) Player->InputKey(FInputKeyEventArgs(nullptr, E.GetInputDeviceId(), E.GetKey(),
        E.GetAnalogValue(), FApp::GetDeltaTime(), 1, FPlatformTime::Cycles64()));
    return FReply::Handled();
}

int32 SPaddleCareer::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
    FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
    if (!Player.IsValid()) return Layer;
    using namespace Touring;
    const auto& Save = *Player->GetCareer();
    const auto& Table = Save.Current().Tables[Mode];
    const FCareerLayout Layout(G);
    const auto Box = [&](FVector2f Pos, FVector2f Size, FLinearColor Color, const FSlateBrush& Brush = Touring::Button)
    {
        const auto Geo = G.ToPaintGeometry(Size, FSlateLayoutTransform(Layout.Scale, (Layout.Origin + Pos) * Layout.Scale));
        FSlateDrawElement::MakeBox(Out, ++Layer, Geo, &Brush, ESlateDrawEffect::None, Color);
    };
    const auto Text = [&](float X, float Y, const FString& Value, int32 Pt, FLinearColor Color, float Width)
    {
        Label(G, Out, Layer, Layout.Scale, Layout.Origin + FVector2f(X,Y), Value, Font(Pt), Color, Width);
    };
    Box(-Layout.Origin, FVector2f(G.GetLocalSize()) / Layout.Scale, Pine.CopyWithNewOpacity(.94f));
    Label(G, Out, Layer, Layout.Scale, Layout.Origin + FVector2f(139,51), TEXT("Career"), Title(45), Cream, 170);
    const bool Edit = Editing != INDEX_NONE;
    const auto Action = [&](int32 I, const FString& Value)
    {
        const auto& B = Buttons[I];
        const bool Selected = I == Mode || (Edit && I == Profile);
        Box(B.Pos, B.Size, Selected ? Honey : Surface);
        if (Focus == I && !Selected) Box(B.Pos, B.Size, FLinearColor::White, Touring::Focus);
        const auto Center = B.Pos + B.Size * .5f;
        Text(Center.X, Center.Y, Value, I >= Previous ? 20 : 15, Selected ? Pine : Cream, B.Size.X - 18);
    };
    for (int32 I = All; I <= Uneven; ++I) Action(I, Modes[I]);
    if (bFromResults)
    {
        Text(389,54,TEXT("LOCAL PROFILE"),13,Muted,200);
        Text(633,54,Save.Current().Name,20,Honey,254);
        Action(Back,TEXT("‹ Results"));
    }
    else
    {
        const TCHAR* ProfileLabel = Save.Profiles.Num() > 1 ? TEXT("SWITCH PROFILE") : TEXT("LOCAL PROFILE");
        Text(389,54,Edit ? Editing == Create ? TEXT("NEW PROFILE") : TEXT("RENAME") : ProfileLabel,13,Muted,200);
        Action(Profile, Edit ? Draft + TEXT("|") : Save.Current().Name + (Save.Profiles.Num() > 1 ? TEXT("   ›") : TEXT("")));
        Action(Rename, Edit ? TEXT("Save") : TEXT("Rename"));
        if (!Edit) Action(Create, TEXT("+ New profile"));
        Action(Back, Edit ? TEXT("Cancel") : TEXT("Back"));
    }
    FString Hint = TEXT("Only completed matches count.");
    if (Edit) Hint = bInvalid ? TEXT("Choose a unique, non-empty name.") : TEXT("Type a name (16 characters max) and press Enter.");
    if (Save.bSaveFailed) Hint = bFromResults ? TEXT("Save failed. Retry in Career from Home.") : TEXT("Save failed. Select your profile to retry.");
    if (Save.bReadOnly) Hint = TEXT("Career file unreadable. Saving disabled.");
    Text(1032,122,Hint,13,Edit || Save.bReadOnly || Save.bSaveFailed ? Honey : Muted,380);

    Box({56,163},{634,114},Cream);
    Box({702,163},{522,114},Surface);
    const auto Stat = [&](float X, const TCHAR* Name, const FString& Value, bool Light)
    {
        Text(X,207,Value,28,Light ? Pine : Honey,154);
        Text(X,247,Name,13,Light ? Surface : Cream,154);
    };
    Stat(135,TEXT("Matches"),FString::FromInt(Table.Games()),true);
    Stat(293,TEXT("Wins"),FString::FromInt(Table.Wins),true);
    Stat(451,TEXT("Losses"),FString::FromInt(Table.Losses),true);
    Stat(609,TEXT("Win rate"),Table.Games() ? FString::FromInt(Table.WinRate()) + TEXT("%") : TEXT("—"),true);
    Stat(789,TEXT("Win streak"),FString::FromInt(Table.Streak),false);
    Stat(963,TEXT("Best streak"),FString::FromInt(Table.BestStreak),false);
    Stat(1137,TEXT("Fastest goal"),Table.Totals.FastestKmh ?
        FString::FromInt(Table.Totals.FastestKmh) + TEXT(" km/h") : TEXT("—"),false);

    const auto& T = Table.Totals;
    const int32 Values[] = { T.Goals, T.Assists, T.Shots, T.Saves, Table.Mvps };
    constexpr const TCHAR* Labels[] = { TEXT("Goals"), TEXT("Assists"), TEXT("Shots"), TEXT("Saves"), TEXT("MVP awards") };
    for (int32 I = 0; I < 5; ++I)
    {
        const float X = 56 + 236 * I;
        Box({X,289},{224,86},Surface);
        Text(X+112,319,FString::FromInt(Values[I]),23,I == 4 ? Honey : Cream,200);
        Text(X+112,353,Labels[I],13,Muted,200);
    }

    Label(G, Out, Layer, Layout.Scale, Layout.Origin + FVector2f(179,416), TEXT("Recent matches"), Title(26), Cream, 246);
    if (!Table.Games())
    {
        Box({56,450},{1168,184},Surface);
        Text(640,524,TEXT("Your first result will appear here"),21,Cream,900);
        Text(640,567,Mode == Bot ? TEXT("Choose Play 1v1 and finish a match against the bot.") :
            Mode == WithBots ? TEXT("Add a bot to a private match and finish the game.") :
            Mode == All ? TEXT("Finish an online match or play 1v1 against the bot.") :
            TEXT("Host or join an online match in this format and play to the final score."),15,Muted,980);
    }
    else
    {
        const float Columns[] = {362,542,705,812,900,988,1076,1171};
        constexpr const TCHAR* Headers[] = { TEXT("Mode"), TEXT("Map"), TEXT("Points"), TEXT("Goals"),
            TEXT("Assists"), TEXT("Shots"), TEXT("Saves"), TEXT("Award") };
        for (int32 I = 0; I < 8; ++I) Text(Columns[I],420,Headers[I],12,Muted,84);
        for (int32 I = 0; I < PageSize; ++I)
        {
            const int32 Index = Page * PageSize + I;
            if (!Table.Recent.IsValidIndex(Index)) break;
            const auto& Entry = Table.Recent[Index];
            const float Y = 470 + I * 50;
            Box({56,Y-22},{1168,44},Surface,Tile);
            Box({63,Y-16},{38,32},Entry.Won() ? Honey : TeamOrange,Tile);
            Text(82,Y,Entry.Won() ? TEXT("W") : TEXT("L"),14,Pine,32);
            Text(154,Y,FString::Printf(TEXT("%d – %d%s"),Entry.ForGoals,Entry.Against,
                Entry.bOvertime ? TEXT(" OT") : TEXT("")),14,Cream,96);
            Text(246,Y,Entry.Played.ToString(TEXT("%d.%m.%y")),12,Muted,80);
            const int32 Type = static_cast<int32>(Entry.Mode);
            Text(362,Y,Type < UE_ARRAY_COUNT(Modes) ? Modes[Type] : TEXT("—"),13,Cream,142);
            Text(542,Y,PaddleMap::Name(Entry.Map),13,Cream,182);
            const auto& Stats = Entry.Stats;
            const int32 Row[] = { Stats.Points(), Stats.Goals, Stats.Assists, Stats.Shots, Stats.Saves };
            for (int32 J = 0; J < 5; ++J) Text(Columns[J+2],Y,FString::FromInt(Row[J]),14,Cream,80);
            if (Entry.bMvp) Text(1171,Y,TEXT("MVP"),13,Honey,90);
        }
        if (Pages() > 1)
        {
            Action(Previous,TEXT("‹"));
            Action(Next,TEXT("›"));
            Text(1117,678,FString::Printf(TEXT("%d / %d"),Page + 1,Pages()),14,Cream,88);
        }
    }
    const TCHAR* Guide = !Player->UsesMenuGamepad() ? TEXT("Arrows   Navigate       Enter   Select       Esc   Back") :
        Player->UsesPlayStation() ? TEXT("D-pad   Navigate       Cross   Select       Circle   Back") :
            TEXT("D-pad   Navigate       A   Select       B   Back");
    Text(400,678,Guide,13,Muted,688);
    return Layer;
}
