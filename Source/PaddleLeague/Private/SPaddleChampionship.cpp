#include "SPaddleChampionship.h"
#include "InputKeyEventArgs.h"
#include "PaddleCareer.h"
#include "PaddleChampionship.h"
#include "PaddlePlayerController.h"
#include "PaddleRivals.h"
#include "PaddleSkins.h"
#include "PaddleTouring.h"

namespace
{
    struct FSeasonButton { FVector2f Pos, Size; };
    const FSeasonButton SeasonButtons[] = {
        {{760,424},{440,46}}, {{870,31},{210,46}}, {{1090,31},{134,46}},
        {{56,138},{283,104}}, {{351,138},{283,104}}, {{646,138},{283,104}}, {{941,138},{283,104}},
        {{440,548},{400,54}}, {{390,410},{240,54}}, {{650,410},{240,54}}
    };

    struct FSeasonLayout
    {
        float Scale;
        FVector2f Origin;
        explicit FSeasonLayout(const FGeometry& G)
        {
            const FVector2f Size(G.GetLocalSize());
            Scale = FMath::Max(.01f, FMath::Min(Size.X / 1280, Size.Y / 720));
            Origin = (Size / Scale - FVector2f(1280,720)) * .5f;
        }
    };

    const TCHAR* Ordinal(int32 Place)
    {
        constexpr const TCHAR* Names[] = {TEXT("1st"),TEXT("2nd"),TEXT("3rd"),TEXT("4th"),TEXT("5th"),TEXT("6th"),TEXT("7th"),TEXT("8th")};
        static_assert(UE_ARRAY_COUNT(Names) == FPaddleSeason::Drivers);
        return Names[Place];
    }
}

void SPaddleChampionship::Construct(const FArguments& Args)
{
    static_assert(UE_ARRAY_COUNT(SeasonButtons) == Count);
    Player = Args._Player;
    Level = Player->GetPreferences().BotLevel;
    auto& Title = *Player->GetChampionship();
    // Another chance for a result that could not be written.
    if (Title.SaveFailed()) Title.Store();
    Open(Title.HasSeason() ? EView::Season : EView::Setup);
}

void SPaddleChampionship::Open(EView Next)
{
    View = Next;
    Focus = Next == EView::Setup ? int32(Rookie) + int32(Level) : Next == EView::Confirm ? int32(Keep) : int32(Play);
    const auto& Title = *Player->GetChampionship();
    if (Next == EView::Season && Title.HasSeason() && !Title.Season().IsFinished())
    {
        Venue.DrawAs = ESlateBrushDrawType::Image;
        Venue.SetResourceObject(Player->CourtThumbnail(EPaddleVisualStyle(Title.Season().Venues[Title.Season().Round()])));
        // Fill the wide card without squashing the picture.
        Venue.SetUVRegion(FBox2f(FVector2f(0,.24f), FVector2f(1,.76f)));
    }
    Invalidate(EInvalidateWidgetReason::Paint);
}

bool SPaddleChampionship::IsShown(int32 Index) const
{
    switch (View)
    {
    case EView::Setup: return Index == Back || (Index >= Rookie && Index <= Begin);
    case EView::Confirm: return Index == Keep || Index == Replace;
    default: return Index == Play || Index == Back || (Index == NewSeason && !Player->GetChampionship()->Season().IsFinished());
    }
}

void SPaddleChampionship::StartSeason()
{
    if (Player->StartChampionship(Level))
    {
        Notice.Reset();
        Open(EView::Season);
    }
    else
    {
        Notice = Player->GetCareer()->bReadOnly ? TEXT("Your Career file can't be read, so a season can't be saved.") :
            TEXT("Could not save the new season. Check your disk and try again.");
        Open(EView::Setup);
        Focus = Begin;
    }
}

