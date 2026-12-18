#include "SPaddleLobby.h"

#include "Engine/World.h"
#include "HAL/PlatformApplicationMisc.h"
#include "InputKeyEventArgs.h"
#include "PaddleLan.h"
#include "PaddleGameMode.h"
#include "PaddleOnline.h"
#include "PaddlePlayerController.h"
#include "PaddleTouring.h"

using namespace PaddleLobbyUI;

namespace
{
    struct FButton { float X, Y, W, H; };
    constexpr FButton Buttons[] = {
        {52,445,160,62}, {224,445,197,62}, {433,445,162,62},
        {52,306,211,78}, {275,306,230,78}, {517,306,194,78}, {723,306,197,78},
        {817,44,103,44}, {812,445,108,62}, {337,42,126,56}, {607,445,193,62}
    };
    static_assert(UE_ARRAY_COUNT(Buttons) == Remove1);

    FButton RemoveButton(const FPaddleLobby& Lobby, int32 Seat)
    {
        const bool Orange = Lobby.Players[Seat].bOrange;
        int32 Row = 0;
        for (int32 I = 0; I < Seat; ++I)
            if (Lobby.Occupied(I) && Lobby.Players[I].bOrange == Orange) ++Row;
        return {52.f + 443.f * Orange + 331.f, Lobby.bDoubles ? 161.f + Row * 44.f : 180.f, 82.f, 33.f};
    }

    struct FLayout
    {
        float Scale;
        FVector2f Origin;
        float Extra;
        FLayout(const FGeometry& G, bool bPark) : Extra(bPark ? 82.f : 0.f)
        {
            const FVector2f Size(G.GetLocalSize());
            Scale = FMath::Max(.01f, FMath::Min(Size.X / 1120, Size.Y / (678 + Extra)));
            Origin = .5f * (Size / Scale - FVector2f(972, 574 + Extra));
        }
        FButton Button(int32 I) const
        {
            auto B = Buttons[I];
            if (B.Y == 445) B.Y += Extra;
            return B;
        }
        int32 Hit(const FGeometry& G, const FPointerEvent& E, const APaddlePlayerController& Player) const
        {
            const FVector2f Mouse = FVector2f(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / Scale - Origin;
            const auto* State = Player.GetWorld()->GetGameState<APaddleLanState>();
            for (int32 I = 0; I < Count; ++I)
            {
                if (I >= Remove1 && (!State || !Player.LobbyRowEnabled(I))) continue;
                const auto B = I < Remove1 ? Button(I) : RemoveButton(State->Lobby, I - Remove1 + 1);
                if (Mouse.X >= B.X && Mouse.X < B.X+B.W && Mouse.Y >= B.Y && Mouse.Y < B.Y+B.H) return I;
            }
            return INDEX_NONE;
        }
    };
}

void APaddlePlayerController::ShowLobby(bool bShow)
{
    if (bShow == bLobbyOpen || !IsLocalController()) return;
    if (bShow && bControlsMenuOpen) ToggleControlsMenu();
    PendingExit = EExit::None;
    bLobbyOpen = bShow;
    if (bShow) Chat.LeaveMatch();
    if (bGarage && !bHome) CloseGarage();
    LobbyChoice = Ready;
    ConfirmRemove = INDEX_NONE;
    bEditingName = false;
    NameDraft.Reset();
    LobbyNotice.Reset();
    Super::FlushPressedKeys();
    AxesAwaitingNeutral = DeflectedAxes;
    SetMenuVisible(bShow);
}

void APaddlePlayerController::FocusLobby(int32 Row)
{
    if (!LobbyRowEnabled(Row)) return;
    if (LobbyChoice != Row) ConfirmRemove = INDEX_NONE;
    LobbyChoice = Row;
}

bool APaddlePlayerController::LobbyRowEnabled(int32 Row) const
{
    if (Row < 0 || Row >= Count || !bLobbyOpen) return false;
    if (Row == Copy) return HasAuthority() && IsPrivateMatch();
    const auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (Row >= Remove1)
        return HasAuthority() && State && State->Lobby.CanRemove(Row - Remove1 + 1, State->Lobby.Revision);
    if (Row == Format) return HasAuthority() && State && !State->Lobby.bResuming && State->Lobby.Players.Num() <= 2;
    if (State && State->Lobby.bResuming)
    {
        if (Row == Team) return HasAuthority() && State->Lobby.Count() < State->Lobby.Capacity();
        if (Row == Ready) return State->Lobby.Count() == State->Lobby.Capacity();
        if (Row >= Arena && Row <= Boost) return false;
    }
    return Row < Arena || Row > Boost || HasAuthority();
}

void APaddlePlayerController::TypeName(TCHAR C)
{
    if (!bEditingName || NameDraft.Len() >= 16) return;
    if (FChar::IsAlnum(C) || C == '-' || C == '_' || C == ' ') NameDraft.AppendChar(C);
}

void APaddlePlayerController::ChooseLobby(int32 Row)
{
    auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (!State || !LobbyRowEnabled(Row)) return;
    PlayMenuConfirm();
    if (Row == Leave) return LeaveNetworkMatch();
    FPaddleLobby& Lobby = State->Lobby;
    const int32 Seat = State->LocalSeat();
    if (!Lobby.Players.IsValidIndex(Seat)) return;
    FocusLobby(Row);
    if (bEditingName)
    {
        bEditingName = false;
        if (Row == Name && !FPaddleLobby::CleanName(NameDraft).IsEmpty())
            ServerLobbyAction(EPaddleLobbyAction::Rename, Lobby.Revision, NameDraft);
        NameDraft.Reset();
        return;
    }
    if (Row >= Remove1)
    {
        const int32 Target = Row - Remove1 + 1;
        const double Now = FPlatformTime::Seconds();
        if (ConfirmRemove == Target && RemoveRevision == Lobby.Revision && Now < ConfirmUntil)
        {
            ConfirmRemove = INDEX_NONE;
            if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>())
                Game->RemoveLobbyGuest(this, Target, RemoveRevision);
            FocusLobby(Ready);
        }
        else
        {
            ConfirmRemove = Target;
            RemoveRevision = Lobby.Revision;
            ConfirmUntil = Now + 5.;
        }
        return;
    }
    using A = EPaddleLobbyAction;
    A Action;
    switch (Row)
    {
    case Garage: return OpenMatchGarage();
    case Ready:
        Action = Lobby.Players[Seat].bReady ? A::Unready : A::Ready;
        break;
    case Team: Action = Lobby.bResuming ? A::Release : A::SwapTeams; break;
    case Format: Action = A::Format; break;
    case Arena: Action = A::Arena; break;
    case Map: Action = A::Map; break;
    case Duration: Action = A::Duration; break;
    case Boost: Action = A::Boost; break;
    case Name:
        bEditingName = true;
        return;
    case Copy:
        FPlatformApplicationMisc::ClipboardCopy(*UPaddleOnline::Get(GetWorld())->HostCode());
        CopiedUntil = FPlatformTime::Seconds() + 2;
        return;
    default: return;
    }
    ServerLobbyAction(Action, Lobby.Revision, {});
}

