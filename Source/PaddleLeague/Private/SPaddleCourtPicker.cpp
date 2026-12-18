#include "SPaddleControlsMenu.h"
#include "PaddleCourtPicker.h"
#include "PaddlePlayerController.h"
#include "PaddleTouring.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "RHI.h"

namespace
{
    using namespace PaddlePicker;
    using Vec = FVector2f;

    struct FCourtLayout
    {
        Vec Size;
        Vec Origin;
        float Scale;
        explicit FCourtLayout(const FGeometry& G)
        {
            Size = Vec(G.GetLocalSize());
            Scale = FMath::Max(.01f, FMath::Min(Size.X / 1280, Size.Y / 720));
            Size /= Scale;
            Origin = (Size - Vec(1280,720)) * .5f;
        }

        static Vec Position(int32 I)
        {
            if (I < Scenery) return {44.f + I*154, 105};
            if (I == Back) return {44,645};
            if (I == Apply) return {816,645};
            if (I == Play) return {986,645};
            return {684.f + (I-Scenery)%Columns*187, 105.f + (I-Scenery)/Columns*105};
        }

        static Vec Extent(int32 I)
        {
            if (I < Scenery) return {146,44};
            if (I >= Back) return {I == Play ? 250.f : 158.f, 52};
            return {I == Random ? 365.f : 178.f, 96};
        }
    };
}

UTexture2D* APaddlePlayerController::CourtThumbnail(EPaddleVisualStyle Style)
{
    if (GUsingNullRHI || !FApp::CanEverRender()) return nullptr;
    if (CourtImages.IsEmpty()) CourtImages.SetNum(PaddleGraphics::StyleCount);
    auto& Image = CourtImages[int32(Style)];
    if (!Image)
    {
        const FString Name = FString(PaddleStyle::GetName(Style)).Replace(TEXT(" "), TEXT(""));
        Image = FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir()/TEXT("PaddleLeague/Courts")/(Name+TEXT(".png")));
    }
    return Image.Get();
}

void SPaddleHome::LoadThumbnails()
{
    CourtPreview.DrawAs = ESlateBrushDrawType::Image;
    Thumbnails.SetNum(PaddleGraphics::StyleCount);
    for (int32 I=0; I<Thumbnails.Num(); ++I)
    {
        if (!Player->IsPickingCourt() && I != int32(Player->GetActiveVisualStyle())) continue;
        Thumbnails[I].DrawAs = ESlateBrushDrawType::Image;
        Thumbnails[I].SetResourceObject(Player->CourtThumbnail(EPaddleVisualStyle(I)));
    }
}