void SPaddleChampionship::Activate(int32 Index)
{
    if (!Player.IsValid() || Index < 0 || Index >= Count || !IsShown(Index)) return;
    Invalidate(EInvalidateWidgetReason::Paint);
    Focus = Index;
    const auto& Title = *Player->GetChampionship();
    if (Index == Back)
    {
        if (View == EView::Setup && Title.HasSeason()) Open(EView::Season);
        else Player->CloseChampionship();
    }
    else if (Index == Play && Title.HasSeason() && !Title.Season().IsFinished())
    {
        if (!Player->PlayChampionshipRound()) Notice = TEXT("Could not load the court for this round. Try again.");
    }
    else if (Index == Play || Index == NewSeason) Open(EView::Setup);
    else if (Index >= Rookie && Index <= AllStar) Level = EPaddleBotLevel(Index - Rookie);
    else if (Index == Begin)
    {
        // Nothing is lost by replacing a finished season. Anything else asks first.
        const bool bRunning = Title.HasSeason() && !Title.Season().IsFinished();
        if (bRunning || Title.File() == UPaddleChampionship::EFile::Unreadable || Title.File() == UPaddleChampionship::EFile::Newer)
            Open(EView::Confirm);
        else StartSeason();
    }
    else if (Index == Keep) Open(Title.HasSeason() ? EView::Season : EView::Setup);
    else if (Index == Replace) StartSeason();
}

void SPaddleChampionship::Move(FVector2f Direction)
{
    const auto Centre = [](int32 I) { return SeasonButtons[I].Pos + SeasonButtons[I].Size * .5f; };
    int32 Best = INDEX_NONE;
    float Nearest = MAX_flt;
    for (int32 I = 0; I < Count; ++I)
    {
        if (I == Focus || !IsShown(I)) continue;
        const FVector2f D = Centre(I) - Centre(Focus);
        const float Along = D | Direction;
        const float Across = FMath::Abs(D ^ Direction);
        if (Along < 1 || Along + 2 * Across >= Nearest || (Direction.Y == 0 && Across > 60)) continue;
        Nearest = Along + 2 * Across;
        Best = I;
    }
    if (Best == INDEX_NONE) return;
    Focus = Best;
    // Return to the chosen level, not to whichever card happens to be nearest.
    if (Direction.Y != 0 && Focus >= Rookie && Focus <= AllStar) Focus = Rookie + int32(Level);
    if (Focus >= Rookie && Focus <= AllStar) Activate(Focus);
}

void SPaddleChampionship::Key(FKey Input)
{
    if (!Player.IsValid()) return;
    Invalidate(EInvalidateWidgetReason::Paint);
    if (Input == EKeys::Escape || Input == EKeys::BackSpace || Input == EKeys::Gamepad_FaceButton_Right)
        return Activate(View == EView::Confirm ? Keep : Back);
    if (Input == EKeys::Enter || Input == EKeys::Gamepad_FaceButton_Bottom)
    {
        // The highlighted level is already chosen, so confirming it goes on to Start.
        if (Focus >= Rookie && Focus <= AllStar) Focus = Begin;
        else Activate(Focus);
        return;
    }
    if (Input == EKeys::Left || Input == EKeys::Gamepad_DPad_Left) Move({-1,0});
    else if (Input == EKeys::Right || Input == EKeys::Gamepad_DPad_Right) Move({1,0});
    else if (Input == EKeys::Up || Input == EKeys::Gamepad_DPad_Up) Move({0,-1});
    else if (Input == EKeys::Down || Input == EKeys::Gamepad_DPad_Down) Move({0,1});
}

int32 SPaddleChampionship::Hit(const FGeometry& G, const FPointerEvent& E) const
{
    const FSeasonLayout Layout(G);
    const FVector2f Point = FVector2f(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / Layout.Scale - Layout.Origin;
    for (int32 I = 0; I < Count; ++I)
    {
        const auto D = Point - SeasonButtons[I].Pos;
        if (IsShown(I) && D.X >= 0 && D.Y >= 0 && D.X <= SeasonButtons[I].Size.X && D.Y <= SeasonButtons[I].Size.Y) return I;
    }
    return INDEX_NONE;
}

FReply SPaddleChampionship::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
    if (Player.IsValid() && E.GetEffectingButton() == EKeys::LeftMouseButton) Activate(Hit(G,E));
    return FReply::Handled();
}

FReply SPaddleChampionship::OnMouseMove(const FGeometry& G, const FPointerEvent& E)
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

FReply SPaddleChampionship::OnKeyDown(const FGeometry&, const FKeyEvent& E)
{
    if (Player.IsValid()) Player->InputKey(FInputKeyEventArgs(nullptr, E.GetInputDeviceId(), E.GetKey(),
        E.IsRepeat() ? IE_Repeat : IE_Pressed, FPlatformTime::Cycles64()));
    return FReply::Handled();
}