void APaddlePlayerController::LobbyInput(FKey Key)
{
    if (bEditingName)
    {
        if (Key == EKeys::BackSpace && !NameDraft.IsEmpty()) NameDraft.LeftChopInline(1);
        if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) ChooseLobby(Name);
        if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
        {
            bEditingName = false;
            NameDraft.Reset();
        }
        return;
    }
    if (ConfirmRemove != INDEX_NONE && (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right))
    {
        ConfirmRemove = INDEX_NONE;
        return;
    }
    const bool Up = Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up;
    const bool Down = Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down;
    const bool Left = Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left;
    const bool Right = Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right;
    if (LobbyChoice >= Count)
    {
        if (HandleParkInput(Key, LobbyChoice, Count)) return;
        LobbyChoice = Ready;
    }
    if (Key == EKeys::Tab || Key == EKeys::Gamepad_FaceButton_Top)
    {
        if (HandleParkInput(Key, LobbyChoice, Count)) ConfirmRemove = INDEX_NONE;
        return;
    }
    if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) return ChooseLobby(LobbyChoice);
    if (Key == EKeys::C) return ChooseLobby(Copy);
    if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right) return FocusLobby(Leave);
    if (!Up && !Down && !Left && !Right) return;
    // Search in screen space, skipping disabled controls and entire host-only rows.
    const auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (!State) return;
    if (LobbyChoice >= Remove1 && !LobbyRowEnabled(LobbyChoice))
    {
        ConfirmRemove = INDEX_NONE;
        LobbyChoice = Ready;
    }
    const auto Bounds = [&](int32 I)
    {
        return I < Remove1 ? Buttons[I] : RemoveButton(State->Lobby, I - Remove1 + 1);
    };
    const auto From = Bounds(LobbyChoice);
    const bool Horizontal = Left || Right;
    int32 Target = INDEX_NONE;
    float Best = TNumericLimits<float>::Max();
    for (int32 I = 0; I < Count; ++I)
    {
        if (I == LobbyChoice || !LobbyRowEnabled(I)) continue;
        const auto To = Bounds(I);
        const float DX = (To.X + To.W*.5f) - (From.X + From.W*.5f);
        const float DY = To.Y - From.Y;
        const bool SameRow = FMath::Abs(DY) < 30;
        if (SameRow != Horizontal) continue;
        const float Distance = Left ? -DX : Right ? DX : Up ? -DY : DY;
        if (Distance <= 0) continue;
        const float Cost = Distance + (Horizontal ? 0.f : .2f*FMath::Abs(DX));
        if (Cost < Best) { Best = Cost; Target = I; }
    }
    if (HasAuthority() && ShowParkSettings() && ((Down && From.Y == 306) || (Up && From.Y == 445)))
    {
        LobbyChoice = Count + (Up || GetParkSettings().Randomness == 100 ? 2 : 0);
        return;
    }
    if (Target != INDEX_NONE) FocusLobby(Target);
}

