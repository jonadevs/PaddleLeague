#include "SPaddleLobby.h"

#include "Slate/DeferredCleanupSlateBrush.h"
#include "ImageUtils.h"
#include "Engine/Texture2D.h"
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
    struct FButton
    {
        float X, Y, W, H;
        bool Contains(FVector2f P) const { return P.X >= X && P.X < X+W && P.Y >= Y && P.Y < Y+H; }
    };
    constexpr FButton Buttons[] = {
        {52,527,140,62}, {202,527,160,62}, {372,527,130,62},
        {52,306,174,78}, {234,306,151,78}, {393,306,134,78}, {535,306,131,78}, {674,306,105,78},
        {817,44,103,44}, {822,527,98,62}, {337,42,126,56}, {512,527,140,62},
        {787,306,133,78}, {358,128,107,30}, {801,128,107,30},
        {52,392,167,74}, {227,392,168,74}, {403,392,167,74}, {578,392,167,74}, {753,392,167,74}, {662,527,150,62}
    };
    static_assert(UE_ARRAY_COUNT(Buttons) == Remove1);

    constexpr int32 VisibleOptions = 6;

    EPaddleLobbyAction Setting(int32 Row)
    {
        using A = EPaddleLobbyAction;
        switch (Row)
        {
        case Format: return A::Format;
        case SeriesLength: return A::SeriesLength;
        case Rotation: return A::Rotation;
        case BreakTime: return A::BreakTime;
        case TeamRotation: return A::TeamRotation;
        case WarmUp: return A::WarmUp;
        case Difficulty: return A::Difficulty;
        case Arena: return A::Arena;
        case Map: return A::Map;
        case Duration: return A::Duration;
        case Boost: return A::Boost;
        case Replays: return A::Replays;
        default: checkNoEntry(); return A::Format;
        }
    }

    bool IsSetting(int32 Row) { return (Row >= SeriesLength && Row <= WarmUp) || Row == Format || Row == Difficulty || (Row >= Arena && Row <= Replays); }

    struct FOptionsLayout
    {
        FButton Panel;
        int32 First, Rows;
        bool bPreview;

        explicit FOptionsLayout(const APaddlePlayerController& PC)
        {
            const auto Field = Buttons[PC.LobbyChoice];
            bPreview = PC.LobbyChoice == Arena || PC.LobbyChoice == Map;
            First = PC.FirstLobbyOption;
            Rows = FMath::Min(VisibleOptions, FPaddleLobby::OptionCount(Setting(PC.LobbyChoice)));
            // Open the illustrated lists above the row to keep the controls and footer in view.
            Panel = bPreview ? FButton{Field.X, 26, 644, 270}
                : FButton{Field.X, Field.Y + Field.H + 8, FMath::Max(150.f,Field.W), 16.f + 40 * Rows};
            if (Field.Y == 392) Panel.Y = Field.Y - Panel.H - 8;
        }

        FButton Item(int32 I) const
        {
            return {Panel.X+8, Panel.Y+(bPreview ? 15 : 8)+40*I, bPreview ? 226.f : Panel.W-16, 40};
        }

        int32 Hit(FVector2f P) const
        {
            for (int32 I = 0; I < Rows; ++I)
            {
                if (Item(I).Contains(P)) return First+I;
            }
            return INDEX_NONE;
        }
    };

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
            Scale = FMath::Max(.01f, FMath::Min(Size.X / 1120, Size.Y / (760 + Extra)));
            Origin = .5f * (Size / Scale - FVector2f(972, 656 + Extra));
        }
        FButton Button(int32 I) const
        {
            auto B = Buttons[I];
            if (B.Y == 527) B.Y += Extra;
            return B;
        }
        FVector2f Point(const FGeometry& G, const FPointerEvent& E) const
        {
            return FVector2f(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / Scale - Origin;
        }
        int32 Hit(const FGeometry& G, const FPointerEvent& E, const APaddlePlayerController& Player) const
        {
            const FVector2f Mouse = Point(G,E);
            const auto* State = Player.GetWorld()->GetGameState<APaddleLanState>();
            for (int32 I = 0; I < Count; ++I)
            {
                if (I >= Remove1 && (!State || !Player.LobbyRowEnabled(I))) continue;
                const auto B = I < Remove1 ? Button(I) : RemoveButton(State->Lobby, I - Remove1 + 1);
                if (B.Contains(Mouse)) return I;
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
    if (bGarage && !bHome) CloseGarage();
    LobbyChoice = Ready;
    LobbyOption = INDEX_NONE;
    ConfirmRemove = INDEX_NONE;
    bEditingName = false;
    NameDraft.Reset();
    LobbyNotice.Reset();
    Super::FlushPressedKeys();
    AxesAwaitingNeutral = DeflectedAxes;
    SetMenuVisible(bShow);
    if (bShow) SeatBots();
}

void APaddlePlayerController::FocusLobby(int32 Row)
{
    if (LobbyOption != INDEX_NONE || !LobbyRowEnabled(Row)) return;
    if (LobbyChoice != Row) ConfirmRemove = INDEX_NONE;
    LobbyChoice = Row;
}

bool APaddlePlayerController::LobbyRowEnabled(int32 Row) const
{
    if (Row < 0 || Row >= Count || !bLobbyOpen) return false;
    if (Row == Copy) return HasAuthority() && IsPrivateMatch();
    const auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (State && State->Lobby.bAdvancing) return Row == Leave || (Row == Team && HasAuthority());
    if (Row == Drive) return State && State->Warmup.IsOffered();
    if (Row == WarmUp && GetNetMode() == NM_Standalone) return false;
    if (Row >= SeriesLength && Row <= WarmUp)
    {
        if (!HasAuthority() || !State || State->Lobby.bResuming) return false;
        if (Row == TeamRotation) return State->Lobby.BestOf == 1;
        return Row == SeriesLength || Row == WarmUp || State->Lobby.BestOf > 1;
    }
    if (Row >= Remove1)
        return HasAuthority() && State && State->Lobby.CanRemove(Row - Remove1 + 1, State->Lobby.Revision);
    if (Row == BlueBot || Row == OrangeBot)
        return HasAuthority() && State && State->Lobby.CanAddBot(Row == OrangeBot);
    if (Row == Difficulty || Row == Format)
        return HasAuthority() && State && !State->Lobby.bResuming && (Row != Format || State->Lobby.Players.Num() <= 3);
    if (State && State->Lobby.bResuming)
    {
        if (Row == Team) return HasAuthority() && State->Lobby.Count() < State->Lobby.Capacity();
        if (Row == Ready) return State->Lobby.Count() == State->Lobby.Capacity();
        if (Row >= Arena && Row <= Replays) return false;
    }
    return Row < Arena || Row > Replays || HasAuthority();
}

void APaddlePlayerController::TypeName(TCHAR C)
{
    if (!bEditingName || NameDraft.Len() >= 16) return;
    if (FChar::IsAlnum(C) || C == '-' || C == '_' || C == ' ') NameDraft.AppendChar(C);
}

void APaddlePlayerController::ChooseLobby(int32 Row)
{
    auto* State = GetWorld()->GetGameState<APaddleLanState>();
    if (LobbyOption != INDEX_NONE || !State || !LobbyRowEnabled(Row)) return;
    PlayMenuConfirm();
    if (Row == Leave) return LeaveNetworkMatch();
    FPaddleLobby& Lobby = State->Lobby;
    const int32 Seat = State->LocalSeat();
    if (!Lobby.Players.IsValidIndex(Seat)) return;
    FocusLobby(Row);
    LobbyNotice.Reset();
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
            {
                if (Lobby.Players[Target].bBot)
                    Game->LobbyAction(this, EPaddleLobbyAction::RemoveBot, RemoveRevision, {}, Target);
                else Game->RemoveLobbyGuest(this, Target, RemoveRevision);
            }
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
    if (Row == BlueBot || Row == OrangeBot)
    {
        if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>())
            Game->LobbyAction(this, EPaddleLobbyAction::AddBot, Lobby.Revision, {}, int32(Row == OrangeBot));
        if (!LobbyRowEnabled(Row)) FocusLobby(Ready);
        return;
    }
    if (IsSetting(Row))
    {
        OptionRevision = Lobby.Revision;
        FirstLobbyOption = 0;
        HighlightLobbyOption(Lobby.CurrentOption(Setting(Row)));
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
    case Drive: Action = A::Drive; break;
    case Team: Action = Lobby.bResuming || Lobby.bAdvancing ? A::Release : A::SwapTeams; break;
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

void APaddlePlayerController::HighlightLobbyOption(int32 Index)
{
    const int32 Num = FPaddleLobby::OptionCount(Setting(LobbyChoice));
    LobbyOption = FMath::Clamp(Index, 0, Num - 1);
    FirstLobbyOption = FMath::Clamp(FirstLobbyOption, LobbyOption - VisibleOptions + 1, LobbyOption);
}

void APaddlePlayerController::CloseLobbyOptions(bool bConfirm)
{
    const int32 Selected = LobbyOption;
    LobbyOption = INDEX_NONE;
    if (!LobbyRowEnabled(LobbyChoice)) return FocusLobby(Ready);
    if (!bConfirm || Selected == INDEX_NONE) return;
    PlayMenuConfirm();
    // Only the listen host can choose settings. Submit one exact value against the opening revision.
    if (auto* Game = GetWorld()->GetAuthGameMode<APaddleGameMode>())
    {
        Game->LobbyAction(this, Setting(LobbyChoice), OptionRevision, {}, Selected);
        if (LobbyChoice == Format)
            if (const auto* State = GetWorld()->GetGameState<APaddleLanState>())
                if (State->Lobby.CurrentOption(EPaddleLobbyAction::Format) != Selected)
                    LobbyNotice = TEXT("Free the extra seats before choosing a smaller format.");
    }
}

void APaddlePlayerController::LobbyInput(FKey Key)
{
    if (LobbyOption != INDEX_NONE)
    {
        if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up) HighlightLobbyOption(LobbyOption - 1);
        if (Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down) HighlightLobbyOption(LobbyOption + 1);
        if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) CloseLobbyOptions(true);
        if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right) CloseLobbyOptions(false);
        return;
    }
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
    if (HasAuthority() && ShowParkSettings() && ((Down && From.Y == 392) || (Up && From.Y == 527)))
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

void SPaddleLobby::Tick(const FGeometry&, double, float)
{
    Invalidate(EInvalidateWidgetReason::Paint);
    Preview.Reset();
    if (!Player.IsValid() || Player->LobbyOption == INDEX_NONE) return;
    const auto* State = Player->GetWorld()->GetGameState<APaddleLanState>();
    const int32 Row = Player->LobbyChoice;
    if (!State || Player->OptionRevision != State->Lobby.Revision || !Player->LobbyRowEnabled(Row))
        return Player->CloseLobbyOptions(false);
    if ((Row != Arena && Row != Map) || !FApp::CanEverRender()) return;

    // Load only highlighted stills. The widget owns them until the lobby closes.
    const FString Id = FPaddleLobby::OptionLabel(Setting(Row), Player->LobbyOption).Replace(TEXT(" "), TEXT(""));
    if (!Previews.Contains(Id))
    {
        auto& Brush = Previews.Add(Id);
        const FString Path = FPaths::ProjectContentDir()/TEXT("PaddleLeague/LobbyPreviews")/(Id + TEXT(".png"));
        if (auto* Image = FImageUtils::ImportFileAsTexture2D(Path))
            Brush = FDeferredCleanupSlateBrush::CreateBrush(Image);
    }
    Preview = Previews[Id];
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
    {
        const FLayout L(G, Player->ShowParkSettings());
        if (Player->LobbyOption != INDEX_NONE)
        {
            const int32 Index = FOptionsLayout(*Player).Hit(L.Point(G,E));
            if (Index != INDEX_NONE) Player->HighlightLobbyOption(Index);
        }
        else Player->FocusLobby(L.Hit(G,E,*Player));
    }
    return FReply::Handled();
}

FReply SPaddleLobby::OnMouseWheel(const FGeometry& G, const FPointerEvent& E)
{
    if (Player.IsValid() && Player->LobbyOption != INDEX_NONE && E.GetWheelDelta() != 0)
    {
        const int32 Step = E.GetWheelDelta() < 0 ? 1 : -1;
        const FOptionsLayout Menu(*Player);
        const int32 Hover = Menu.Hit(FLayout(G, Player->ShowParkSettings()).Point(G,E));
        const int32 Num = FPaddleLobby::OptionCount(Setting(Player->LobbyChoice));
        if (Hover == INDEX_NONE) Player->HighlightLobbyOption(Player->LobbyOption + Step);
        else
        {
            // Scroll the list under the pointer so a click always selects the highlighted row.
            Player->FirstLobbyOption = FMath::Clamp(Menu.First + Step, 0, Num - Menu.Rows);
            Player->HighlightLobbyOption(Hover + Player->FirstLobbyOption - Menu.First);
        }
    }
    return FReply::Handled();
}

FReply SPaddleLobby::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
    if (!Player.IsValid()) return FReply::Handled();
    const FLayout L(G, Player->ShowParkSettings());
    if (Player->LobbyOption != INDEX_NONE)
    {
        if (E.GetEffectingButton() == EKeys::RightMouseButton) Player->CloseLobbyOptions(false);
        else if (E.GetEffectingButton() == EKeys::LeftMouseButton)
        {
            const FOptionsLayout Menu(*Player);
            const FVector2f P = L.Point(G,E);
            const int32 Index = Menu.Hit(P);
            if (Index == INDEX_NONE && Menu.Panel.Contains(P)) return FReply::Handled();
            if (Index != INDEX_NONE) Player->HighlightLobbyOption(Index);
            Player->CloseLobbyOptions(Index != INDEX_NONE);
        }
    }
    else if (E.GetEffectingButton() == EKeys::LeftMouseButton) Player->ChooseLobby(L.Hit(G,E,*Player));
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
    const auto Mark = [&](float X, float Y, FVector2f A, FVector2f B, FVector2f C, FLinearColor Color)
    {
        const auto Geo = G.ToPaintGeometry(FVector2f(20,20), FSlateLayoutTransform(L.Scale, (L.Origin + FVector2f(X,Y))*L.Scale));
        FSlateDrawElement::MakeLines(Out, ++Layer, Geo, TArray<FVector2f>{A,B,C}, ESlateDrawEffect::None, Color, true, 2.6f);
    };
    const bool bPicking = Player->LobbyOption != INDEX_NONE;
    const FVector2f Size = FVector2f(G.GetLocalSize()) / L.Scale;
    Box(-L.Origin.X,-L.Origin.Y,Size.X,Size.Y,Pine.CopyWithNewOpacity(.46f));
    Box(0,0,972,656+L.Extra,Pine.CopyWithNewOpacity(.96f));
    const bool Offline = Player->GetNetMode() == NM_Standalone;
    Caption(52,23,FString::Printf(TEXT("%s    /    v%s"), Offline ? TEXT("Solo") : bPrivate ? TEXT("Private match") : TEXT("Local network"), *UPaddleOnline::Release()),12,Honey,270);
    Touring::Label(G,Out,Layer,L.Scale,L.Origin+FVector2f(180,73),
        Lobby.bResuming ? TEXT("Match paused") : TEXT("Match lobby"),Title(35),Cream,264);
    if (Offline)
    {
        Caption(663,36,TEXT("OFFLINE TEAMS"),13,Honey);
        Caption(663,62,TEXT("Play with bots"),14,Cream,256);
    }
    else if (bPrivate && bHost)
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
            const bool Manage = bHost && Seat > 0 && !Lobby.bResuming && !Lobby.bAdvancing;
            Caption(X+16,Y,Title,Manage ? 12 : 14,Seat == Local ? Cream : Tone,Manage ? 140 : 186);
            if (!Manage) Caption(X+208,Y+3,Seat == Local ? TEXT("YOU") : Seat == 0 ? TEXT("HOST") : TEXT(""),10,Muted);
            Caption(X+(Manage ? 164 : 258),Y+2,P.bBot ? PaddleBotName(Lobby.Difficulty) : P.bChoosingCar ? TEXT("Choosing car") :
                !P.bLoaded ? TEXT("Loading") : P.bReady ? TEXT("Ready") : P.bDriving ? TEXT("Warming up") : TEXT("Not ready"),
                10,P.bChoosingCar ? Honey : P.bReady ? Mint : Muted,90);
            if (Seat > 0 && !P.bBot)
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
        for (; Row < (Lobby.bDoubles ? 2 : 1) && Lobby.Count() < Lobby.Capacity(); ++Row)
        {
            const float Y = Lobby.bDoubles ? 167 + Row * 44 : 186;
            const FString Waiting = bHost ? FString::Printf(TEXT("Seat reserved   %d s"),State->ReservedSeconds) : TEXT("Reconnecting...");
            Caption(X+21,Y,Lobby.bResuming ? Waiting : Lobby.bUneven ? TEXT("Open side") : Offline ? TEXT("Open seat") : TEXT("Waiting for player"),15,Muted);
        }
    }
    Caption(52,275,bHost ? TEXT("MATCH SETTINGS") : TEXT("MATCH SETTINGS    /    HOST CONTROLS"),12,Muted);
    const bool bReady = Lobby.Players.IsValidIndex(Local) && Lobby.Players[Local].bReady;
    const bool bWaiting = Lobby.bResuming && Lobby.Count() < Lobby.Capacity();
    const auto Value = [&](int32 I) { return FPaddleLobby::OptionLabel(Setting(I), Lobby.CurrentOption(Setting(I))); };
    const FString Captions[] = {Lobby.bAdvancing ? TEXT("Loading") : bReady ? TEXT("Unready") : bWaiting ? TEXT("Waiting...") : TEXT("Ready up"),
        Lobby.bAdvancing ? (bHost ? TEXT("End match") : TEXT("Teams locked")) : bWaiting && bHost ? TEXT("End match") : Lobby.bResuming ? TEXT("Teams locked") : TEXT("Switch teams"),
        Player->bEditingName ? TEXT("Save name") : TEXT("Edit name"),
        PaddleStyle::GetName(static_cast<EPaddleVisualStyle>(Lobby.Arena)),
        PaddleMap::Name(Lobby.Map),
        FString::Printf(TEXT("%d minutes"),Lobby.Minutes),Lobby.bUnlimited ? TEXT("Unlimited") : TEXT("Standard"),
        Lobby.bReplays ? TEXT("On") : TEXT("Off"),
        Player->CopiedUntil > FPlatformTime::Seconds() ? TEXT("Copied") : TEXT("Copy"),TEXT("Leave"),
        Lobby.bUneven ? TEXT("1v2") : Lobby.bDoubles ? TEXT("2v2") : TEXT("1v1"), TEXT("Change car"),
        PaddleBotName(Lobby.Difficulty), TEXT("+ Add bot"), TEXT("+ Add bot"),
        Value(SeriesLength), Lobby.BestOf > 1 ? Value(Rotation) : FString(TEXT("Off")),
        Lobby.BestOf > 1 ? Value(BreakTime) : FString(TEXT("Off")), Value(TeamRotation),
        Offline ? FString(TEXT("Off")) : Value(WarmUp), TEXT("Warm up")};
    const TCHAR* SeriesFields[] = {TEXT("SERIES"),TEXT("ARENA ROTATION"),TEXT("BREAK"),TEXT("TEAMS"),TEXT("WARM-UP")};
    static_assert(UE_ARRAY_COUNT(SeriesFields) == Drive - SeriesLength);
    const TCHAR* Fields[] = {TEXT("ARENA"),TEXT("MAP"),TEXT("DURATION"),TEXT("BOOST"),TEXT("REPLAYS")};
    static_assert(UE_ARRAY_COUNT(Captions) == Remove1 && UE_ARRAY_COUNT(Fields) == Replays - Arena + 1);
    const auto PaintControl = [&](int32 I)
    {
        if (I == Copy && !(bPrivate && bHost)) return;
        if (Offline && (I == WarmUp || I == PaddleLobbyUI::Drive)) return;
        const auto B = L.Button(I);
        const bool bEnabled = Player->LobbyRowEnabled(I);
        const bool bFocus = bEnabled && Player->LobbyChoice == I;
        if (I == BlueBot || I == OrangeBot)
        {
            if (bEnabled)
            {
                Box(B.X,B.Y,B.W,B.H,bFocus ? Honey : Pine);
                Center(B,Captions[I],12,bFocus ? Pine : Cream);
            }
            return;
        }
        const bool bOption = (I >= SeriesLength && I <= WarmUp) || I == Difficulty || (I >= Arena && I <= Replays);
        const bool Field = IsSetting(I);
        if (Field && bFocus) Box(B.X,B.Y,B.W,B.H,Touring::Focus.GetTint(FWidgetStyle()),Touring::Focus);
        else Box(B.X,B.Y,B.W,B.H,bFocus ? Honey : Surface);
        if (Field)
        {
            Caption(B.X+14,B.Y+(bOption ? 9 : 3),I >= SeriesLength ? SeriesFields[I-SeriesLength] : I == Difficulty ? TEXT("BOT LEVEL") : bOption ? Fields[I-Arena] : TEXT("FORMAT"),10,bFocus ? Honey : Muted);
            if (bEnabled)
            {
                const float Sign = bFocus && bPicking ? -1.f : 1.f;
                Mark(B.X+B.W-31, B.Y+B.H*.5f-10, {3,10-3*Sign},{10,10+3*Sign},{17,10-3*Sign},Honey);
            }
            Caption(B.X+14,B.Y+(bOption ? 33 : 20),Captions[I],16,bEnabled ? Cream : Muted,B.W-48);
        }
        else Center(B,Captions[I],I == Copy ? 13 : 16,bFocus ? Pine : bEnabled ? Cream : Muted);
    };
    for (int32 I = 0; I < Remove1; ++I)
        if (!bPicking || I != Player->LobbyChoice) PaintControl(I);
    if (bPicking)
    {
        Box(0,0,972,656+L.Extra,Pine.CopyWithNewOpacity(.60f));
        PaintControl(Player->LobbyChoice);
    }
    const int32 Seconds = State->Score.bOvertime ? FMath::FloorToInt(State->Score.Clock) : FMath::CeilToInt(State->Score.Clock);
    const FString Resume = FString::Printf(TEXT("Blue %d - %d Orange    %s%d:%02d    %s"),
        State->Score.Blue,State->Score.Orange,State->Score.bOvertime ? TEXT("OT +") : TEXT(""),Seconds/60,Seconds%60,
        bWaiting ? TEXT("Waiting for reconnect.") : TEXT("Ready up to resume the match."));
    const FString Status = Confirming ? FString::Printf(TEXT("Remove %s from the lobby? Select Confirm or go back to cancel."), *Lobby.Players[Player->ConfirmRemove].Name) :
        !Player->LobbyNotice.IsEmpty() ? Player->LobbyNotice :
        Player->bEditingName ? TEXT("Type a name and press Enter to save. Esc cancels.") :
        Lobby.bAdvancing ? TEXT("Loading the next game. Kickoff starts when all drivers have loaded.") :
        Lobby.bResuming ? (Lobby.BestOf > 1 ? FString::Printf(TEXT("Series %d - %d    /    "), State->Series.Blue, State->Series.Orange) : FString()) + Resume :
        Lobby.Count() < Lobby.Capacity() ? FString::Printf(TEXT("%d / %d drivers    %s"),Lobby.Count(),Lobby.Capacity(),
            Offline ? TEXT("Add bots to fill the open seats.") : State->Warmup.IsOffered() ? (bHost ? TEXT("Invite friends or add bots. Warm up while you wait.") : TEXT("Warm up while the seats fill.")) :
            bHost ? TEXT("Invite friends or add bots to fill the open seats.") : TEXT("Waiting for the host to fill the open seats.")) :
        Lobby.Humans() == 1 ? TEXT("Ready up to start the match.") :
        bReady ? TEXT("Waiting for other players to ready up.") : TEXT("Kickoff starts when everyone is ready.");
    const bool Pad = Player->UsesMenuGamepad(), PS = Pad && Player->UsesPlayStation();
    if (bPicking)
    {
        const FOptionsLayout Menu(*Player);
        const auto Action = Setting(Player->LobbyChoice);
        const int32 Current = Lobby.CurrentOption(Action);
        const int32 Highlight = Player->LobbyOption;
        const int32 Num = FPaddleLobby::OptionCount(Action);
        const auto Panel = Menu.Panel;
        Box(Panel.X-3, Panel.Y-3, Panel.W+6, Panel.H+6, Honey);
        Box(Panel.X, Panel.Y, Panel.W, Panel.H, Pine);
        for (int32 I = 0; I < Menu.Rows; ++I)
        {
            const auto B = Menu.Item(I);
            const int32 Index = I+Menu.First;
            const bool Selected = Index == Highlight;
            if (Selected) Box(B.X,B.Y,B.W,B.H,Honey,Tile);
            Caption(B.X+10,B.Y+7,FPaddleLobby::OptionLabel(Action,Index),15,Selected ? Pine : Cream,B.W-46);
            if (Index == Current)
                Mark(B.X+B.W-29,B.Y+10,{2,10},{8,16},{18,4},Selected ? Pine : Mint);
        }
        if (Menu.bPreview)
        {
            const float X = Panel.X+246, Y = Panel.Y+12;
            if (Preview) Box(X,Y,384,216,FLinearColor::White,*Preview->GetSlateBrush());
            else Center({X,Y,384,216},TEXT("Preview unavailable"),14,Muted);
            if (Num > Menu.Rows)
            {
                Box(X-8,Y+3,4,240,Surface);
                Box(X-8,Y+3+240.f*Menu.First/Num,4,240.f*Menu.Rows/Num,Honey);
            }
            const TCHAR* Layouts[] = {TEXT("One goal at each end"),TEXT("Elevated goal openings"),
                TEXT("New obstacles after each goal"),TEXT("Two goals at each end")};
            static_assert(UE_ARRAY_COUNT(Layouts) == int32(EPaddleMap::Count));
            const FString Title = Action == EPaddleLobbyAction::Map ? FString(Layouts[Highlight]) :
                FPaddleLobby::OptionLabel(Action,Highlight);
            Caption(X,Y+223,Title,13,Cream,303);
            Center({X+304,Y+216,80,40},FString::Printf(TEXT("%d / %d"),Highlight+1,Num),12,Honey);
        }
        const bool Changed = Highlight != Current;
        Caption(52,479+L.Extra,Changed ? TEXT("Changing this setting clears all ready votes.") :
            TEXT("Current selection"),14,Changed ? Honey : Muted, Lobby.bUneven || Player->LobbyChoice == Duration ? 325 : 445);
        Caption(52,611+L.Extra,PS ? TEXT("D-pad    Browse       Cross    Confirm       Circle    Cancel") :
            Pad ? TEXT("D-pad    Browse       A    Confirm       B    Cancel") :
            TEXT("Arrows or wheel    Browse       Enter    Confirm       Esc    Cancel"),12,Muted);
        return Layer;
    }
    Caption(52,479+L.Extra,Status,14,bReady ? Mint : Cream);
    const bool Options = IsSetting(Player->LobbyChoice) && Player->LobbyRowEnabled(Player->LobbyChoice);
    const FString Help = FString::Printf(TEXT("%s    Navigate       %s    %s       %s    Focus Leave"),
        Pad ? TEXT("D-pad") : TEXT("Arrows"), PS ? TEXT("Cross") : Pad ? TEXT("A") : TEXT("Enter"),
        Options ? TEXT("View options") : TEXT("Select"), PS ? TEXT("Circle") : Pad ? TEXT("B") : TEXT("Esc"));
    Caption(52,611+L.Extra,Help,12,Muted,680);
    if (bHost && L.Extra > 0)
        Caption(744,611+L.Extra,Player->UsesMenuGamepad() ?
            (Player->UsesPlayStation() ? TEXT("Triangle    Obstacles") : TEXT("Y    Obstacles")) :
            TEXT("Tab    Obstacles"),12,Honey);
    return Layer;
}