int32 SPaddleHome::HitCourt(const FGeometry& G, const FPointerEvent& E) const
{
    const FCourtLayout L(G);
    const Vec P = Vec(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / L.Scale - L.Origin;
    for (int32 I=0; I<=Play; ++I)
    {
        if (I == Apply && !Player->IsHome()) continue;
        const Vec D = P-L.Position(I), S = L.Extent(I);
        if (D.X >= 0 && D.Y >= 0 && D.X < S.X && D.Y < S.Y) return I;
    }
    return INDEX_NONE;
}

int32 SPaddleHome::PaintCourt(const FGeometry& G, FSlateWindowElementList& Out, int32 Layer) const
{
    using namespace Touring;
    const FCourtLayout L(G);
    const auto Geo = [&](Vec P, Vec S) { return G.ToPaintGeometry(S,FSlateLayoutTransform(L.Scale,(L.Origin+P)*L.Scale)); };
    const auto Box = [&](Vec P, Vec S, FLinearColor Ink, const FSlateBrush& Brush = Tile)
    {
        FSlateDrawElement::MakeBox(Out,++Layer,Geo(P,S),&Brush,ESlateDrawEffect::None,Ink);
    };
    const auto Text = [&](Vec P, const FString& Value, int32 Pt, FLinearColor Ink, float Width, bool Script=false)
    {
        Touring::Label(G,Out,Layer,L.Scale,L.Origin+P,Value,Script ? Touring::Title(Pt) : Touring::Font(Pt),Ink,Width);
    };
    const bool Home = Player->IsHome();
    const bool Pad = Player->UsesMenuGamepad();
    const bool Sony = Pad && Player->UsesPlayStation();
    const TCHAR* Shortcut = Sony ? TEXT("Square") : Pad ? TEXT("X") : TEXT("C");
    const int32 Map = int32(Player->GetSelectedMap());
    const int32 Venue = int32(Player->GetActiveVisualStyle());
    const auto* White = FCoreStyle::Get().GetBrush("WhiteBrush");
    Box(-L.Origin,L.Size,Pine,*White);
    Text({199,43},TEXT("Court selection"),39,Cream,310,true);
    Text({70,86},TEXT("MAP"),14,Honey,52);
    Text({738,86},TEXT("SCENERY"),14,Honey,108);
    Text({1098,48},Pad ? (Sony ? TEXT("L1 / R1    Change map") : TEXT("LB / RB    Change map")) :
        TEXT("Arrows    Move       Enter    Select"),13,Muted,290);

    const auto& Image = CourtPreview.GetResourceObject() ? CourtPreview : Thumbnails[Venue];
    if (Image.GetResourceObject()) Box({44,164},{608,342},FLinearColor::White,Image);
    if (Player->ShowParkSettings())
    {
        const bool Tuning = Player->ParkSelection() >= 0;
        Text({175,531},Tuning ? TEXT("Up / Down    Select slider") :
            Sony ? TEXT("Triangle    Tune obstacles") : Pad ? TEXT("Y    Tune obstacles") :
            TEXT("Tab    Tune obstacles"),15,Cream,262);
        Text({476,531},Tuning ? TEXT("Left / Right    Adjust") : TEXT("100% randomizes size, count and shapes."),12,Muted,352);
    }
    else
    {
        const TCHAR* Descriptions[] = { TEXT("One goal at each end, level with the pitch."),
            TEXT("Drive up the banks to reach the elevated goals."), TEXT(""),
            TEXT("Two openings at each end, divided by a central wall.") };
        static_assert(UE_ARRAY_COUNT(Descriptions) == Scenery);
        Text({348,548},PaddleStyle::GetName(Player->GetActiveVisualStyle()),31,Cream,590,true);
        Text({348,590},Descriptions[Map],14,Muted,606);
    }

    for (int32 I=0; I<=Play; ++I)
    {
        if (I == Apply && !Home) continue;
        const bool Focused = Player->CourtFocus() == I;
        const bool Selected = I == Map || I == Venue + Scenery;
        const Vec P = L.Position(I), S = L.Extent(I);
        if (Focused) Box(P-Vec(3,3),S+Vec(6,6),Cream);
        const bool Highlight = Selected || I == Play;
        Box(P,S,Pressed == I ? Cream : Highlight ? Honey : Surface);
        const auto Ink = Highlight || Pressed == I ? Pine : Cream;
        if (I >= Scenery && I < Random)
        {
            const auto& Brush = Thumbnails[I-Scenery];
            if (Brush.GetResourceObject()) Box(P+Vec(3,3),{172,65},FLinearColor::White,Brush);
            Text(P+Vec(89,82),PaddleStyle::GetName(EPaddleVisualStyle(I-Scenery)),13,Ink,166);
        }
        else
        {
            FString Name;
            if (I < Scenery) Name = PaddleMap::Name(EPaddleMap(I));
            else if (I == Random) Name = TEXT("Random scenery");
            else if (I == Back) Name = TEXT("Back");
            else if (I == Apply) Name = TEXT("Apply");
            else
            {
                const float W = Sony ? 62.f : 30.f;
                const Vec K = P+Vec(12,11);
                Box(K,{W,30},Pine);
                Text(K+Vec(W*.5f,15),Shortcut,13,Cream,W-6);
                Text(P+Vec((S.X+W+10)*.5f,26),Home ? TEXT("Free Play") : TEXT("Apply & resume"),16,Ink,S.X-W-34);
                continue;
            }
            Text(P+S*.5f,Name,I < Scenery ? 14 : 16,Ink,S.X-16);
        }
    }
    const FString Message = !Player->GetMenuFeedback().IsEmpty() ? Player->GetMenuFeedback() :
        !Home && Player->CourtResetsPlay() ? TEXT("This change resets the car and ball to kickoff.") : TEXT("");
    Text({502,671},Message,14,Honey,560);
    return Layer;
}