void SPaddleLobby::Construct(const FArguments& InArgs)
{
    Player = InArgs._Player;
    SetCanTick(true);
}

FReply SPaddleLobby::OnKeyDown(const FGeometry&, const FKeyEvent& E)
{
    if (Player.IsValid()) Player->InputKey(FInputKeyEventArgs(nullptr, E.GetInputDeviceId(), E.GetKey(),
        E.IsRepeat() ? IE_Repeat : IE_Pressed, FPlatformTime::Cycles64()));
    return FReply::Handled();
}

FReply SPaddleLobby::OnKeyChar(const FGeometry&, const FCharacterEvent& E)
{
    if (Player.IsValid()) Player->TypeName(E.GetCharacter());
    return FReply::Handled();
}

FReply SPaddleLobby::OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent& E)
{
    if (Player.IsValid()) Player->InputKey(FInputKeyEventArgs(nullptr, E.GetInputDeviceId(), E.GetKey(),
        E.GetAnalogValue(), FApp::GetDeltaTime(), 1, FPlatformTime::Cycles64()));
    return FReply::Handled();
}

FReply SPaddleLobby::OnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
    if (Player.IsValid() && !Player->bEditingName && !E.GetCursorDelta().IsNearlyZero())
        Player->FocusLobby(FLayout(G, Player->ShowParkSettings()).Hit(G,E,*Player));
    return FReply::Handled();
}

FReply SPaddleLobby::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
    if (Player.IsValid() && E.GetEffectingButton() == EKeys::LeftMouseButton)
        Player->ChooseLobby(FLayout(G, Player->ShowParkSettings()).Hit(G,E,*Player));
    return FReply::Handled();
}