FReply SPaddleChampionship::OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent& E)
{
    if (Player.IsValid()) Player->InputKey(FInputKeyEventArgs(nullptr, E.GetInputDeviceId(), E.GetKey(),
        E.GetAnalogValue(), FApp::GetDeltaTime(), 1, FPlatformTime::Cycles64()));
    return FReply::Handled();
}

int32 SPaddleChampionship::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
    FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
    if (!Player.IsValid()) return Layer;
    using namespace Touring;
    using Vec = FVector2f;
    const auto& Career = *Player->GetCareer();
    const auto& Title = *Player->GetChampionship();
    const FSeasonLayout L(G);
    const auto Box = [&](Vec Pos, Vec Size, FLinearColor Color, const FSlateBrush& Brush = Touring::Button)
    {
        const auto Geo = G.ToPaintGeometry(Size, FSlateLayoutTransform(L.Scale, (L.Origin + Pos) * L.Scale));
        FSlateDrawElement::MakeBox(Out, ++Layer, Geo, &Brush, ESlateDrawEffect::None, Color);
    };
    const auto Text = [&](float X, float Y, const FString& Value, int32 Pt, FLinearColor Color, float Width)
    {
        Label(G, Out, Layer, L.Scale, L.Origin + Vec(X,Y), Value, Font(Pt), Color, Width);
    };
    // Left-aligned text starts at X.
    const auto Left = [&](float X, float Y, const FString& Value, FSlateFontInfo Face, FLinearColor Color, float Width)
    {
        Label(G, Out, Layer, L.Scale, L.Origin + Vec(X + FMath::Min(Measure(Value,Face).X, Width) * .5f, Y), Value, Face, Color, Width);
    };
    const auto Paragraph = [&](float X, float Y, const FString& Value, int32 Pt, FLinearColor Color, float Width)
    {
        TArray<FString> Words;
        Value.ParseIntoArrayWS(Words);
        FString Line;
        for (const auto& Word : Words)
        {
            const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
            if (!Line.IsEmpty() && Measure(Longer,Font(Pt,false)).X > Width)
            {
                Left(X,Y,Line,Font(Pt,false),Color,Width);
                Y += Pt * 1.55f;
                Line = Word;
            }
            else Line = Longer;
        }
        Left(X,Y,Line,Font(Pt,false),Color,Width);
    };
    const auto Action = [&](int32 I, const FString& Value, bool bPrimary)
    {
        const auto& B = SeasonButtons[I];
        Box(B.Pos, B.Size, bPrimary ? Honey : Surface);
        if (Focus == I)
        {
            // The honey ring disappears against a honey button, so that one gets a cream frame.
            if (bPrimary) { Box(B.Pos - Vec(3,3), B.Size + Vec(6,6), Cream); Box(B.Pos, B.Size, Honey); }
            else Box(B.Pos, B.Size, FLinearColor::White, Touring::Focus);
        }
        Text(B.Pos.X + B.Size.X * .5f, B.Pos.Y + B.Size.Y * .5f, Value, bPrimary ? 18 : 15, bPrimary ? Pine : Cream, B.Size.X - 18);
    };
    const auto Name = [&](int32 Driver) { return Driver ? FString(PaddleRivals::Get(Driver).Name) : Career.Current().Name; };
    const auto Tone = [&](int32 Driver) { return Driver ? FLinearColor::FromSRGBColor(PaddleRivals::Get(Driver).Accent) : TeamBlue; };

    Box(-L.Origin, Vec(G.GetLocalSize()) / L.Scale, Pine.CopyWithNewOpacity(.95f), *FCoreStyle::Get().GetBrush("WhiteBrush"));
    Left(56, 51, TEXT("Championship"), Touring::Title(45), Cream, 300);
    const bool Pad = Player->UsesMenuGamepad();
    const bool Sony = Pad && Player->UsesPlayStation();
    Left(56, 678, Sony ? TEXT("D-pad   Navigate      Cross   Select      Circle   Back") : Pad ? TEXT("D-pad   Navigate      A   Select      B   Back") :
        TEXT("Arrows   Navigate      Enter   Select      Esc   Back"), Font(13), Muted, 560);
    const FString Status = Title.SaveFailed() ? TEXT("Save failed. The game tries again when you come back here.") : Notice;
    if (!Status.IsEmpty()) Text(934, 678, Status, 13, Honey, 560);

    if (View == EView::Confirm)
    {
        Box({330,210},{620,290},Surface);
        const bool bRunning = Title.HasSeason();
        Label(G, Out, Layer, L.Scale, L.Origin + Vec(640,264), TEXT("Replace this season?"), Touring::Title(36), Cream, 560);
        Text(640, 318, bRunning ? FString::Printf(TEXT("%s has played %d of %d rounds."), *Career.Current().Name, Title.Season().Round(), FPaddleSeason::Rounds) :
            TEXT("The saved season can't be read by this version."), 17, Cream, 560);
        Text(640, 350, bRunning ? TEXT("The table and every result in it will be gone.") : TEXT("A copy of the old file stays next to your saves."), 14, Muted, 560);
        // An unselected button has the colour of this panel, so it gets an outline.
        const auto& Other = SeasonButtons[Focus == Keep ? Replace : Keep];
        Box(Other.Pos - Vec(2,2), Other.Size + Vec(4,4), Muted.CopyWithNewOpacity(.6f));
        Action(Keep, bRunning ? TEXT("Keep season") : TEXT("Cancel"), Focus == Keep);
        Action(Replace, TEXT("Start new"), Focus == Replace);
        return Layer;
    }

    Action(Back, View == EView::Setup && Title.HasSeason() ? TEXT("Cancel") : TEXT("Back"), false);
    if (View == EView::Setup)
    {
        Left(56, 112, TEXT("Choose the level for all seven rounds."), Font(16), Cream, 700);
        constexpr const TCHAR* Levels[] = { TEXT("Slow to react, no boost"), TEXT("The original opponent"),
            TEXT("Reads rebounds and flips"), TEXT("Fast, aerial, hard to beat") };
        static_assert(UE_ARRAY_COUNT(Levels) == int32(EPaddleBotLevel::Count));
        for (int32 I = 0; I < UE_ARRAY_COUNT(Levels); ++I)
        {
            const auto& B = SeasonButtons[Rookie + I];
            const bool bChosen = int32(Level) == I;
            Box(B.Pos, B.Size, bChosen ? Honey : Surface);
            if (Focus == Rookie + I)
            {
                if (bChosen) { Box(B.Pos - Vec(3,3), B.Size + Vec(6,6), Cream); Box(B.Pos, B.Size, Honey); }
                else Box(B.Pos, B.Size, FLinearColor::White, Touring::Focus);
            }
            Text(B.Pos.X + 141, B.Pos.Y + 40, PaddleBotName(EPaddleBotLevel(I)), 23, bChosen ? Pine : Cream, 250);
            Text(B.Pos.X + 141, B.Pos.Y + 74, Levels[I], 13, bChosen ? Surface : Muted, 260);
        }
        Left(56, 290, TEXT("Your rivals"), Touring::Title(28), Cream, 300);
        for (int32 I = 0; I < PaddleRivals::Count; ++I)
        {
            const auto& Rival = PaddleRivals::Get(I + 1);
            const Vec P(56 + I * 168.f, 316);
            Box(P, {160,136}, Surface);
            Box(P + Vec(20,18), {120,5}, Tone(I + 1), Tile);
            Label(G, Out, Layer, L.Scale, L.Origin + P + Vec(80,52), Rival.Name, Touring::Title(27), Cream, 140);
            Text(P.X + 80, P.Y + 86, Rival.Style, 13, Honey, 146);
            Text(P.X + 80, P.Y + 110, PaddleSkins::Models()[PaddleSkins::ModelIndex(Rival.Car)].Label, 12, Muted, 146);
        }
        Text(640, 490, TEXT("Seven rounds. You meet every rival once. Three points for a win."), 15, Cream, 1100);
        Text(640, 518, TEXT("Level on points? Head to head decides, then goal difference, then goals scored."), 13, Muted, 1100);
        Action(Begin, TEXT("Start season"), true);
        const TCHAR* Trouble = Title.File() == UPaddleChampionship::EFile::Newer ? TEXT("Your saved season comes from a newer version of the game.") :
            Title.File() == UPaddleChampionship::EFile::Unreadable ? TEXT("Your saved season is damaged and can't be read.") : TEXT("");
        Text(640, 628, Trouble, 14, Honey, 1000);
        return Layer;
    }

    const auto& Season = Title.Season();
    const int32 Round = Season.Round();
    const bool bFinished = Season.IsFinished();
    const auto Table = Season.Standings();
    const auto Before = Season.Standings(FMath::Max(0, Round - 1));
    const int32 Place = Table.IndexOfByPredicate([](const FPaddleStanding& Row) { return Row.Driver == 0; });
    Text(610, 54, FString::Printf(TEXT("%s   ·   %s"), *Career.Current().Name, PaddleBotName(Season.Level)), 15, Muted, 420);
    if (!bFinished) Action(NewSeason, TEXT("New season"), false);

    // Standings
    constexpr float Rows = 150, RowHeight = 44;
    const float Columns[] = {322,366,410,470,530,582,656};
    constexpr const TCHAR* Headers[] = {TEXT("P"),TEXT("W"),TEXT("L"),TEXT("Goals"),TEXT("+/-"),TEXT("Pts"),TEXT("Tie-break")};
    Box({56,100},{660,380},Surface);
    Left(130, 113, TEXT("Driver"), Font(12), Muted, 90);
    for (int32 I = 0; I < UE_ARRAY_COUNT(Columns); ++I) Text(Columns[I], 113, Headers[I], 12, Muted, 84);
    for (int32 I = 0; I < Table.Num(); ++I)
    {
        const auto& Row = Table[I];
        const float Y = Rows + I * RowHeight;
        const bool bPlayer = Row.Driver == 0;
        if (bPlayer) Box({62,Y-20},{648,40},Honey,Tile);
        const auto Ink = bPlayer ? Pine : Cream;
        const auto Faint = bPlayer ? Surface : Muted;
        const bool bTop = I < FPaddleSeason::PlayoffPlaces;
        if (bFinished && bTop)
        {
            Box({68,Y-14},{28,28},bPlayer ? Pine : Honey,Tile);
            Text(82, Y, FString::FromInt(I + 1), 15, bPlayer ? Honey : Pine, 26);
        }
        else Text(82, Y, FString::FromInt(I + 1), 15, bPlayer ? Pine : bTop ? Honey : Muted, 26);
        if (Round > 1)
        {
            const int32 Was = Before.IndexOfByPredicate([&](const FPaddleStanding& Old) { return Old.Driver == Row.Driver; });
            // The fonts carry no arrow glyphs, so a climb or a fall is drawn from two short strokes.
            if (Was != I)
            {
                const float Up = Was > I ? -1.f : 1.f;
                FSlateDrawElement::MakeLines(Out, ++Layer, G.ToPaintGeometry(Vec(20,20), FSlateLayoutTransform(L.Scale, (L.Origin + Vec(101,Y-10)) * L.Scale)),
                    TArray<Vec>{Vec(4,10-Up*3), Vec(9,10+Up*3), Vec(14,10-Up*3)}, ESlateDrawEffect::None,
                    bPlayer ? Pine : Up < 0 ? FLinearColor::FromSRGBColor(FColor(159,238,140)) : TeamOrange, true, 2.5f);
            }
        }
        Box({122,Y-9},{5,18},bPlayer ? Pine : Tone(Row.Driver),Tile);
        Left(136, Y, Name(Row.Driver), Font(16), Ink, bPlayer ? 126 : 170);
        if (bPlayer) Left(146 + FMath::Min(126.f, Measure(Name(0),Font(16)).X), Y, TEXT("you"), Font(12), Faint, 40);
        const FString Values[] = {FString::FromInt(Row.Played), FString::FromInt(Row.Wins), FString::FromInt(Row.Losses()),
            FString::Printf(TEXT("%d–%d"), Row.For, Row.Against), FString::Printf(TEXT("%s%d"), Row.Difference() > 0 ? TEXT("+") : TEXT(""), Row.Difference())};
        for (int32 J = 0; J < UE_ARRAY_COUNT(Values); ++J) Text(Columns[J], Y, Values[J], 14, Ink, 60);
        Text(Columns[5], Y, FString::FromInt(Row.Points), 18, bPlayer ? Pine : Honey, 48);
        constexpr const TCHAR* Deciders[] = {TEXT(""),TEXT("Head to head"),TEXT("Goal diff."),TEXT("Goals scored"),TEXT("By lot")};
        // Before the first result everyone is level and only the draw is left, which would fill the column with noise.
        if (Round) Text(Columns[6], Y, Deciders[int32(Row.Decider)], 11, Faint, 94);
    }
    const float Cut = Rows + (FPaddleSeason::PlayoffPlaces - .5f) * RowHeight;
    Box({64,Cut-1},{644,2},Honey.CopyWithNewOpacity(.7f),Tile);

    // The next opponent, or how the season ended
    Box({736,100},{488,380},Surface);
    if (bFinished)
    {
        const auto& Row = Table[Place];
        const bool bTop = Place < FPaddleSeason::PlayoffPlaces;
        Text(980, 138, TEXT("SEASON COMPLETE"), 14, Muted, 420);
        Label(G, Out, Layer, L.Scale, L.Origin + Vec(980,208), Ordinal(Place), Touring::Title(74), bTop ? Honey : Cream, 420);
        Text(980, 280, Place == 0 ? TEXT("You finished top of the table.") : bTop ? TEXT("You finished in the top four.") :
            TEXT("You missed the top four this time."), 18, Cream, 440);
        Text(980, 318, FString::Printf(TEXT("%d win%s, %d loss%s, %d points"), Row.Wins, Row.Wins == 1 ? TEXT("") : TEXT("s"),
            Row.Losses(), Row.Losses() == 1 ? TEXT("") : TEXT("es"), Row.Points), 15, Muted, 440);
        Text(980, 344, FString::Printf(TEXT("%d goals scored, %d conceded"), Row.For, Row.Against), 15, Muted, 440);
        if (Place > 0) Text(980, 384, FString::Printf(TEXT("%s leads the final table on %d points."), *Name(Table[0].Driver), Table[0].Points), 14, Muted, 440);
        Action(Play, TEXT("New season"), true);
    }
    else
    {
        const int32 Driver = Season.PlayerFixture(Round)->Opponent(0);
        const auto& Rival = PaddleRivals::Get(Driver);
        if (Venue.GetResourceObject()) Box({742,106},{476,122},FLinearColor::White,Venue);
        Left(760, 247, FString::Printf(TEXT("ROUND %d OF %d   ·   %s"), Round + 1, FPaddleSeason::Rounds,
            *FString(PaddleStyle::GetName(EPaddleVisualStyle(Season.Venues[Round]))).ToUpper()), Font(13), Honey, 440);
        Left(760, 284, Rival.Name, Touring::Title(38), Cream, 200);
        const FString Kind = FString::Printf(TEXT("%s   ·   %s"), Rival.Style, PaddleSkins::Models()[PaddleSkins::ModelIndex(Rival.Car)].Label);
        const float Wide = FMath::Min(Measure(Kind,Font(14)).X, 270.f);
        Left(1200 - Wide, 288, Kind, Font(14), Tone(Driver), 270);
        Paragraph(760, 322, Rival.About, 13, Cream, 440);
        Paragraph(760, 374, Rival.Hint, 13, Honey, 440);
        Action(Play, FString::Printf(TEXT("Play round %d"), Round + 1), true);
    }

    // What the last round brought, or who starts against whom
    const int32 Shown = FMath::Max(0, Round - 1);
    Left(56, 514, FString::Printf(TEXT("Round %d%s"), Shown + 1, Round ? TEXT(" results") : TEXT("")), Touring::Title(24), Cream, 400);
    const auto Fixtures = Season.RoundFixtures(Shown);
    for (int32 I = 0; I < Fixtures.Num(); ++I)
    {
        const auto& Fixture = *Fixtures[I];
        const Vec P(56 + I * 295.f, 540);
        Box(P, {283,96}, Surface);
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const int32 Driver = Side ? Fixture.Away : Fixture.Home;
            const float Y = P.Y + 30 + Side * 36;
            const bool bWon = Fixture.bPlayed && Fixture.Winner() == Driver;
            const auto Ink = !Fixture.bPlayed || bWon ? Cream : Muted;
            Box({P.X + 16, Y - 9},{5,18},Tone(Driver),Tile);
            Left(P.X + 32, Y, Name(Driver), Font(15,bWon || !Fixture.bPlayed), Ink, 170);
            if (Fixture.bPlayed)
            {
                Text(P.X + 256, Y, FString::FromInt(Fixture.GoalsFor(Driver)), 17, bWon ? Honey : Muted, 40);
                if (bWon && Fixture.bOvertime) Text(P.X + 224, Y, TEXT("OT"), 11, Muted, 30);
            }
        }
    }
    return Layer;
}