int32 SPaddleLobby::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
    FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
    if (!Player.IsValid()) return Layer;
    const auto* State = Player->GetWorld()->GetGameState<APaddleLanState>();
    if (!State) return Layer;
    const auto& Lobby = State->Lobby;
    const bool bHost = Player->HasAuthority();
    const int32 Local = State->LocalSeat();
    const bool bPrivate = Player->IsPrivateMatch();
    const FLayout L(G, Player->ShowParkSettings());
    using namespace Touring;
    const auto Box = [&](float X, float Y, float W, float H, FLinearColor Color, const FSlateBrush& Brush = Touring::Button)
    {
        const auto Geo = G.ToPaintGeometry(FVector2f(W,H), FSlateLayoutTransform(L.Scale, (L.Origin + FVector2f(X,Y))*L.Scale));
        FSlateDrawElement::MakeBox(Out, ++Layer, Geo, &Brush, ESlateDrawEffect::None, Color);
    };
    const auto Caption = [&](float X, float Y, const FString& Text, int32 Points, FLinearColor Color, float MaxWidth = 868.f)
    {
        auto Face = Font(Points);
        const float W = Measure(Text,Face).X;
        if (W > MaxWidth) Face.Size = FMath::FloorToFloat(Points * MaxWidth / W);
        const auto Geo = G.ToPaintGeometry(FVector2f(MaxWidth,Points*2), FSlateLayoutTransform(L.Scale, (L.Origin + FVector2f(X,Y))*L.Scale));
        FSlateDrawElement::MakeText(Out, ++Layer, Geo, Text, Face, ESlateDrawEffect::None, Color);
    };
    const auto Center = [&](FButton B, const FString& Text, int32 Points, FLinearColor Color)
    {
        Touring::Label(G,Out,Layer,L.Scale,L.Origin+FVector2f(B.X+B.W*.5f,B.Y+B.H*.5f),Text,Font(Points),Color,B.W-14);
    };
    const FLinearColor Mint = FLinearColor::FromSRGBColor(FColor(166,225,182));
    const FVector2f Size = FVector2f(G.GetLocalSize()) / L.Scale;
    Box(-L.Origin.X,-L.Origin.Y,Size.X,Size.Y,Pine.CopyWithNewOpacity(.46f));
    Box(0,0,972,574+L.Extra,Pine.CopyWithNewOpacity(.96f));
    Caption(52,23,FString::Printf(TEXT("%s    /    v%s"), bPrivate ? TEXT("Private match") : TEXT("Local network"), *UPaddleOnline::Release()),12,Honey,270);
    Touring::Label(G,Out,Layer,L.Scale,L.Origin+FVector2f(180,73),
        Lobby.bResuming ? TEXT("Match paused") : TEXT("Match lobby"),Title(35),Cream,264);
    if (bPrivate && bHost)
    {
        Caption(482,32,TEXT("MATCH CODE"),11,Muted);
        Caption(482,57,UPaddleOnline::Get(Player->GetWorld())->HostCode(),16,Cream,316);
    }
    else
    {
        Caption(663,36,bHost ? TEXT("LOCAL NETWORK") : TEXT("CONNECTED"),13,Honey);
        Caption(663,62,bHost ? TEXT("Share your LAN address") : TEXT("Waiting for drivers"),14,Cream,256);
    }

    const bool Confirming = Lobby.CanRemove(Player->ConfirmRemove, Player->RemoveRevision) &&
        Player->ConfirmUntil > FPlatformTime::Seconds();
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const float X = 52 + 443*Side;
        const auto Tone = Side ? TeamOrange : TeamBlue;
        Box(X,124,425,135,Side ? FLinearColor(.12f,.048f,.031f) : Surface);
        Caption(X+21,136,Side ? TEXT("ORANGE") : TEXT("BLUE"),13,Tone);
        int32 Row = 0;
        for (int32 Seat = 0; Seat < Lobby.Capacity(); ++Seat)
        {
            if (!Lobby.Occupied(Seat) || int32(Lobby.Players[Seat].bOrange) != Side) continue;
            const auto& P = Lobby.Players[Seat];
            const bool bEditing = Seat == Local && Player->bEditingName;
            const FString Title = bEditing ? Player->NameDraft + TEXT("|") : P.Name;
            const float Y = Lobby.bDoubles ? 167 + Row * 44 : 186;
            const bool Manage = bHost && Seat > 0 && !Lobby.bResuming;
            Caption(X+16,Y,Title,Manage ? 12 : 14,Seat == Local ? Cream : Tone,Manage ? 140 : 186);
            if (!Manage) Caption(X+208,Y+3,Seat == Local ? TEXT("YOU") : Seat == 0 ? TEXT("HOST") : TEXT(""),10,Muted);
            Caption(X+(Manage ? 164 : 258),Y+2,P.bChoosingCar ? TEXT("Choosing car") :
                !P.bLoaded ? TEXT("Loading") : P.bReady ? TEXT("Ready") : TEXT("Not ready"),
                10,P.bChoosingCar ? Honey : P.bReady ? Mint : Muted,90);
            if (Seat > 0)
                Caption(X+(Manage ? 263 : 354),Y+3,P.Ping < 0 ? TEXT("...") : FString::Printf(TEXT("%d ms"),P.Ping),10,Muted,64);
            if (Manage)
            {
                const auto B = RemoveButton(Lobby,Seat);
                const bool RemoveFocused = Player->LobbyChoice == Remove1 + Seat - 1;
                const bool Confirm = Confirming && Player->ConfirmRemove == Seat;
                Box(B.X,B.Y,B.W,B.H,Confirm ? TeamOrange : RemoveFocused ? Honey : Pine);
                Center(B,Confirm ? TEXT("Confirm") : TEXT("Remove"),11,RemoveFocused || Confirm ? Pine : Cream);
            }
            ++Row;
        }
        for (; Row < Lobby.Capacity()/2; ++Row)
        {
            const float Y = Lobby.bDoubles ? 167 + Row * 44 : 186;
            const FString Waiting = bHost ? FString::Printf(TEXT("Seat reserved   %d s"),State->ReservedSeconds) : TEXT("Reconnecting...");
            Caption(X+21,Y,Lobby.bResuming ? Waiting : TEXT("Waiting for player"),15,Muted);
        }
    }
    Caption(52,275,bHost ? TEXT("MATCH SETTINGS") : TEXT("MATCH SETTINGS    /    HOST CONTROLS"),12,Muted);
    const bool bReady = Lobby.Players.IsValidIndex(Local) && Lobby.Players[Local].bReady;
    const bool bWaiting = Lobby.bResuming && Lobby.Count() < Lobby.Capacity();
    const FString Captions[] = {bReady ? TEXT("Unready") : bWaiting ? TEXT("Waiting...") : TEXT("Ready up"),
        bWaiting && bHost ? TEXT("End match") : Lobby.bResuming ? TEXT("Teams locked") : TEXT("Switch teams"),
        Player->bEditingName ? TEXT("Save name") : TEXT("Edit name"),
        PaddleStyle::GetName(static_cast<EPaddleVisualStyle>(Lobby.Arena)),
        PaddleMap::Name(Lobby.Map),
        FString::Printf(TEXT("%d minutes"),Lobby.Minutes),Lobby.bUnlimited ? TEXT("Unlimited") : TEXT("Standard"),
        Player->CopiedUntil > FPlatformTime::Seconds() ? TEXT("Copied") : TEXT("Copy"),TEXT("Leave"),
        Lobby.bDoubles ? TEXT("2v2") : TEXT("1v1"), TEXT("Change Car")};
    const TCHAR* Fields[] = {TEXT("ARENA"),TEXT("MAP"),TEXT("DURATION"),TEXT("BOOST")};
    static_assert(UE_ARRAY_COUNT(Captions) == Remove1 && UE_ARRAY_COUNT(Fields) == Boost - Arena + 1);
    for (int32 I = 0; I < Remove1; ++I)
    {
        if (I == Copy && !(bPrivate && bHost)) continue;
        const auto B = L.Button(I);
        const bool bEnabled = Player->LobbyRowEnabled(I);
        const bool bFocus = bEnabled && Player->LobbyChoice == I;
        const bool bOption = I >= Arena && I <= Boost;
        const bool Field = bOption || I == Format;
        if (Field && bFocus) Box(B.X,B.Y,B.W,B.H,Touring::Focus.GetTint(FWidgetStyle()),Touring::Focus);
        else Box(B.X,B.Y,B.W,B.H,bFocus ? Honey : Surface);
        if (Field)
        {
            Caption(B.X+14,B.Y+(bOption ? 9 : 3),bOption ? Fields[I-Arena] : TEXT("FORMAT"),10,bFocus ? Honey : Muted);
            if (bEnabled) Center({B.X+B.W-34,B.Y,34,B.H},TEXT("›"),18,Honey);
            Caption(B.X+14,B.Y+(bOption ? 33 : 20),Captions[I],16,bEnabled ? Cream : Muted,B.W-48);
        }
        else Center(B,Captions[I],I == Copy ? 13 : 16,bFocus ? Pine : bEnabled ? Cream : Muted);
    }
    const int32 Seconds = State->Score.bOvertime ? FMath::FloorToInt(State->Score.Clock) : FMath::CeilToInt(State->Score.Clock);
    const FString Resume = FString::Printf(TEXT("Blue %d - %d Orange    %s%d:%02d    %s"),
        State->Score.Blue,State->Score.Orange,State->Score.bOvertime ? TEXT("OT +") : TEXT(""),Seconds/60,Seconds%60,
        bWaiting ? TEXT("Waiting for reconnect.") : TEXT("Ready up to resume at kickoff."));
    const FString Status = Confirming ? FString::Printf(TEXT("Remove %s from the lobby? Select Confirm or go back to cancel."), *Lobby.Players[Player->ConfirmRemove].Name) :
        !Player->LobbyNotice.IsEmpty() ? Player->LobbyNotice :
        Player->bEditingName ? TEXT("Type a name and press Enter to save. Esc cancels.") :
        Lobby.bResuming ? Resume :
        Lobby.Count() < Lobby.Capacity() ? FString::Printf(TEXT("%d / %d players    Invite friends to fill the open seats."),Lobby.Count(),Lobby.Capacity()) :
        bReady ? TEXT("Waiting for other players to ready up.") : TEXT("Kickoff starts when everyone is ready.");
    Caption(52,397+L.Extra,Status,14,bReady ? Mint : Cream);
    Caption(52,529+L.Extra,Player->UsesMenuGamepad() && Player->UsesPlayStation() ? TEXT("D-pad    Navigate       Cross    Select       Circle    Focus Leave") :
        Player->UsesMenuGamepad() ? TEXT("D-pad    Navigate       A    Select       B    Focus Leave") :
        TEXT("Arrows    Navigate       Enter    Select       Esc    Focus Leave"),12,Muted);
    if (bHost && L.Extra > 0)
        Caption(744,529+L.Extra,Player->UsesMenuGamepad() ?
            (Player->UsesPlayStation() ? TEXT("Triangle    Obstacles") : TEXT("Y    Obstacles")) :
            TEXT("Tab    Obstacles"),12,Honey);
    return Layer;
}
